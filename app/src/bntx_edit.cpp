// SPDX-License-Identifier: GPL-3.0-or-later
#include "bntx_edit.h"

#include <QList>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <vector>

namespace {

quint16 U16(const QByteArray& d, qint64 o) { quint16 v; std::memcpy(&v, d.constData() + o, 2); return v; }
quint32 U32(const QByteArray& d, qint64 o) { quint32 v; std::memcpy(&v, d.constData() + o, 4); return v; }
quint64 U64(const QByteArray& d, qint64 o) { quint64 v; std::memcpy(&v, d.constData() + o, 8); return v; }
float F32(const QByteArray& d, qint64 o) { float v; std::memcpy(&v, d.constData() + o, 4); return v; }
void P16(QByteArray& d, qint64 o, quint16 v) { std::memcpy(d.data() + o, &v, 2); }
void P32(QByteArray& d, qint64 o, quint32 v) { std::memcpy(d.data() + o, &v, 4); }
void P64(QByteArray& d, qint64 o, quint64 v) { std::memcpy(d.data() + o, &v, 8); }
void PF(QByteArray& d, qint64 o, float v) { std::memcpy(d.data() + o, &v, 4); }
qint64 Align(qint64 v, qint64 a) { return (v + a - 1) / a * a; }
void PadTo(QByteArray& d, qint64 size) { if (d.size() < size) d.append(QByteArray(size - d.size(), '\0')); }

bool Fail(QString* error, const QString& what) {
    if (error) *error = what;
    return false;
}

// ----------------------------------------------------------------------------------------------------------- name dictionary
// nn::util ResDic: a Patricia tree over the names, bits counted from the END of the string; entry 0 is the root (bit -1).
int Bit(const QByteArray& name, int b) {
    const int i = b >> 3;
    return i < name.size() ? (static_cast<uchar>(name[name.size() - 1 - i]) >> (b & 7)) & 1 : 0;
}
int FirstDiff(const QByteArray& a, const QByteArray& b) {
    const int bits = static_cast<int>(std::max(a.size(), b.size())) * 8;
    for (int i = 0; i < bits; ++i)
        if (Bit(a, i) != Bit(b, i)) return i;
    return -1;
}
struct DicEntry {
    int bit;
    int left, right;
    QByteArray name;
};
std::vector<DicEntry> BuildDic(const QList<QByteArray>& names) {
    std::vector<DicEntry> e{{-1, 0, 0, {}}};
    for (const QByteArray& n : names) {
        int p = 0, nx = e[0].left;
        while (e[p].bit < e[nx].bit) {
            p = nx;
            nx = Bit(n, e[nx].bit) ? e[nx].right : e[nx].left;
        }
        const int b = FirstDiff(n, e[nx].name);
        p = 0, nx = e[0].left;
        bool right_side = false;
        while (e[p].bit < e[nx].bit && e[nx].bit < b) {
            p = nx;
            right_side = Bit(n, e[p].bit) != 0;
            nx = right_side ? e[p].right : e[p].left;
        }
        const int k = static_cast<int>(e.size());
        DicEntry ne{b, 0, 0, n};
        if (Bit(n, b)) ne.left = nx, ne.right = k;
        else ne.left = k, ne.right = nx;
        e.push_back(ne);
        if (p == 0) e[0].left = k;
        else if (right_side) e[static_cast<size_t>(p)].right = k;
        else e[static_cast<size_t>(p)].left = k;
    }
    return e;
}

// ----------------------------------------------------------------------------------------------------------- BNTX model
struct Texture {
    qint64 brti = 0, size = 0; ///< record position and block size
    QByteArray name;
    QList<qint64> mips;        ///< data offsets (absolute)
    qint64 image = 0;          ///< image size
};
struct Reloc {
    int section;
    qint64 at;
};
struct Model {
    qint64 info = 0, str = 0, strings = 0, strings_end = 0, dic = 0, data = 0, rlt = 0;
    quint32 count = 0;
    QList<Texture> tex;
    QList<Reloc> relocs; ///< every relocated pointer, expanded
    QList<qint64> rlt_sections_size;
};

bool Parse(const QByteArray& b, Model& m, QString* error) {
    if (b.size() < 0x60 || !b.startsWith("BNTX") || b.mid(0x20, 4) != "NX  ") return Fail(error, QStringLiteral("not a BNTX"));
    m.str = U16(b, 0x16);
    m.rlt = U32(b, 0x18);
    m.count = U32(b, 0x24);
    m.info = static_cast<qint64>(U64(b, 0x28));
    m.data = static_cast<qint64>(U64(b, 0x30));
    m.dic = static_cast<qint64>(U64(b, 0x38));
    if (m.str + 0x14 > b.size() || b.mid(m.str, 4) != "_STR" || m.dic + 8 > b.size() || b.mid(m.dic, 4) != "_DIC" || m.data + 0x10 > b.size() ||
        b.mid(m.data, 4) != "BRTD" || m.rlt + 0x10 > b.size() || b.mid(m.rlt, 4) != "_RLT" || m.info + 8 * qint64(m.count) > b.size())
        return Fail(error, QStringLiteral("unexpected BNTX layout"));
    // strings: count (without the empty first one), then {u16 length, bytes, 0} aligned to 2
    const quint32 strings = U32(b, m.str + 0x10);
    m.strings = m.str + 0x14;
    qint64 o = m.strings;
    for (quint32 i = 0; i <= strings; ++i) {
        if (o + 2 > m.dic) return Fail(error, QStringLiteral("BNTX string table"));
        o = Align(o + 2 + U16(b, o) + 1, 2);
    }
    m.strings_end = o;
    for (quint32 i = 0; i < m.count; ++i) {
        Texture t;
        t.brti = static_cast<qint64>(U64(b, m.info + 8 * i));
        if (t.brti + 0xa0 > b.size() || b.mid(t.brti, 4) != "BRTI") return Fail(error, QStringLiteral("BNTX texture record"));
        t.size = U32(b, t.brti + 8);
        const qint64 name = static_cast<qint64>(U64(b, t.brti + 0x60)), mip = static_cast<qint64>(U64(b, t.brti + 0x70));
        const int mips = U16(b, t.brti + 0x16);
        t.name = b.mid(name + 2, U16(b, name));
        for (int k = 0; k < mips; ++k) t.mips << static_cast<qint64>(U64(b, mip + 8 * k));
        t.image = U32(b, t.brti + 0x50);
        m.tex << t;
    }
    const quint32 sections = U32(b, m.rlt + 8);
    qint64 entries = m.rlt + 0x10 + 0x18 * sections;
    for (quint32 s = 0; s < sections; ++s) {
        const qint64 sec = m.rlt + 0x10 + 0x18 * s;
        m.rlt_sections_size << U32(b, sec + 0xc);
        const quint32 first = U32(b, sec + 0x10), n = U32(b, sec + 0x14);
        for (quint32 i = first; i < first + n; ++i) {
            const qint64 e = entries + 8 * i;
            const qint64 at = U32(b, e);
            const int structs = U16(b, e + 4), ptrs = static_cast<uchar>(b[e + 6]), pad = static_cast<uchar>(b[e + 7]);
            for (int st = 0; st < structs; ++st)
                for (int p = 0; p < ptrs; ++p) m.relocs << Reloc{static_cast<int>(s), at + 8 * (qint64(st) * (ptrs + pad) + p)};
        }
    }
    return true;
}

} // namespace

namespace Bntx {

QStringList Names(const QByteArray& bntx) {
    Model m;
    QStringList out;
    if (!Parse(bntx, m, nullptr)) return out;
    for (const auto& t : m.tex) out << QString::fromLatin1(t.name);
    return out;
}

bool DictFinds(const QByteArray& b, const QString& name_in) {
    Model m;
    if (!Parse(b, m, nullptr)) return false;
    const QByteArray name = name_in.toLatin1();
    const auto entry = [&](int i) { return m.dic + 8 + 16 * qint64(i); };
    const auto bit = [&](int i) { return static_cast<int>(U32(b, entry(i))); };
    int p = 0, nx = U16(b, entry(0) + 4);
    while (bit(p) < bit(nx)) {
        p = nx;
        nx = Bit(name, bit(nx)) ? U16(b, entry(nx) + 6) : U16(b, entry(nx) + 4);
    }
    const qint64 s = static_cast<qint64>(U64(b, entry(nx) + 8));
    return b.mid(s + 2, U16(b, s)) == name;
}

// A texture to add: a copy of the record `src` of `file` (parsed as `model`), named `name`; its image data is copied too, or zero.
struct NewTex {
    const QByteArray* file;
    const Model* model;
    Texture src;
    QByteArray name;
    bool copy_data;
    quint32 format; ///< 0 = the source's
};

static QByteArray Add(const QByteArray& b, const Model& m, const QList<NewTex>& adds, QString* error) {
    const qint64 k = adds.size(), n = m.tex.size() + k;
    // ---- new layout
    const qint64 info = m.info, str = Align(info + 8 * n, 8);
    QByteArray strings = b.mid(m.strings, m.strings_end - m.strings);
    QList<qint64> new_name_at; // relative to the strings start
    for (const NewTex& a : adds) {
        const QByteArray& s = a.name;
        new_name_at << strings.size();
        QByteArray e(2, '\0');
        P16(e, 0, static_cast<quint16>(s.size()));
        e += s;
        e += '\0';
        strings += e;
        PadTo(strings, Align(strings.size(), 2));
    }
    const qint64 strings_at = str + 0x14, dic = Align(strings_at + strings.size(), 8);
    const qint64 brti0 = Align(dic + 8 + 16 * (n + 1), 8);
    QList<qint64> brti_at;
    qint64 o = brti0;
    for (qint64 i = 0; i < n; ++i) {
        brti_at << o;
        o += i < m.tex.size() ? m.tex[i].size : adds[static_cast<int>(i - m.tex.size())].src.size;
    }
    const qint64 brti_end = o, data = Align(brti_end + 0x10, 0x1000) - 0x10;
    const qint64 old_data_len = m.rlt - (m.data + 0x10);
    QList<qint64> new_data_at, new_data_len; // absolute
    o = data + 0x10 + old_data_len;
    for (const NewTex& a : adds) {
        const Texture& L = a.src;
        const qint64 tex_align = std::max<qint64>(0x200, U32(*a.file, L.brti + 0x54));
        const qint64 like_len = L.mips.isEmpty() ? 0 : (L.mips.last() - L.mips.first()) + (L.mips.size() == 1 ? L.image : 0);
        o = Align(o, tex_align);
        new_data_at << o;
        new_data_len << std::max(L.image, like_len);
        o = Align(o + new_data_len.last(), tex_align);
    }
    const qint64 rlt = Align(o, 0x1000);
    // ---- old offset -> new offset
    const qint64 str_shift = strings_at - m.strings, data_shift = data - m.data;
    const auto map = [&](qint64 v, bool* ok) -> qint64 {
        *ok = true;
        if (v < m.info) return v;
        if (v < m.info + 8 * qint64(m.count)) return v; // info array start stays
        if (v >= m.str && v < m.dic) return v + str_shift;
        if (v >= m.dic && v < m.dic + 8 + 16 * (qint64(m.count) + 1)) return v == m.dic ? dic : dic + (v - m.dic);
        for (int i = 0; i < m.tex.size(); ++i)
            if (v >= m.tex[i].brti && v < m.tex[i].brti + m.tex[i].size) return brti_at[i] + (v - m.tex[i].brti);
        if (v >= m.data && v < m.rlt) return v + data_shift;
        *ok = false;
        return v;
    };
    QByteArray out(rlt, '\0');
    std::memcpy(out.data(), b.constData(), static_cast<size_t>(m.info)); // header, NX, memory pool
    // _STR block header
    std::memcpy(out.data() + str, b.constData() + m.str, 0x14);
    P32(out, str + 0x10, U32(b, m.str + 0x10) + static_cast<quint32>(k));
    std::memcpy(out.data() + strings_at, strings.constData(), static_cast<size_t>(strings.size()));
    P32(out, str + 4, static_cast<quint32>(brti0 - str));
    P32(out, str + 8, static_cast<quint32>(brti0 - str));
    // texture records + data
    QList<Reloc> relocs;
    const auto keep_reloc = [&](int section, qint64 at) { relocs << Reloc{section, at}; };
    for (qint64 i = 0; i < n; ++i) {
        const bool added = i >= m.tex.size();
        const NewTex* a = added ? &adds[static_cast<int>(i - m.tex.size())] : nullptr;
        const QByteArray& sf = added ? *a->file : b; // the file the record comes from
        const Texture& src = added ? a->src : m.tex[static_cast<int>(i)];
        const qint64 at = brti_at[static_cast<int>(i)];
        std::memcpy(out.data() + at, sf.constData() + src.brti, static_cast<size_t>(src.size));
        for (int f = 0x60; f <= 0x90; f += 8) { // pointers inside the record
            const qint64 v = static_cast<qint64>(U64(sf, src.brti + f));
            if (v == 0) continue;
            bool ok = false;
            qint64 nv = map(v, &ok);
            if (added) {
                if (v >= src.brti && v < src.brti + src.size) nv = at + (v - src.brti);
                else if (f == 0x60) nv = strings_at + new_name_at[static_cast<int>(i - m.tex.size())];
            } else if (v >= src.brti && v < src.brti + src.size) {
                nv = at + (v - src.brti);
            }
            P64(out, at + f, static_cast<quint64>(nv));
        }
        // mip offsets (at the record's mip array)
        const qint64 mip_rel = static_cast<qint64>(U64(sf, src.brti + 0x70)) - src.brti;
        for (int mi = 0; mi < src.mips.size(); ++mi) {
            const qint64 nv = added ? new_data_at[static_cast<int>(i - m.tex.size())] + (src.mips[mi] - src.mips.first()) : src.mips[mi] + data_shift;
            P64(out, at + mip_rel + 8 * mi, static_cast<quint64>(nv));
        }
        if (added && a->format) P32(out, at + 0x1c, a->format);
        P32(out, at + 4, static_cast<quint32>(i + 1 < n ? brti_at[static_cast<int>(i + 1)] - at : data - at));
        P64(out, info + 8 * i, static_cast<quint64>(at));
        if (added) { // the copy gets the relocations of the record it copies
            for (const Reloc& r : a->model->relocs)
                if (r.at >= src.brti && r.at < src.brti + src.size) keep_reloc(r.section, at + (r.at - src.brti));
        }
    }
    // BRTD: header + old data at the same relative place
    std::memcpy(out.data() + data, b.constData() + m.data, 0x10);
    P32(out, data + 4, 0);
    P32(out, data + 8, static_cast<quint32>(rlt - data));
    std::memcpy(out.data() + data + 0x10, b.constData() + m.data + 0x10, static_cast<size_t>(old_data_len));
    for (qint64 i = 0; i < k; ++i) { // the added textures' images
        const NewTex& a = adds[static_cast<int>(i)];
        if (!a.copy_data || a.src.mips.isEmpty()) continue;
        const qint64 from = a.src.mips.first(), len = std::min<qint64>(new_data_len[static_cast<int>(i)], a.file->size() - from);
        if (len > 0) std::memcpy(out.data() + new_data_at[static_cast<int>(i)], a.file->constData() + from, static_cast<size_t>(len));
    }
    // dictionary
    QList<QByteArray> all;
    for (const auto& t : m.tex) all << t.name;
    for (const NewTex& a : adds) all << a.name;
    const std::vector<DicEntry> d = BuildDic(all);
    std::memcpy(out.data() + dic, "_DIC", 4);
    P32(out, dic + 4, static_cast<quint32>(n));
    QMap<QByteArray, qint64> str_of; // name -> its string entry
    {
        qint64 so = strings_at;
        for (qint64 i = 0; so < strings_at + strings.size(); ++i) {
            const int len = U16(out, so);
            str_of.insert(out.mid(so + 2, len), so);
            so = Align(so + 2 + len + 1, 2);
        }
    }
    for (size_t i = 0; i < d.size(); ++i) {
        const qint64 e = dic + 8 + 16 * qint64(i);
        P32(out, e, static_cast<quint32>(d[i].bit));
        P16(out, e + 4, static_cast<quint16>(d[i].left));
        P16(out, e + 6, static_cast<quint16>(d[i].right));
        P64(out, e + 8, static_cast<quint64>(str_of.value(d[i].name, strings_at)));
    }
    // header + NX
    P16(out, 0x16, static_cast<quint16>(str));
    P32(out, 0x18, static_cast<quint32>(rlt));
    P32(out, 0x24, static_cast<quint32>(n));
    P64(out, 0x28, static_cast<quint64>(info));
    P64(out, 0x30, static_cast<quint64>(data));
    P64(out, 0x38, static_cast<quint64>(dic));
    {
        bool ok = false;
        P32(out, 0x10, static_cast<quint32>(map(U32(b, 0x10), &ok))); // file name
    }
    // relocations: the old ones (moved), the new info array entries and dictionary entries
    QSet<qint64> seen;
    for (const Reloc& r : m.relocs) {
        if (r.at >= m.info && r.at < m.info + 8 * qint64(m.count)) continue;        // info array: written below
        if (r.at >= m.dic && r.at < m.dic + 8 + 16 * (qint64(m.count) + 1)) continue; // dictionary: below
        bool in_tex = false;
        for (int i = 0; i < m.tex.size() && !in_tex; ++i)
            if (r.at >= m.tex[i].brti && r.at < m.tex[i].brti + m.tex[i].size) {
                keep_reloc(r.section, brti_at[i] + (r.at - m.tex[i].brti));
                in_tex = true;
            }
        if (in_tex) continue;
        bool ok = false;
        const qint64 at = map(r.at, &ok);
        if (!ok) return Fail(error, QStringLiteral("BNTX pointer at 0x%1 not understood").arg(r.at, 0, 16)), QByteArray();
        keep_reloc(r.section, at);
    }
    for (qint64 i = 0; i < n; ++i) keep_reloc(0, info + 8 * i);
    for (qint64 i = 0; i <= n; ++i) keep_reloc(0, dic + 8 + 16 * i + 8);
    std::sort(relocs.begin(), relocs.end(), [](const Reloc& a, const Reloc& c) { return a.section != c.section ? a.section < c.section : a.at < c.at; });
    // _RLT: two sections like the original (0 = records, 1 = pointers into the data)
    QList<std::array<qint64, 2>> runs[2]; // {start, count}
    for (const Reloc& r : relocs) {
        if (seen.contains(r.at * 2 + r.section)) continue;
        seen.insert(r.at * 2 + r.section);
        auto& rs = runs[std::clamp(r.section, 0, 1)];
        if (!rs.isEmpty() && rs.last()[0] + 8 * rs.last()[1] == r.at && rs.last()[1] < 255) ++rs.last()[1];
        else rs.append({r.at, 1});
    }
    QByteArray rl(0x10 + 0x18 * 2, '\0');
    std::memcpy(rl.data(), "_RLT", 4);
    P32(rl, 4, static_cast<quint32>(rlt));
    P32(rl, 8, 2);
    const qint64 sec_pos[2] = {0, data}, sec_size[2] = {brti_end, rlt - data};
    quint32 index = 0;
    for (int s = 0; s < 2; ++s) {
        const qint64 sec = 0x10 + 0x18 * s;
        P32(rl, sec + 8, static_cast<quint32>(sec_pos[s]));
        P32(rl, sec + 0xc, static_cast<quint32>(sec_size[s]));
        P32(rl, sec + 0x10, index);
        P32(rl, sec + 0x14, static_cast<quint32>(runs[s].size()));
        index += static_cast<quint32>(runs[s].size());
    }
    for (int s = 0; s < 2; ++s)
        for (const auto& r : runs[s]) {
            QByteArray e(8, '\0');
            P32(e, 0, static_cast<quint32>(r[0]));
            P16(e, 4, 1);
            e[6] = static_cast<char>(r[1]);
            rl += e;
        }
    out += rl;
    P32(out, 0x1c, static_cast<quint32>(out.size()));
    return out;
}

} // namespace Bntx

namespace Bntx {

QByteArray AddCopies(const QByteArray& b, const QString& like_name, const QStringList& names, quint32 format, QString* error) {
    Model m;
    if (!Parse(b, m, error)) return {};
    int like = -1;
    for (int i = 0; i < m.tex.size(); ++i)
        if (m.tex[i].name == like_name.toLatin1()) like = i;
    if (like < 0) return Fail(error, QStringLiteral("texture %1 not found").arg(like_name)), QByteArray();
    QList<NewTex> adds;
    for (const QString& nm : names) adds << NewTex{&b, &m, m.tex[like], nm.toLatin1(), false, format};
    return Add(b, m, adds, error);
}

QByteArray AddFrom(const QByteArray& b, const QByteArray& from, const QStringList& names, QString* error) {
    Model m, f;
    if (!Parse(b, m, error) || !Parse(from, f, error)) return {};
    QList<NewTex> adds;
    for (const QString& nm : names) {
        const QByteArray want = nm.toLatin1();
        bool have = false;
        for (const Texture& t : m.tex) have = have || t.name == want;
        if (have) continue; // already there
        int at = -1;
        for (int i = 0; i < f.tex.size(); ++i)
            if (f.tex[i].name == want) at = i;
        if (at < 0) return Fail(error, QStringLiteral("texture %1 not found").arg(nm)), QByteArray();
        adds << NewTex{&from, &f, f.tex[at], want, true, 0};
    }
    if (adds.isEmpty()) return b;
    return Add(b, m, adds, error);
}

} // namespace Bntx

namespace Flan {

int AddPatternFrames(QByteArray& f, const QString& anchor, const QStringList& names, QString* error) {
    if (f.size() < 0x14 || !f.startsWith("FLAN")) {
        Fail(error, QStringLiteral("not a BFLAN"));
        return -1;
    }
    const int sections = U16(f, 0x10);
    qint64 pos = U16(f, 6); // header: magic, BOM, header size, version, file size (0x0c), section count (0x10)
    int changed = 0;
    for (int s = 0; s < sections && pos + 8 <= f.size(); ++s) {
        const qint64 size = U32(f, pos + 4);
        if (f.mid(pos, 4) != "pai1") {
            pos += size;
            continue;
        }
        QByteArray sec = f.mid(pos, size);
        const int ntex = U16(sec, 0x0c), nent = U16(sec, 0x0e);
        const qint64 ent_table = U32(sec, 0x10);
        QStringList tex;
        for (int i = 0; i < ntex; ++i) {
            const qint64 so = 0x14 + U32(sec, 0x14 + 4 * i);
            tex << QString::fromLatin1(sec.constData() + so);
        }
        if (!tex.contains(anchor)) {
            pos += size;
            continue;
        }
        // texture list again, with the new names
        const QStringList all = tex + names;
        QByteArray head(4 * all.size(), '\0'), strs;
        for (int i = 0; i < all.size(); ++i) {
            P32(head, 4 * i, static_cast<quint32>(head.size() + strs.size()));
            strs += all[i].toLatin1() + '\0';
        }
        QByteArray table = head + strs;
        PadTo(table, Align(table.size(), 4));
        const qint64 new_ent_table = 0x14 + table.size(), delta = new_ent_table - ent_table;
        QByteArray rest = sec.mid(ent_table);
        for (int e = 0; e < nent; ++e) P32(rest, 4 * e, U32(rest, 4 * e) + static_cast<quint32>(delta));
        // keys: find step patterns 0..n-1 and append frames (insertions shift what follows)
        float last_frame = 0;
        for (int e = 0; e < nent; ++e) {
            const qint64 eo = U32(rest, 4 * e) - new_ent_table;
            const int ntags = static_cast<uchar>(rest[eo + 28]);
            for (int t = 0; t < ntags; ++t) {
                const qint64 to = eo + U32(rest, eo + 32 + 4 * t);
                if (rest.mid(to, 4) != "FLTP") continue;
                const int ngroups = static_cast<uchar>(rest[to + 4]);
                for (int g = 0; g < ngroups; ++g) {
                    const qint64 go = to + U32(rest, to + 8 + 4 * g);
                    const int nkeys = U16(rest, go + 4);
                    const qint64 ko = go + U32(rest, go + 8);
                    bool sequence = nkeys > 0;
                    for (int i = 0; i < nkeys && sequence; ++i) sequence = F32(rest, ko + 8 * i) == float(i);
                    if (!sequence || nkeys != ntex) continue;
                    QByteArray add(8 * names.size(), '\0');
                    for (int i = 0; i < names.size(); ++i) {
                        PF(add, 8 * i, float(nkeys + i));
                        P16(add, 8 * i + 4, static_cast<quint16>(ntex + i));
                    }
                    const qint64 at = ko + 8 * nkeys, len = add.size();
                    rest.insert(at, add);
                    P16(rest, go + 4, static_cast<quint16>(nkeys + names.size()));
                    last_frame = std::max(last_frame, float(nkeys + names.size() - 1));
                    // everything after `at` moved: entry table, tag and group offsets of later structures
                    for (int e2 = 0; e2 < nent; ++e2) {
                        const qint64 eo2 = U32(rest, 4 * e2) - new_ent_table;
                        if (eo2 >= at) P32(rest, 4 * e2, U32(rest, 4 * e2) + static_cast<quint32>(len));
                    }
                    for (int t2 = t + 1; t2 < ntags; ++t2) P32(rest, eo + 32 + 4 * t2, U32(rest, eo + 32 + 4 * t2) + static_cast<quint32>(len));
                    for (int g2 = g + 1; g2 < ngroups; ++g2) P32(rest, to + 8 + 4 * g2, U32(rest, to + 8 + 4 * g2) + static_cast<quint32>(len));
                    ++changed;
                }
            }
        }
        QByteArray nsec = sec.left(0x14) + table + rest;
        P32(nsec, 4, static_cast<quint32>(nsec.size()));
        P16(nsec, 0x0c, static_cast<quint16>(all.size()));
        P32(nsec, 0x10, static_cast<quint32>(new_ent_table));
        if (U16(nsec, 8) < last_frame) P16(nsec, 8, static_cast<quint16>(last_frame));
        f.replace(pos, size, nsec);
        pos += nsec.size();
    }
    P32(f, 0x0c, static_cast<quint32>(f.size()));
    return changed;
}

} // namespace Flan
