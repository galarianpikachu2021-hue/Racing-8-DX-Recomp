// SPDX-License-Identifier: GPL-3.0-or-later
#include "ctgp_ceremony.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace CtgpCeremony {
namespace {

constexpr int kFirstCtgpCourse = 124; ///< course ids from here on are CTGP's

// ---------------------------------------------------------------------------------------------------------------------- bytes
quint16 U16(const QByteArray& d, qint64 o) { return static_cast<quint16>(static_cast<uchar>(d[o]) | (static_cast<uchar>(d[o + 1]) << 8)); }
quint32 U32(const QByteArray& d, qint64 o) { return U16(d, o) | (static_cast<quint32>(U16(d, o + 2)) << 16); }
quint64 U64(const QByteArray& d, qint64 o) { return U32(d, o) | (static_cast<quint64>(U32(d, o + 4)) << 32); }
void W32(QByteArray& d, qint64 o, quint32 v) {
    for (int i = 0; i < 4; ++i) d[o + i] = static_cast<char>((v >> (8 * i)) & 0xFF);
}

// ---------------------------------------------------------------------------------------------------------------------- BNTX
struct Tex {
    QString name;
    int w = 0, h = 0, mips = 1, blk_log2 = 0;
    quint32 fmt = 0;
    QList<qint64> mip_off; ///< from the start of the BNTX
    qint64 brti = 0;       ///< position of the BRTI record in the buffer
};

/// The textures of the BNTX that starts at `base` of `buf` (the records are found by their signature, as the container is read-only here).
QList<Tex> ParseBntx(const QByteArray& buf, qint64 base) {
    QList<Tex> out;
    if (base < 0 || base + 0x40 > buf.size() || buf.mid(base, 4) != "BNTX") return out;
    qint64 at = base;
    while ((at = buf.indexOf("BRTI", at + 4)) >= 0) {
        if (at + 0x80 > buf.size()) break;
        Tex t;
        t.brti = at;
        t.mips = U16(buf, at + 0x16);
        t.fmt = U32(buf, at + 0x1c);
        t.w = static_cast<int>(U32(buf, at + 0x24));
        t.h = static_cast<int>(U32(buf, at + 0x28));
        t.blk_log2 = static_cast<int>(U32(buf, at + 0x34));
        const qint64 name_at = base + static_cast<qint64>(U64(buf, at + 0x60));
        const qint64 mip_at = base + static_cast<qint64>(U64(buf, at + 0x70));
        if (t.w <= 0 || t.h <= 0 || t.mips < 1 || t.mips > 16 || name_at + 2 > buf.size() || mip_at + 8 * t.mips > buf.size()) continue;
        const int len = U16(buf, name_at);
        if (name_at + 2 + len > buf.size()) continue;
        t.name = QString::fromLatin1(buf.mid(name_at + 2, len));
        for (int i = 0; i < t.mips; ++i) t.mip_off << base + static_cast<qint64>(U64(buf, mip_at + 8 * i));
        out << t;
    }
    return out;
}

/// Tegra block-linear layout of a level: block height (log2, in GOBs) is the texture's, reduced for levels with few rows.
int BlockHeightLog2(int base, int rows_in_blocks) {
    const int gobs = std::max(1, (rows_in_blocks + 7) / 8);
    int l = 0;
    while ((1 << l) < gobs) ++l;
    return std::min(base, l);
}
/// Byte position of the block (xb, yb) of a level, relative to the level's start.
inline qint64 BlockPos(int xb, int yb, int bytes_per_block, int pitch_gobs, int bh_log2) {
    const qint64 x = static_cast<qint64>(xb) * bytes_per_block;
    const qint64 bh = qint64(1) << bh_log2;
    const qint64 gob_row = yb / 8;
    return ((gob_row / bh) * pitch_gobs * bh + (x / 64) * bh + (gob_row % bh)) * 512 + ((x % 64) / 32) * 256 + ((yb % 8) / 2) * 64 +
           ((x % 32) / 16) * 32 + (yb % 2) * 16 + (x % 16);
}

// ---------------------------------------------------------------------------------------------------------------------- BC1 / BC3
struct Rgb {
    int r, g, b;
};
/// A plain RGBA8 image (rows top to bottom).
struct Image {
    int w = 0, h = 0;
    std::vector<uchar> px;
    bool isNull() const { return w <= 0 || h <= 0; }
    void set(int x, int y, int r, int g, int b, int a) {
        uchar* p = &px[(static_cast<size_t>(y) * w + x) * 4];
        p[0] = static_cast<uchar>(r), p[1] = static_cast<uchar>(g), p[2] = static_cast<uchar>(b), p[3] = static_cast<uchar>(a);
    }
    const uchar* at(int x, int y) const { return &px[(static_cast<size_t>(y) * w + x) * 4]; }
};
/// A premultiplied float overlay (r, g, b, a in 0..255 each, rgb already multiplied by a/255).
struct Overlay {
    int w = 0, h = 0;
    std::vector<float> px;
    const float* at(int x, int y) const { return &px[(static_cast<size_t>(y) * w + x) * 4]; }
};
Rgb Expand565(quint32 v) {
    const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
    return {(r * 255 + 15) / 31, (g * 255 + 31) / 63, (b * 255 + 15) / 31};
}
quint32 Pack565(double r, double g, double b) {
    const auto q = [](double v, int max) { return static_cast<quint32>(std::clamp(static_cast<int>(std::lround(v * max / 255.0)), 0, max)); };
    return (q(r, 31) << 11) | (q(g, 63) << 5) | q(b, 31);
}

/// 16 pixels (row by row) of a BC1 colour block. `four` forces the 4-colour mode (the colour half of BC3).
void DecodeBc1(const uchar* b, std::array<Rgb, 16>& px, std::array<bool, 16>* clear, bool four) {
    const quint32 c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
    const Rgb a = Expand565(c0), d = Expand565(c1);
    std::array<Rgb, 4> pal{a, d, {}, {}};
    const bool opaque4 = four || c0 > c1;
    if (opaque4) {
        pal[2] = {(2 * a.r + d.r) / 3, (2 * a.g + d.g) / 3, (2 * a.b + d.b) / 3};
        pal[3] = {(a.r + 2 * d.r) / 3, (a.g + 2 * d.g) / 3, (a.b + 2 * d.b) / 3};
    } else {
        pal[2] = {(a.r + d.r) / 2, (a.g + d.g) / 2, (a.b + d.b) / 2};
        pal[3] = {0, 0, 0};
    }
    const quint32 bits = b[4] | (b[5] << 8) | (b[6] << 16) | (static_cast<quint32>(b[7]) << 24);
    for (int i = 0; i < 16; ++i) {
        const int ix = (bits >> (2 * i)) & 3;
        px[static_cast<size_t>(i)] = pal[static_cast<size_t>(ix)];
        if (clear) (*clear)[static_cast<size_t>(i)] = !opaque4 && ix == 3;
    }
}

/// A BC1 block for 16 pixels: endpoints from the principal axis of the colours, indices to the nearest of the four.
void EncodeBc1(const std::array<Rgb, 16>& px, uchar* out) {
    double mean[3] = {0, 0, 0};
    for (const Rgb& p : px) {
        mean[0] += p.r;
        mean[1] += p.g;
        mean[2] += p.b;
    }
    for (double& m : mean) m /= 16.0;
    double cov[3][3] = {};
    for (const Rgb& p : px) {
        const double d[3] = {p.r - mean[0], p.g - mean[1], p.b - mean[2]};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) cov[i][j] += d[i] * d[j];
    }
    double axis[3] = {1, 1, 1};
    for (int it = 0; it < 8; ++it) { // power iteration
        double n[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) n[i] += cov[i][j] * axis[j];
        const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-9) break;
        for (int i = 0; i < 3; ++i) axis[i] = n[i] / len;
    }
    double lo = 1e30, hi = -1e30;
    size_t lo_i = 0, hi_i = 0;
    for (size_t i = 0; i < 16; ++i) {
        const double t = (px[i].r - mean[0]) * axis[0] + (px[i].g - mean[1]) * axis[1] + (px[i].b - mean[2]) * axis[2];
        if (t < lo) lo = t, lo_i = i;
        if (t > hi) hi = t, hi_i = i;
    }
    quint32 e0 = Pack565(px[hi_i].r, px[hi_i].g, px[hi_i].b), e1 = Pack565(px[lo_i].r, px[lo_i].g, px[lo_i].b);
    quint32 bits = 0;
    if (e0 == e1) { // one colour: every index 0
        out[0] = e0 & 255, out[1] = e0 >> 8, out[2] = e1 & 255, out[3] = e1 >> 8;
        out[4] = out[5] = out[6] = out[7] = 0;
        return;
    }
    if (e0 < e1) std::swap(e0, e1); // e0 > e1: the four-colour mode
    const Rgb a = Expand565(e0), d = Expand565(e1);
    const std::array<Rgb, 4> pal{a, d, Rgb{(2 * a.r + d.r) / 3, (2 * a.g + d.g) / 3, (2 * a.b + d.b) / 3},
                                 Rgb{(a.r + 2 * d.r) / 3, (a.g + 2 * d.g) / 3, (a.b + 2 * d.b) / 3}};
    for (size_t i = 0; i < 16; ++i) {
        int best = 0;
        long best_d = 1L << 60;
        for (int k = 0; k < 4; ++k) {
            const long dr = px[i].r - pal[static_cast<size_t>(k)].r, dg = px[i].g - pal[static_cast<size_t>(k)].g, db = px[i].b - pal[static_cast<size_t>(k)].b;
            const long dist = dr * dr + dg * dg + db * db;
            if (dist < best_d) best_d = dist, best = k;
        }
        bits |= static_cast<quint32>(best) << (2 * i);
    }
    out[0] = e0 & 255, out[1] = e0 >> 8, out[2] = e1 & 255, out[3] = e1 >> 8;
    for (int k = 0; k < 4; ++k) out[4 + k] = (bits >> (8 * k)) & 255;
}

/// The 8-bit alpha of a BC3 alpha block, 16 values.
void DecodeBc3Alpha(const uchar* b, std::array<int, 16>& a) {
    std::array<int, 8> pal{b[0], b[1], 0, 0, 0, 0, 0, 0};
    if (b[0] > b[1]) {
        for (int i = 1; i <= 6; ++i) pal[static_cast<size_t>(i + 1)] = ((7 - i) * b[0] + i * b[1]) / 7;
    } else {
        for (int i = 1; i <= 4; ++i) pal[static_cast<size_t>(i + 1)] = ((5 - i) * b[0] + i * b[1]) / 5;
        pal[6] = 0;
        pal[7] = 255;
    }
    quint64 bits = 0;
    for (int i = 0; i < 6; ++i) bits |= static_cast<quint64>(b[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i) a[static_cast<size_t>(i)] = pal[(bits >> (3 * i)) & 7];
}

// ---- BC7 (the tables were taken from a reference decoder and the whole decoder checked against it on random blocks of every mode)
#include "ctgp_ceremony_bc7.inc"

/// One BC7 block: 16 RGBA pixels (row by row).
void DecodeBc7(const uchar* b, std::array<std::array<int, 4>, 16>& out) {
    struct Mode { int subsets, part_bits, rot_bits, isel_bits, color_bits, alpha_bits, pbit_kind, index_bits, index2_bits; };
    static constexpr Mode kModes[8] = {{3, 4, 0, 0, 4, 0, 1, 3, 0}, {2, 6, 0, 0, 6, 0, 2, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 2, 0},
                                       {1, 0, 2, 1, 5, 6, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 2, 0}};
    static constexpr int kW2[4] = {0, 21, 43, 64}, kW3[8] = {0, 9, 18, 27, 37, 46, 55, 64},
                         kW4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    int pos = 0;
    const auto rd = [&](int n) {
        int r = 0;
        for (int i = 0; i < n; ++i, ++pos) r |= ((b[pos >> 3] >> (pos & 7)) & 1) << i;
        return r;
    };
    const auto weight = [&](int bits, int ix) { return bits == 2 ? kW2[ix] : bits == 3 ? kW3[ix] : kW4[ix]; };
    int mode = 0;
    while (mode < 8 && !rd(1)) ++mode;
    if (mode >= 8) { // reserved: transparent black
        for (auto& p : out) p = {0, 0, 0, 0};
        return;
    }
    const Mode m = kModes[mode];
    const int part = rd(m.part_bits), rot = rd(m.rot_bits), isel = rd(m.isel_bits), ne = m.subsets * 2;
    int ch[3][6] = {}, al[6] = {}, pbits[6] = {};
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < ne; ++i) ch[k][i] = rd(m.color_bits);
    if (m.alpha_bits)
        for (int i = 0; i < ne; ++i) al[i] = rd(m.alpha_bits);
    if (m.pbit_kind == 1)
        for (int i = 0; i < ne; ++i) pbits[i] = rd(1);
    else if (m.pbit_kind == 2) {
        int shared[3] = {};
        for (int s = 0; s < m.subsets; ++s) shared[s] = rd(1);
        for (int i = 0; i < ne; ++i) pbits[i] = shared[i / 2];
    }
    const auto expand = [](int x, int nb) { return (x << (8 - nb)) | (x >> (2 * nb - 8)); };
    int ep[6][4];
    for (int i = 0; i < ne; ++i) {
        for (int k = 0; k < 3; ++k) {
            int x = ch[k][i], nb = m.color_bits;
            if (m.pbit_kind) x = (x << 1) | pbits[i], nb++;
            ep[i][k] = expand(x, nb);
        }
        if (m.alpha_bits) {
            int x = al[i], nb = m.alpha_bits;
            if (m.pbit_kind) x = (x << 1) | pbits[i], nb++;
            ep[i][3] = expand(x, nb);
        } else ep[i][3] = 255;
    }
    const char* smap = m.subsets == 2 ? kPart2[part] : m.subsets == 3 ? kPart3[part] : nullptr;
    const int anchors[3] = {0, m.subsets == 2 ? kAnchor2[part] : m.subsets == 3 ? kAnchor3a[part] : 0, m.subsets == 3 ? kAnchor3b[part] : 0};
    bool is_anchor[16] = {};
    for (int s = 0; s < m.subsets; ++s) is_anchor[anchors[s]] = true;
    int idx[16], idx2[16] = {};
    for (int i = 0; i < 16; ++i) idx[i] = rd(is_anchor[i] ? m.index_bits - 1 : m.index_bits);
    if (m.index2_bits)
        for (int i = 0; i < 16; ++i) idx2[i] = rd(i == 0 ? m.index2_bits - 1 : m.index2_bits);
    for (int i = 0; i < 16; ++i) {
        const int s = smap ? smap[i] - '0' : 0;
        const int* e0 = ep[2 * s];
        const int* e1 = ep[2 * s + 1];
        int wc, wa;
        if (!m.index2_bits) wc = wa = weight(m.index_bits, idx[i]);
        else {
            wc = isel ? weight(m.index2_bits, idx2[i]) : weight(m.index_bits, idx[i]);
            wa = isel ? weight(m.index_bits, idx[i]) : weight(m.index2_bits, idx2[i]);
        }
        std::array<int, 4> c;
        for (int k = 0; k < 3; ++k) c[static_cast<size_t>(k)] = (e0[k] * (64 - wc) + e1[k] * wc + 32) >> 6;
        c[3] = (e0[3] * (64 - wa) + e1[3] * wa + 32) >> 6;
        if (rot) std::swap(c[static_cast<size_t>(rot == 1 ? 0 : rot == 2 ? 1 : 2)], c[3]);
        out[static_cast<size_t>(i)] = c;
    }
}

void DecodeBc4Snorm(const uchar* b, std::array<int, 16>& v);

/// Level of a texture as RGBA (BC1, BC3, BC4, BC5, BC7, RGB565 and RGBA8). BC5 (normal maps): x, y in red and green (0..255 for
/// -1..1 when signed), the rebuilt z in blue.
Image DecodeLevel(const QByteArray& buf, const Tex& t, int level, QString* error) {
    const int w = std::max(1, t.w >> level), h = std::max(1, t.h >> level);
    const int family = static_cast<int>(t.fmt >> 8);
    Image img;
    img.w = w;
    img.h = h;
    img.px.assign(static_cast<size_t>(w) * h * 4, 0);
    const qint64 start = t.mip_off.value(level, -1);
    if (start < 0) return {};
    if (family == 0x0b) { // RGBA8
        const int pitch = (w * 4 + 63) / 64;
        const int bl = BlockHeightLog2(t.blk_log2, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const qint64 p = start + BlockPos(x, y, 4, pitch, bl);
                if (p + 4 > buf.size()) return {};
                const uchar* s = reinterpret_cast<const uchar*>(buf.constData() + p);
                img.set(x, y, s[0], s[1], s[2], s[3]);
            }
        return img;
    }
    if (family == 0x07) { // R5G6B5, 2 bytes a pixel
        const int pitch = (w * 2 + 63) / 64;
        const int bl = BlockHeightLog2(t.blk_log2, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const qint64 p = start + BlockPos(x, y, 2, pitch, bl);
                if (p + 2 > buf.size()) return {};
                const quint32 v = static_cast<uchar>(buf[p]) | (static_cast<uchar>(buf[p + 1]) << 8);
                const Rgb c = Expand565(v);
                img.set(x, y, c.r, c.g, c.b, 255);
            }
        return img;
    }
    const int bpb = family == 0x1a || family == 0x1d ? 8 : 16;
    if (family != 0x1a && family != 0x1c && family != 0x1b && family != 0x20 && family != 0x1d && family != 0x1e) {
        if (error) *error = QStringLiteral("texture format 0x%1 is not handled").arg(t.fmt, 0, 16);
        return {};
    }
    const int wb = (w + 3) / 4, hb = (h + 3) / 4, pitch = (wb * bpb + 63) / 64, bl = BlockHeightLog2(t.blk_log2, hb);
    for (int by = 0; by < hb; ++by)
        for (int bx = 0; bx < wb; ++bx) {
            const qint64 p = start + BlockPos(bx, by, bpb, pitch, bl);
            if (p + bpb > buf.size()) return {};
            const uchar* s = reinterpret_cast<const uchar*>(buf.constData() + p);
            std::array<Rgb, 16> px;
            std::array<int, 16> alpha;
            alpha.fill(255);
            if (family == 0x1e) { // BC5: two channels
                std::array<int, 16> x, y;
                if ((t.fmt & 0xff) == 2) {
                    DecodeBc4Snorm(s, x), DecodeBc4Snorm(s + 8, y);
                    for (int& v : x) v = (v + 127) * 255 / 254;
                    for (int& v : y) v = (v + 127) * 255 / 254;
                } else DecodeBc3Alpha(s, x), DecodeBc3Alpha(s + 8, y);
                for (size_t i = 0; i < 16; ++i) {
                    const float nx = x[i] / 127.5f - 1.0f, ny = y[i] / 127.5f - 1.0f;
                    const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                    px[i] = {x[i], y[i], static_cast<int>(nz * 127.5f + 127.5f)};
                }
            } else if (family == 0x1d) { // BC4: one channel, shown as grey
                std::array<int, 16> v;
                DecodeBc3Alpha(s, v);
                for (size_t i = 0; i < 16; ++i) px[i] = {v[i], v[i], v[i]};
            } else if (family == 0x20) {
                std::array<std::array<int, 4>, 16> c7;
                DecodeBc7(s, c7);
                for (size_t i = 0; i < 16; ++i) px[i] = {c7[i][0], c7[i][1], c7[i][2]}, alpha[i] = c7[i][3];
            } else if (family == 0x1a) {
                std::array<bool, 16> clear{};
                DecodeBc1(s, px, &clear, false);
                for (size_t i = 0; i < 16; ++i) alpha[i] = clear[i] ? 0 : 255;
            } else {
                if (family == 0x1c) DecodeBc3Alpha(s, alpha);
                DecodeBc1(s + 8, px, nullptr, true);
            }
            for (int i = 0; i < 16; ++i) {
                const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x < w && y < h) img.set(x, y, px[static_cast<size_t>(i)].r, px[static_cast<size_t>(i)].g, px[static_cast<size_t>(i)].b, alpha[static_cast<size_t>(i)]);
            }
        }
    return img;
}

// ---------------------------------------------------------------------------------------------------------------------- emblem
// Where the emblem is in the Booster Course Pass trophy's metal textures (1024x1024, BC1; found by looking at them): a disc.
constexpr double kEmblemCx = 136.0, kEmblemCy = 142.0, kEmblemR = 123.0;
constexpr int kOverlaySize = 320;
constexpr int kMaxLevel = 6; ///< levels beyond (16 px and smaller) keep the DLC's emblem: it is not visible from where the trophy is shown
// Inside a cup icon (ym_CupIcon*_130x130^h, 210x210) the round emblem is centred and 189 px wide.
constexpr double kIconSize = 210.0, kIconR = 94.5;

/// The emblem as a premultiplied overlay for the trophy texture's level 0: the icon's circle scaled onto the trophy's, edge anti-aliased.
Overlay EmblemOverlay(const Image& icon) {
    Overlay ov;
    ov.w = ov.h = kOverlaySize;
    ov.px.assign(static_cast<size_t>(kOverlaySize) * kOverlaySize * 4, 0.f);
    const double icon_r = kIconR * icon.w / kIconSize;
    const double s = kEmblemR / icon_r;
    for (int y = 0; y < kOverlaySize; ++y)
        for (int x = 0; x < kOverlaySize; ++x) {
            const double dx = x + 0.5 - kEmblemCx, dy = y + 0.5 - kEmblemCy;
            const double cover = std::clamp(kEmblemR - std::hypot(dx, dy) + 0.5, 0.0, 1.0);
            if (cover <= 0) continue;
            // bilinear sample of the icon at the matching point
            const double u = dx / s + icon.w / 2.0 - 0.5, v = dy / s + icon.h / 2.0 - 0.5;
            const int x0 = static_cast<int>(std::floor(u)), y0 = static_cast<int>(std::floor(v));
            const double fx = u - x0, fy = v - y0;
            double c[4] = {0, 0, 0, 0};
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i) {
                    const int sx = std::clamp(x0 + i, 0, icon.w - 1), sy = std::clamp(y0 + j, 0, icon.h - 1);
                    const double wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                    const uchar* p = icon.at(sx, sy);
                    for (int k = 0; k < 4; ++k) c[k] += wgt * p[k];
                }
            const double a = c[3] / 255.0 * cover;
            float* o = &ov.px[(static_cast<size_t>(y) * kOverlaySize + x) * 4];
            o[0] = static_cast<float>(c[0] * a), o[1] = static_cast<float>(c[1] * a), o[2] = static_cast<float>(c[2] * a), o[3] = static_cast<float>(a * 255.0);
        }
    return ov;
}
Overlay Halve(const Overlay& in) {
    Overlay out;
    out.w = std::max(1, in.w / 2);
    out.h = std::max(1, in.h / 2);
    out.px.assign(static_cast<size_t>(out.w) * out.h * 4, 0.f);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x)
            for (int k = 0; k < 4; ++k) {
                float sum = 0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) sum += in.at(std::min(2 * x + i, in.w - 1), std::min(2 * y + j, in.h - 1))[k];
                out.px[(static_cast<size_t>(y) * out.w + x) * 4 + k] = sum / 4.f;
            }
    return out;
}

void PatchTexture(QByteArray& buf, const Tex& t, const Overlay& overlay0) {
    const int top = std::min(t.mips - 1, kMaxLevel);
    Overlay ov = overlay0;
    for (int l = 0; l <= top; ++l, ov = Halve(ov)) {
        const int w = std::max(1, t.w >> l), h = std::max(1, t.h >> l);
        const int wb = (w + 3) / 4, hb = (h + 3) / 4, pitch = (wb * 8 + 63) / 64, bl = BlockHeightLog2(t.blk_log2, hb);
        const qint64 start = t.mip_off.value(l);
        for (int by = 0; by < std::min(hb, (ov.h + 3) / 4); ++by)
            for (int bx = 0; bx < std::min(wb, (ov.w + 3) / 4); ++bx) {
                bool touched = false;
                for (int i = 0; i < 16 && !touched; ++i) {
                    const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                    if (x < ov.w && y < ov.h && ov.at(x, y)[3] > 0.5f) touched = true;
                }
                if (!touched) continue;
                const qint64 p = start + BlockPos(bx, by, 8, pitch, bl);
                if (p + 8 > buf.size()) continue;
                std::array<Rgb, 16> px;
                DecodeBc1(reinterpret_cast<const uchar*>(buf.constData() + p), px, nullptr, false);
                for (int i = 0; i < 16; ++i) {
                    const int x = std::min(bx * 4 + (i & 3), w - 1), y = std::min(by * 4 + (i >> 2), h - 1);
                    if (x < ov.w && y < ov.h) {
                        const float* o = ov.at(x, y); // premultiplied
                        const float keep = 1.f - o[3] / 255.f;
                        Rgb& d = px[static_cast<size_t>(i)];
                        d = {std::clamp(static_cast<int>(std::lround(o[0] + d.r * keep)), 0, 255),
                             std::clamp(static_cast<int>(std::lround(o[1] + d.g * keep)), 0, 255),
                             std::clamp(static_cast<int>(std::lround(o[2] + d.b * keep)), 0, 255)};
                    }
                }
                EncodeBc1(px, reinterpret_cast<uchar*>(buf.data() + p));
            }
    }
}

/// One signed BC4 block (8 bytes) as 16 values in -127..127.
void DecodeBc4Snorm(const uchar* b, std::array<int, 16>& v) {
    const int e0 = std::max(-127, int(static_cast<signed char>(b[0]))), e1 = std::max(-127, int(static_cast<signed char>(b[1])));
    std::array<int, 8> pal{e0, e1};
    if (e0 > e1) {
        for (int i = 1; i < 7; ++i) pal[static_cast<size_t>(i + 1)] = ((7 - i) * e0 + i * e1) / 7;
    } else {
        for (int i = 1; i < 5; ++i) pal[static_cast<size_t>(i + 1)] = ((5 - i) * e0 + i * e1) / 5;
        pal[6] = -127, pal[7] = 127;
    }
    quint64 bits = 0;
    for (int i = 0; i < 6; ++i) bits |= quint64(b[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i) v[static_cast<size_t>(i)] = pal[(bits >> (3 * i)) & 7];
}
/// 16 values in -127..127 as a signed BC4 block: the 8-value mode between their min and max.
void EncodeBc4Snorm(const std::array<int, 16>& v, uchar* out) {
    const int hi = *std::max_element(v.begin(), v.end()), lo = *std::min_element(v.begin(), v.end());
    std::array<int, 8> pal{hi, lo};
    for (int i = 1; i < 7; ++i) pal[static_cast<size_t>(i + 1)] = ((7 - i) * hi + i * lo) / 7;
    quint64 bits = 0;
    if (hi != lo)
        for (int i = 0; i < 16; ++i) {
            int best = 0;
            for (int k = 1; k < 8; ++k)
                if (std::abs(pal[static_cast<size_t>(k)] - v[static_cast<size_t>(i)]) < std::abs(pal[static_cast<size_t>(best)] - v[static_cast<size_t>(i)])) best = k;
            bits |= quint64(best) << (3 * i);
        }
    out[0] = static_cast<uchar>(static_cast<signed char>(hi));
    out[1] = static_cast<uchar>(static_cast<signed char>(lo));
    for (int i = 0; i < 6; ++i) out[2 + i] = static_cast<uchar>(bits >> (8 * i));
}

/// Radius (trophy texels) up to which the trophy's normals are replaced: the emblem's ring (lettering) ends at ~126, the trophy's
/// own rim bevel starts at ~131 (measured on DL_C1_1_Metal_Nrm and the coin icons' normal maps).
constexpr double kReliefR = 128.0;

/// The new relief for the trophy's normal map, premultiplied: x, y (-127..127) times cover, 0, cover x 255. From the cup's coin
/// normal-map icon (ym_CupIcon*_Nml^l: the same ring + emblem template as the trophy, scaled like the colour emblem), or flat
/// where there is none.
Overlay ReliefOverlay(const Image& nml) {
    Overlay ov;
    ov.w = ov.h = kOverlaySize;
    ov.px.assign(static_cast<size_t>(kOverlaySize) * kOverlaySize * 4, 0.f);
    const double s = nml.isNull() ? 1.0 : kEmblemR / (kIconR * nml.w / kIconSize);
    for (int y = 0; y < kOverlaySize; ++y)
        for (int x = 0; x < kOverlaySize; ++x) {
            const double dx = x + 0.5 - kEmblemCx, dy = y + 0.5 - kEmblemCy;
            const double cover = std::clamp(kReliefR - std::hypot(dx, dy) + 0.5, 0.0, 1.0);
            if (cover <= 0) continue;
            double n[2] = {0, 0};
            if (!nml.isNull()) {
                const double u = dx / s + nml.w / 2.0 - 0.5, v = dy / s + nml.h / 2.0 - 0.5;
                const int x0 = static_cast<int>(std::floor(u)), y0 = static_cast<int>(std::floor(v));
                const double fx = u - x0, fy = v - y0;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const uchar* p = nml.at(std::clamp(x0 + i, 0, nml.w - 1), std::clamp(y0 + j, 0, nml.h - 1));
                        const double wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                        for (int k = 0; k < 2; ++k) n[k] += wgt * (p[k] - 127.5) / 127.5 * 127.0;
                    }
            }
            float* o = &ov.px[(static_cast<size_t>(y) * kOverlaySize + x) * 4];
            o[0] = static_cast<float>(n[0] * cover), o[1] = static_cast<float>(n[1] * cover), o[3] = static_cast<float>(cover * 255.0);
        }
    return ov;
}

/// The DLC's emblem (Golden Dash Cup's crowned mushroom) is carved into the metal's normal map (BC5, signed) too: replace it there
/// with the new emblem's relief, or the old one shows through the new emblem as bumps.
void PatchNormals(QByteArray& buf, const Tex& t, const Overlay& overlay0) {
    const int top = std::min(t.mips - 1, kMaxLevel);
    Overlay ov = overlay0;
    for (int l = 0; l <= top; ++l, ov = Halve(ov)) {
        const int w = std::max(1, t.w >> l), h = std::max(1, t.h >> l);
        const int wb = (w + 3) / 4, hb = (h + 3) / 4, pitch = (wb * 16 + 63) / 64, bl = BlockHeightLog2(t.blk_log2, hb);
        const qint64 start = t.mip_off.value(l);
        for (int by = 0; by < std::min(hb, (ov.h + 3) / 4); ++by)
            for (int bx = 0; bx < std::min(wb, (ov.w + 3) / 4); ++bx) {
                bool touched = false;
                for (int i = 0; i < 16 && !touched; ++i) {
                    const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                    touched = x < ov.w && y < ov.h && ov.at(x, y)[3] > 0.5f;
                }
                if (!touched) continue;
                const qint64 p = start + BlockPos(bx, by, 16, pitch, bl);
                if (p + 16 > buf.size()) continue;
                for (int c = 0; c < 2; ++c) {
                    uchar* b = reinterpret_cast<uchar*>(buf.data() + p + 8 * c);
                    std::array<int, 16> v;
                    DecodeBc4Snorm(b, v);
                    for (int i = 0; i < 16; ++i) {
                        const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                        if (x >= ov.w || y >= ov.h) continue;
                        const float* o = ov.at(x, y);
                        v[static_cast<size_t>(i)] = std::clamp(static_cast<int>(std::lround(o[c] + v[static_cast<size_t>(i)] * (1.f - o[3] / 255.f))), -127, 127);
                    }
                    EncodeBc4Snorm(v, b);
                }
            }
    }
}

QString ReadFile(const QString& path, QByteArray* out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QStringLiteral("cannot read %1").arg(path);
    *out = f.readAll();
    return {};
}
bool WriteFile(const QString& path, const QByteArray& data, QString* error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        if (error) *error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------- tables
struct CupInfo {
    QString icon;
    QString first_folder; ///< folder of the first course ("CT_0C")
};
/// The CTGP cups (the ones whose first course is CTGP's) of ctgp_tables.txt.
QList<CupInfo> ReadCups(const QString& mod_dir) {
    QFile f(QDir(mod_dir).filePath(QStringLiteral("ctgp_tables.txt")));
    QList<CupInfo> out;
    if (!f.open(QIODevice::ReadOnly)) return out;
    QHash<int, QString> folders;
    QList<QPair<QString, int>> cups;
    for (const QByteArray& raw : f.readAll().split('\n')) {
        const QStringList tok = QString::fromUtf8(raw).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (tok.size() >= 3 && tok[0] == QLatin1String("course")) folders.insert(tok[1].toInt(), tok[2]);
        else if (tok.size() >= 2 && tok[0] == QLatin1String("cup")) {
            QString icon;
            int first = -1;
            for (const QString& t : tok) {
                if (t.startsWith(QLatin1String("icon="))) icon = t.mid(5);
                else if (t.startsWith(QLatin1String("courses="))) first = t.mid(8).split(QLatin1Char(','))[0].toInt();
            }
            if (!icon.isEmpty() && first >= kFirstCtgpCourse) cups << qMakePair(icon, first);
        }
    }
    for (const auto& c : cups)
        if (folders.contains(c.second)) out << CupInfo{c.first, folders.value(c.second)};
    return out;
}

QString TrophyPath(const QString& mod_dir, const QString& icon) { return QDir(mod_dir).filePath(QStringLiteral("romfs/Trophy/CTGP/%1.szs").arg(icon)); }
QString BgPath(const QString& mod_dir, const QString& folder) {
    return QDir(mod_dir).filePath(QStringLiteral("romfs/UI/cmn/ending/ym_AwardBG_%1_00^o.bntx").arg(folder));
}
QString PicturePath(const QString& mod_dir, const QString& folder) {
    return QDir(mod_dir).filePath(QStringLiteral("romfs/UI/cmn/menu/ym_CoursePict_%1_00^u.bntx").arg(folder));
}
/// The cup icon: the pack's own copy (made by the import) or the game's.
QString IconPath(const QString& mod_dir, const QString& vanilla_dir, const QString& icon) {
    const QString rel = QStringLiteral("UI/cmn/race/ym_CupIcon%1_130x130^h.bntx").arg(icon);
    const QString mod = QDir(mod_dir).filePath(QStringLiteral("romfs/") + rel);
    if (QFileInfo::exists(mod)) return mod;
    const QString vanilla = QDir(vanilla_dir).filePath(rel);
    return QFileInfo::exists(vanilla) ? vanilla : QString();
}
QString VanillaTrophy(const QString& vanilla_dir) { return QDir(vanilla_dir).filePath(QStringLiteral("Trophy/C1_1/C1_1.szs")); }

} // namespace

// ---------------------------------------------------------------------------------------------------------------------- Yaz0
QByteArray Yaz0Decode(const QByteArray& d) {
    if (d.size() < 16 || d.left(4) != "Yaz0") return {};
    const qint64 size = (static_cast<quint32>(static_cast<uchar>(d[4])) << 24) | (static_cast<uchar>(d[5]) << 16) | (static_cast<uchar>(d[6]) << 8) |
                        static_cast<uchar>(d[7]);
    QByteArray out;
    out.resize(size);
    uchar* o = reinterpret_cast<uchar*>(out.data());
    const uchar* s = reinterpret_cast<const uchar*>(d.constData());
    qint64 ip = 16, op = 0;
    const qint64 in_size = d.size();
    while (op < size) {
        if (ip >= in_size) return {};
        const int head = s[ip++];
        for (int b = 0; b < 8 && op < size; ++b) {
            if (head & (0x80 >> b)) {
                if (ip >= in_size) return {};
                o[op++] = s[ip++];
            } else {
                if (ip + 2 > in_size) return {};
                const int b1 = s[ip], b2 = s[ip + 1];
                ip += 2;
                const qint64 dist = (((b1 & 15) << 8) | b2) + 1;
                qint64 len = b1 >> 4;
                if (len == 0) {
                    if (ip >= in_size) return {};
                    len = s[ip++] + 18;
                } else len += 2;
                if (dist > op) return {};
                for (qint64 i = 0; i < len && op < size; ++i, ++op) o[op] = o[op - dist];
            }
        }
    }
    return out;
}

QByteArray Yaz0Encode(const QByteArray& in, const QByteArray& tail) {
    const qint64 n = in.size();
    const uchar* s = reinterpret_cast<const uchar*>(in.constData());
    QByteArray out;
    out.reserve(static_cast<int>(n / 2 + 1024));
    out.append("Yaz0", 4);
    for (int i = 3; i >= 0; --i) out.append(static_cast<char>((n >> (8 * i)) & 0xFF));
    out.append(tail.leftJustified(8, '\0', true));
    std::vector<qint32> head(1 << 16, -1), prev(static_cast<size_t>(std::max<qint64>(n, 1)), -1);
    const auto hash = [&](qint64 i) { return static_cast<size_t>((((s[i] << 16) | (s[i + 1] << 8) | s[i + 2]) * 2654435761u) >> 16); };
    const auto insert = [&](qint64 i) {
        if (i + 3 > n) return;
        const size_t h = hash(i);
        prev[static_cast<size_t>(i)] = head[h];
        head[h] = static_cast<qint32>(i);
    };
    qint64 i = 0;
    while (i < n) {
        const qint64 group_at = out.size();
        out.append('\0');
        int bits = 0;
        for (int k = 0; k < 8 && i < n; ++k) {
            int best_len = 0;
            qint64 best_dist = 0;
            if (i + 3 <= n) {
                const qint64 max_len = std::min<qint64>(273, n - i);
                int tries = 16;
                for (qint32 c = head[hash(i)]; c >= 0 && i - c <= 4096 && tries-- > 0; c = prev[static_cast<size_t>(c)]) {
                    qint64 l = 0;
                    while (l < max_len && s[c + l] == s[i + l]) ++l;
                    if (l > best_len) {
                        best_len = static_cast<int>(l);
                        best_dist = i - c;
                        if (l == max_len) break;
                    }
                }
            }
            if (best_len >= 3) {
                const qint64 d = best_dist - 1;
                if (best_len < 18) {
                    out.append(static_cast<char>(((best_len - 2) << 4) | (d >> 8)));
                    out.append(static_cast<char>(d & 0xFF));
                } else {
                    out.append(static_cast<char>(d >> 8));
                    out.append(static_cast<char>(d & 0xFF));
                    out.append(static_cast<char>(best_len - 18));
                }
                for (int j = 0; j < best_len; ++j) insert(i + j);
                i += best_len;
            } else {
                bits |= 0x80 >> k;
                out.append(static_cast<char>(s[i]));
                insert(i);
                ++i;
            }
        }
        out[group_at] = static_cast<char>(bits);
    }
    return out;
}


/// A BC3 alpha / BC4 block from 16 values: the 8-value mode between the block's min and max.
void EncodeBc3Alpha(const std::array<int, 16>& a, uchar* out) {
    int lo = 255, hi = 0;
    for (int v : a) lo = std::min(lo, v), hi = std::max(hi, v);
    out[0] = static_cast<uchar>(hi), out[1] = static_cast<uchar>(lo);
    quint64 bits = 0;
    if (hi != lo) {
        std::array<int, 8> pal{hi, lo, 0, 0, 0, 0, 0, 0};
        for (int i = 1; i <= 6; ++i) pal[static_cast<size_t>(i + 1)] = ((7 - i) * hi + i * lo) / 7;
        for (int i = 0; i < 16; ++i) {
            int best = 0, best_d = 1 << 30;
            for (int k = 0; k < 8; ++k) {
                const int d = std::abs(a[static_cast<size_t>(i)] - pal[static_cast<size_t>(k)]);
                if (d < best_d) best_d = d, best = k;
            }
            bits |= static_cast<quint64>(best) << (3 * i);
        }
    }
    for (int i = 0; i < 6; ++i) out[2 + i] = static_cast<uchar>((bits >> (8 * i)) & 255);
}


Rgba DecodeTexture(const QByteArray& bntx, QString* error, const QString& texture) {
    const QList<Tex> tex = ParseBntx(bntx, 0);
    if (tex.isEmpty()) {
        if (error) *error = QStringLiteral("not a texture file");
        return {};
    }
    const Tex* pick = &tex.first();
    for (const Tex& c : tex)
        if (!texture.isEmpty() && c.name == texture) pick = &c;
    if (!texture.isEmpty() && pick->name != texture) {
        if (error) *error = QStringLiteral("texture %1 not found").arg(texture);
        return {};
    }
    const Image img = DecodeLevel(bntx, *pick, 0, error);
    if (img.isNull()) return {};
    return {img.w, img.h, QByteArray(reinterpret_cast<const char*>(img.px.data()), static_cast<qsizetype>(img.px.size()))};
}

bool EncodeTexture(QByteArray& bntx, const Rgba& img, QString* error, const QString& texture) {
    const QList<Tex> tex = ParseBntx(bntx, 0);
    if (tex.isEmpty()) {
        if (error) *error = QStringLiteral("not a texture file");
        return false;
    }
    const Tex* pick = &tex.first();
    for (const Tex& c : tex)
        if (!texture.isEmpty() && c.name == texture) pick = &c;
    if (!texture.isEmpty() && pick->name != texture) {
        if (error) *error = QStringLiteral("texture %1 not found").arg(texture);
        return false;
    }
    const Tex& t = *pick;
    if (img.w != t.w || img.h != t.h || img.px.size() < qsizetype(t.w) * t.h * 4) {
        if (error) *error = QStringLiteral("picture size %1x%2, texture %3x%4").arg(img.w).arg(img.h).arg(t.w).arg(t.h);
        return false;
    }
    const int family = static_cast<int>(t.fmt >> 8), w = t.w, h = t.h;
    const qint64 start = t.mip_off.value(0, -1);
    const auto px = [&](int x, int y) { return reinterpret_cast<const uchar*>(img.px.constData()) + (static_cast<qsizetype>(std::min(y, h - 1)) * w + std::min(x, w - 1)) * 4; };
    if (family == 0x0b) {
        const int pitch = (w * 4 + 63) / 64, bl = BlockHeightLog2(t.blk_log2, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const qint64 p = start + BlockPos(x, y, 4, pitch, bl);
                if (p + 4 > bntx.size()) return false;
                std::memcpy(bntx.data() + p, px(x, y), 4);
            }
    } else if (family == 0x1c || family == 0x1d) {
        const int bpb = family == 0x1d ? 8 : 16;
        const int wb = (w + 3) / 4, hb = (h + 3) / 4, pitch = (wb * bpb + 63) / 64, bl = BlockHeightLog2(t.blk_log2, hb);
        for (int by = 0; by < hb; ++by)
            for (int bx = 0; bx < wb; ++bx) {
                const qint64 p = start + BlockPos(bx, by, bpb, pitch, bl);
                if (p + bpb > bntx.size()) return false;
                std::array<Rgb, 16> c;
                std::array<int, 16> a;
                for (int i = 0; i < 16; ++i) {
                    const uchar* q = px(bx * 4 + (i & 3), by * 4 + (i >> 2));
                    c[static_cast<size_t>(i)] = {q[0], q[1], q[2]};
                    a[static_cast<size_t>(i)] = family == 0x1d ? q[0] : q[3];
                }
                uchar* o = reinterpret_cast<uchar*>(bntx.data() + p);
                EncodeBc3Alpha(a, o);
                if (family == 0x1c) EncodeBc1(c, o + 8);
            }
    } else {
        if (error) *error = QStringLiteral("texture format 0x%1 cannot be written").arg(t.fmt, 0, 16);
        return false;
    }
    if (t.mips > 1 && error) *error = QStringLiteral("only the first level was written");
    return true;
}


QByteArray DecodeFirstTexture(const QByteArray& bntx, int* width, int* height, QString* error) {
    const QList<Tex> tex = ParseBntx(bntx, 0);
    if (tex.isEmpty()) {
        if (error) *error = QStringLiteral("not a texture file");
        return {};
    }
    const Image img = DecodeLevel(bntx, tex.first(), 0, error);
    if (img.isNull()) return {};
    if (width) *width = img.w;
    if (height) *height = img.h;
    return QByteArray(reinterpret_cast<const char*>(img.px.data()), static_cast<qsizetype>(img.px.size()));
}

QByteArray MakeTrophy(const QByteArray& trophy_szs, const QByteArray& icon_bntx, QString* error, const QByteArray& normal_bntx) {
    QByteArray fres = Yaz0Decode(trophy_szs);
    if (fres.isEmpty()) {
        if (error) *error = QStringLiteral("the trophy file is not a Yaz0 archive");
        return {};
    }
    const qint64 base = fres.indexOf("BNTX");
    const QList<Tex> tex = ParseBntx(fres, base);
    // the emblem is in the colour (Alb) and the specular (Spm) textures of each metal (.1 gold, .2 silver, .3 bronze): the game draws both
    static const QRegularExpression metal(QStringLiteral("^DL_C1_1_Metal_(Alb|Spm)\\.[0-9]$"));
    int patched = 0;
    QString decode_error;
    const QList<Tex> icon_tex = ParseBntx(icon_bntx, 0);
    const Image icon = icon_tex.isEmpty() ? Image() : DecodeLevel(icon_bntx, icon_tex.first(), 0, &decode_error);
    if (icon.isNull()) {
        if (error) *error = QStringLiteral("cup icon: %1").arg(decode_error);
        return {};
    }
    const Overlay overlay = EmblemOverlay(icon);
    // the coin's normal-map icon (RGBA8) gives the emblem's relief; without one the disc is flat
    Image nml;
    if (const QList<Tex> nt = ParseBntx(normal_bntx, 0); !nt.isEmpty() && (nt.first().fmt >> 8) == 0x0b) nml = DecodeLevel(normal_bntx, nt.first(), 0, nullptr);
    for (const Tex& t : tex) {
        if (t.name == QLatin1String("DL_C1_1_Metal_Nrm") && t.w == 1024 && t.h == 1024 && t.fmt == 0x1e02) PatchNormals(fres, t, ReliefOverlay(nml));
        if (!metal.match(t.name).hasMatch() || t.w != 1024 || t.h != 1024) continue;
        if ((t.fmt >> 8) != 0x1a) {
            qWarning() << "trophy texture" << t.name << "has format" << Qt::hex << t.fmt << "(not patched)";
            continue;
        }
        PatchTexture(fres, t, overlay);
        ++patched;
    }
    if (patched == 0) {
        if (error) *error = QStringLiteral("the trophy has no emblem textures (a different game version?)");
        return {};
    }
    return Yaz0Encode(fres, trophy_szs.mid(8, 8));
}

QByteArray MakeAwardBg(const QByteArray& pict, QString* error) {
    const QList<Tex> tex = ParseBntx(pict, 0);
    // The pack's picture: 304x256 BC7 with the 16:9 picture at x 7..296, y 28..191. Whole 4x4 blocks of it (x 8..295) are kept.
    if (tex.size() != 1 || tex[0].w != 304 || tex[0].h != 256 || (tex[0].fmt >> 8) != 0x20 || tex[0].mips != 1) {
        if (error) *error = QStringLiteral("unexpected course picture");
        return {};
    }
    const Tex& t = tex[0];
    constexpr int kX0 = 2, kY0 = 7, kWb = 72, kHb = 41; // in blocks
    const int old_wb = 76, old_hb = 64;
    const int old_pitch = (old_wb * 16 + 63) / 64, old_bl = BlockHeightLog2(t.blk_log2, old_hb);
    const int new_bl = BlockHeightLog2(t.blk_log2, kHb), new_pitch = (kWb * 16 + 63) / 64;
    const qint64 old_size = static_cast<qint64>(old_pitch) * (((old_hb + 7) / 8 + (1 << old_bl) - 1) / (1 << old_bl) * (1 << old_bl)) * 512;
    const qint64 new_size = static_cast<qint64>(new_pitch) * (((kHb + 7) / 8 + (1 << new_bl) - 1) / (1 << new_bl) * (1 << new_bl)) * 512;
    const qint64 start = t.mip_off[0];
    if (new_size > old_size || start + old_size > pict.size()) {
        if (error) *error = QStringLiteral("unexpected course picture layout");
        return {};
    }
    QByteArray out = pict;
    std::fill(out.begin() + start, out.begin() + start + old_size, '\0');
    for (int by = 0; by < kHb; ++by)
        for (int bx = 0; bx < kWb; ++bx) {
            const qint64 from = start + BlockPos(bx + kX0, by + kY0, 16, old_pitch, old_bl);
            const qint64 to = start + BlockPos(bx, by, 16, new_pitch, new_bl);
            std::copy(pict.constData() + from, pict.constData() + from + 16, out.data() + to);
        }
    W32(out, t.brti + 0x24, kWb * 4);
    W32(out, t.brti + 0x28, kHb * 4);
    W32(out, t.brti + 0x34, static_cast<quint32>(new_bl));
    W32(out, t.brti + 0x50, static_cast<quint32>(new_size));
    return out;
}

bool HasVanillaInputs(const QString& vanilla_dir) { return QFileInfo::exists(VanillaTrophy(vanilla_dir)); }

void RemoveFromCtgpMod(const QString& ctgp_mod_dir) {
    QDir(QDir(ctgp_mod_dir).filePath(QStringLiteral("romfs/Trophy/CTGP"))).removeRecursively();
    QDir(QDir(ctgp_mod_dir).filePath(QStringLiteral("romfs/Trophy"))).rmdir(QStringLiteral("."));
    const QDir ending(QDir(ctgp_mod_dir).filePath(QStringLiteral("romfs/UI/cmn/ending")));
    for (const QString& f : ending.entryList({QStringLiteral("ym_AwardBG_*_00^o.bntx")}, QDir::Files)) QFile::remove(ending.filePath(f));
    ending.rmdir(QStringLiteral("."));
}

bool Build(const QString& ctgp_mod_dir, const QString& out_dir, const QString& vanilla_dir, const QList<ExtraCup>& extra, QString* error,
           const Progress& progress) {
    struct Job {
        QString icon, icon_bntx, first_folder;
    };
    QList<Job> jobs;
    for (const CupInfo& c : ReadCups(ctgp_mod_dir)) jobs << Job{c.icon, IconPath(ctgp_mod_dir, vanilla_dir, c.icon), c.first_folder};
    for (const ExtraCup& c : extra) jobs << Job{c.icon, c.icon_bntx, c.first_folder};
    QByteArray trophy;
    const bool have_trophy = HasVanillaInputs(vanilla_dir) && ReadFile(VanillaTrophy(vanilla_dir), &trophy).isEmpty();
    // Trophies made by an older launcher are made again (3: the normal map gets the new emblem's relief).
    const QDir trophies(QFileInfo(TrophyPath(out_dir, QStringLiteral("x"))).absolutePath());
    const QByteArray kTrophyVersion = "3\n";
    QByteArray version;
    if (have_trophy && (!ReadFile(trophies.filePath(QStringLiteral(".version")), &version).isEmpty() || version != kTrophyVersion)) {
        for (const QString& f : trophies.entryList({QStringLiteral("*.szs")}, QDir::Files)) QFile::remove(trophies.filePath(f));
        QString ignored;
        WriteFile(trophies.filePath(QStringLiteral(".version")), kTrophyVersion, &ignored);
    }
    int done = 0;
    for (const Job& c : jobs) {
        if (progress && !progress(done++, static_cast<int>(jobs.size()), QStringLiteral("ceremony of %1").arg(c.icon))) {
            if (error) *error = QStringLiteral("Cancelled");
            return false;
        }
        QString why;
        // Background: the picture of the first track (only CTGP's tracks lack one; the game has its own for its courses).
        const QString bg = BgPath(out_dir, c.first_folder);
        QByteArray pict;
        if (!QFileInfo::exists(bg) && ReadFile(PicturePath(ctgp_mod_dir, c.first_folder), &pict).isEmpty()) {
            const QByteArray made = MakeAwardBg(pict, &why);
            if (!made.isEmpty()) WriteFile(bg, made, &why); // a cup whose background cannot be made keeps the game's default sky
        }
        // Trophy: the DLC's with the cup's emblem.
        const QString out = TrophyPath(out_dir, c.icon);
        if (have_trophy && !QFileInfo::exists(out)) {
            QByteArray icon;
            if (c.icon_bntx.isEmpty() || !ReadFile(c.icon_bntx, &icon).isEmpty()) continue; // no emblem to paint: the cup shows the game's trophy
            // the coin's normal-map icon sits next to the colour icon (CTGP's own and the custom GPs' alike)
            QByteArray normal;
            QString normal_path = c.icon_bntx;
            normal_path.replace(QStringLiteral("_130x130^h.bntx"), QStringLiteral("_Nml^l.bntx"));
            if (normal_path != c.icon_bntx) ReadFile(normal_path, &normal);
            const QByteArray made = MakeTrophy(trophy, icon, &why, normal);
            if (!made.isEmpty()) WriteFile(out, made, &why); // a cup whose trophy cannot be made keeps the game's own
        }
    }
    return true;
}

} // namespace CtgpCeremony
