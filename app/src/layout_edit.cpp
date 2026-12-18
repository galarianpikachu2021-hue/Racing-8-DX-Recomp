// SPDX-License-Identifier: GPL-3.0-or-later
#include "layout_edit.h"

#include <QList>
#include <QMap>
#include <cstring>

namespace {

// Header: "FLYT", byte order (u16), header size (u16), version (u32), file size (u32 at 0x0c), section count (u16 at 0x10).
// Section: magic, size (u32), body. Panes: flags (u8 at 8), name (24 bytes at 0x0c), position (f32 x, y, z at 0x2c), rotation,
// scale (f32 x, y at 0x44), size. Picture panes: material index (u16 at 0x64). Children of a pane are the sections between the
// "pas1" after it and the matching "pae1". Texture list "txl1" / material list "mat1": count (u16 at 8), offsets (u32 at 0x0c; for
// textures from 0x0c, for materials from the section start), then the data. A material: name (28 bytes), flags (u32: bits 0-1 =
// texture maps), 12 bytes, then the texture maps (4 bytes each: u16 texture index, wrap modes) at 0x2c.

quint16 U16(const QByteArray& d, qint64 o) { quint16 v; std::memcpy(&v, d.constData() + o, 2); return v; }
quint32 U32(const QByteArray& d, qint64 o) { quint32 v; std::memcpy(&v, d.constData() + o, 4); return v; }
void P16(QByteArray& d, qint64 o, quint16 v) { std::memcpy(d.data() + o, &v, 2); }
void P32(QByteArray& d, qint64 o, quint32 v) { std::memcpy(d.data() + o, &v, 4); }
void PF(QByteArray& d, qint64 o, float v) { std::memcpy(d.data() + o, &v, 4); }
float F32(const QByteArray& d, qint64 o) { float v; std::memcpy(&v, d.constData() + o, 4); return v; }

struct Section {
    QByteArray magic;
    qint64 pos = 0, size = 0;
};

bool IsPane(const QByteArray& m) {
    return m == "pan1" || m == "pic1" || m == "txt1" || m == "wnd1" || m == "bnd1" || m == "prt1" || m == "scr1" || m == "ali1";
}

bool Sections(const QByteArray& b, QList<Section>& out) {
    if (b.size() < 0x14 || !b.startsWith("FLYT")) return false;
    qint64 pos = U16(b, 6);
    const int n = U16(b, 0x10);
    for (int i = 0; i < n; ++i) {
        if (pos + 8 > b.size()) return false;
        const qint64 size = U32(b, pos + 4);
        if (size < 8 || pos + size > b.size()) return false;
        out << Section{b.mid(pos, 4), pos, size};
        pos += size;
    }
    return true;
}

QString PaneName(const QByteArray& b, qint64 pos) { return QString::fromLatin1(b.mid(pos + 0x0c, 24).split('\0').first()); }

int FindPane(const QByteArray& b, const QList<Section>& s, const QString& name) {
    for (int i = 0; i < s.size(); ++i)
        if (IsPane(s[i].magic) && PaneName(b, s[i].pos) == name) return i;
    return -1;
}

/// The sections of pane `i` with its user data and children: [i, end).
int SubtreeEnd(const QList<Section>& s, int i) {
    int k = i + 1;
    while (k < s.size() && s[k].magic == "usd1") ++k;
    if (k >= s.size() || s[k].magic != "pas1") return k;
    int depth = 0;
    for (; k < s.size(); ++k) {
        if (s[k].magic == "pas1") ++depth;
        if (s[k].magic == "pae1" && --depth == 0) return k + 1;
    }
    return -1;
}

QStringList TextureList(const QByteArray& b, const Section& t) {
    QStringList out;
    const int n = U16(b, t.pos + 8);
    const qint64 base = t.pos + 0x0c;
    for (int i = 0; i < n; ++i) {
        const qint64 o = base + U32(b, base + 4 * i);
        out << QString::fromLatin1(b.constData() + o);
    }
    return out;
}

QByteArray WriteTextureList(const QStringList& names) {
    QByteArray body(4 * names.size(), '\0');
    for (int i = 0; i < names.size(); ++i) {
        P32(body, 4 * i, static_cast<quint32>(body.size()));
        body += names[i].toLatin1();
        body += '\0';
    }
    while (body.size() % 4) body += '\0';
    QByteArray out(0x0c, '\0');
    std::memcpy(out.data(), "txl1", 4);
    P32(out, 4, static_cast<quint32>(0x0c + body.size()));
    P16(out, 8, static_cast<quint16>(names.size()));
    return out + body;
}

QList<QByteArray> Materials(const QByteArray& b, const Section& m) {
    QList<QByteArray> out;
    const int n = U16(b, m.pos + 8);
    for (int i = 0; i < n; ++i) {
        const qint64 s = U32(b, m.pos + 0x0c + 4 * i), e = i + 1 < n ? U32(b, m.pos + 0x0c + 4 * (i + 1)) : m.size;
        out << b.mid(m.pos + s, e - s);
    }
    return out;
}

QByteArray WriteMaterials(const QList<QByteArray>& mats) {
    QByteArray out(0x0c + 4 * mats.size(), '\0');
    std::memcpy(out.data(), "mat1", 4);
    P16(out, 8, static_cast<quint16>(mats.size()));
    for (int i = 0; i < mats.size(); ++i) {
        P32(out, 0x0c + 4 * i, static_cast<quint32>(out.size()));
        out += mats[i];
    }
    while (out.size() % 4) out += '\0';
    P32(out, 4, static_cast<quint32>(out.size()));
    return out;
}

bool Fail(QString* error, const QString& why) {
    if (error) *error = why;
    return false;
}

} // namespace

namespace Flyt {

QByteArray CopyPanes(const QByteArray& dst, const QByteArray& src, const QString& pane, const QString& parent, QStringList* textures,
                     QString* error, const QString& as) {
    QList<Section> ds, ss;
    if (!Sections(dst, ds) || !Sections(src, ss)) return Fail(error, QStringLiteral("not a layout")), QByteArray();
    const QByteArray new_name = (as.isEmpty() ? pane : as).toLatin1();
    if (new_name.size() >= 24) return Fail(error, QStringLiteral("pane name too long")), QByteArray();
    if (FindPane(dst, ds, QString::fromLatin1(new_name)) >= 0) return dst;
    const int from = FindPane(src, ss, pane), to = from < 0 ? -1 : SubtreeEnd(ss, from);
    if (from < 0 || to < 0) return Fail(error, QStringLiteral("pane %1 not found").arg(pane)), QByteArray();
    const int par = FindPane(dst, ds, parent), par_end = par < 0 ? -1 : SubtreeEnd(ds, par);
    if (par < 0 || par_end < 0 || ds[par_end - 1].magic != "pae1")
        return Fail(error, QStringLiteral("pane %1 with children not found").arg(parent)), QByteArray();
    int dtxl = -1, dmat = -1, stxl = -1, smat = -1;
    for (int i = 0; i < ds.size(); ++i) {
        if (ds[i].magic == "txl1") dtxl = i;
        if (ds[i].magic == "mat1") dmat = i;
    }
    for (int i = 0; i < ss.size(); ++i) {
        if (ss[i].magic == "txl1") stxl = i;
        if (ss[i].magic == "mat1") smat = i;
    }
    if (dtxl < 0 || dmat < 0 || stxl < 0 || smat < 0 || dtxl > dmat) return Fail(error, QStringLiteral("layout without materials")), QByteArray();
    QStringList dtex = TextureList(dst, ds[dtxl]);
    const QStringList stex = TextureList(src, ss[stxl]);
    QList<QByteArray> dmats = Materials(dst, ds[dmat]);
    const QList<QByteArray> smats = Materials(src, ss[smat]);
    // the copied sections, and where in them picture panes keep a material index (also inside part property overrides)
    QByteArray copy = src.mid(ss[from].pos, ss[to - 1].pos + ss[to - 1].size - ss[from].pos);
    QList<qint64> material_at;
    for (int i = from; i < to; ++i) {
        const qint64 rel = ss[i].pos - ss[from].pos;
        const QByteArray& m = ss[i].magic;
        if (m == "wnd1" || m == "txt1") return Fail(error, QStringLiteral("%1 panes are not supported").arg(QString::fromLatin1(m))), QByteArray();
        if (m == "pic1") material_at << rel + 0x64;
        if (m == "prt1") {
            for (qint64 o = 0x54; o + 0x68 <= ss[i].size; o += 4) {
                const QByteArray tag = copy.mid(rel + o, 4);
                if (tag == "wnd1" || tag == "txt1") return Fail(error, QStringLiteral("part overrides with %1 are not supported").arg(QString::fromLatin1(tag))), QByteArray();
                if (tag == "pic1" && U32(copy, rel + o + 4) >= 0x68 && o + U32(copy, rel + o + 4) <= ss[i].size) material_at << rel + o + 0x64;
            }
        }
    }
    { // the copy's name
        QByteArray field(24, '\0');
        std::memcpy(field.data(), new_name.constData(), static_cast<size_t>(new_name.size()));
        copy.replace(0x0c, 24, field);
    }
    QMap<int, int> new_index; // source material -> destination material
    for (const qint64 at : material_at) {
        const int mi = U16(copy, at);
        if (mi >= smats.size()) return Fail(error, QStringLiteral("material %1 out of range").arg(mi)), QByteArray();
        if (!new_index.contains(mi)) {
            QByteArray mat = smats[mi];
            if (mat.size() < 0x2c) return Fail(error, QStringLiteral("short material")), QByteArray();
            const int maps = static_cast<int>(U32(mat, 0x1c) & 3);
            if (mat.size() < 0x2c + 4 * maps) return Fail(error, QStringLiteral("short material")), QByteArray();
            for (int k = 0; k < maps; ++k) {
                const int ti = U16(mat, 0x2c + 4 * k);
                if (ti >= stex.size()) return Fail(error, QStringLiteral("texture %1 out of range").arg(ti)), QByteArray();
                int di = static_cast<int>(dtex.indexOf(stex[ti]));
                if (di < 0) {
                    di = static_cast<int>(dtex.size());
                    dtex << stex[ti];
                }
                if (textures && !textures->contains(stex[ti])) *textures << stex[ti];
                P16(mat, 0x2c + 4 * k, static_cast<quint16>(di));
            }
            new_index.insert(mi, static_cast<int>(dmats.size()));
            dmats << mat;
        }
        P16(copy, at, static_cast<quint16>(new_index.value(mi)));
    }
    // the new file: sections in order, the texture and material lists written again, the copy before the parent's last "pae1"
    QByteArray out = dst.left(ds[0].pos);
    for (int i = 0; i < ds.size(); ++i) {
        if (i == dtxl) out += WriteTextureList(dtex);
        else if (i == dmat) out += WriteMaterials(dmats);
        else {
            if (i == par_end - 1) out += copy;
            out += dst.mid(ds[i].pos, ds[i].size);
        }
    }
    P32(out, 0x0c, static_cast<quint32>(out.size()));
    P16(out, 0x10, static_cast<quint16>(ds.size() + (to - from)));
    return out;
}

bool SetPane(QByteArray& flyt, const QString& pane, float x, float y, float scale_x, float scale_y) {
    QList<Section> s;
    const int i = Sections(flyt, s) ? FindPane(flyt, s, pane) : -1;
    if (i < 0) return false;
    PF(flyt, s[i].pos + 0x2c, x);
    PF(flyt, s[i].pos + 0x30, y);
    PF(flyt, s[i].pos + 0x44, scale_x);
    PF(flyt, s[i].pos + 0x48, scale_y);
    return true;
}

bool HasPane(const QByteArray& flyt, const QString& pane) {
    QList<Section> s;
    return Sections(flyt, s) && FindPane(flyt, s, pane) >= 0;
}

bool SetVisible(QByteArray& flyt, const QString& pane, bool visible) {
    QList<Section> s;
    const int i = Sections(flyt, s) ? FindPane(flyt, s, pane) : -1;
    if (i < 0) return false;
    flyt[s[i].pos + 8] = static_cast<char>((static_cast<uchar>(flyt[s[i].pos + 8]) & ~1u) | (visible ? 1u : 0u));
    return true;
}

bool PanePosition(const QByteArray& flyt, const QString& pane, float* x, float* y) {
    QList<Section> s;
    const int i = Sections(flyt, s) ? FindPane(flyt, s, pane) : -1;
    if (i < 0) return false;
    if (x) *x = F32(flyt, s[i].pos + 0x2c);
    if (y) *y = F32(flyt, s[i].pos + 0x30);
    return true;
}

QStringList Textures(const QByteArray& flyt) {
    QList<Section> s;
    if (!Sections(flyt, s)) return {};
    for (const Section& t : s)
        if (t.magic == "txl1") return TextureList(flyt, t);
    return {};
}

} // namespace Flyt
