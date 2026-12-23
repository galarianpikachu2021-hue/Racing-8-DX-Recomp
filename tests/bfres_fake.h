// SPDX-License-Identifier: GPL-3.0-or-later
// A tiny hand-made model file in the game's BFRES 0.5 layout (only what app/src/bfres_model.cpp reads) for the tests.
#pragma once
#include <QByteArray>
#include <QString>
#include <QtEndian>
#include <cstring>
#include <vector>

namespace FakeBfres {
struct Writer {
    QByteArray d;
    qint64 Alloc(qint64 n) { const qint64 at = (d.size() + 7) / 8 * 8; d.resize(at + n, '\0'); return at; }
    void U8(qint64 o, quint8 v) { d[o] = static_cast<char>(v); }
    void U16(qint64 o, quint16 v) { qToLittleEndian(v, d.data() + o); }
    void U32(qint64 o, quint32 v) { qToLittleEndian(v, d.data() + o); }
    void U64(qint64 o, quint64 v) { qToLittleEndian(v, d.data() + o); }
    void F(qint64 o, float v) { std::memcpy(d.data() + o, &v, 4); }
    qint64 Str(const QString& s) { const QByteArray b = s.toLatin1(); const qint64 at = Alloc(2 + b.size() + 1); U16(at, quint16(b.size())); std::memcpy(d.data() + at + 2, b.constData(), b.size()); return at; }
};

/// One model "Body" with one bone, one material "m_Body" (textures `textures`) and one shape: the triangles `pos` (xyz each, a
/// multiple of 3 vertices), normals +z, texture coordinates from x/y. Positions float32, normals 10_10_10_2, uv half floats.
inline QByteArray Make(const std::vector<float>& pos, const QStringList& textures = {"Body_Alb"}) {
    Writer w;
    w.d.resize(0xc0, '\0');
    std::memcpy(w.d.data(), "FRES    ", 8);
    const quint32 n = quint32(pos.size() / 3);
    const qint64 model = w.Alloc(0x78), skel = w.Alloc(0x40), bone = w.Alloc(0x50), shape = w.Alloc(0x70), vtx = w.Alloc(0x60),
                 attrs = w.Alloc(16 * 3), sizes = w.Alloc(16), strides = w.Alloc(16), mesh = w.Alloc(0x40), mat = w.Alloc(0xb8),
                 names = w.Alloc(8 * textures.size() + 8), base_ptr = w.Alloc(16), matrices = w.Alloc(8);
    std::memcpy(w.d.data() + model, "FMDL", 4);
    std::memcpy(w.d.data() + shape, "FSHP", 4);
    std::memcpy(w.d.data() + vtx, "FVTX", 4);
    std::memcpy(w.d.data() + mat, "FMAT", 4);
    w.U64(0x28, model), w.U16(0xbc, 1), w.U64(0x90, base_ptr);
    w.U64(model + 0x10, w.Str("Body")), w.U64(model + 0x20, skel), w.U64(model + 0x30, shape), w.U64(model + 0x40, mat);
    w.U16(model + 0x6a, 1), w.U16(model + 0x6c, 1);
    w.U64(skel + 0x18, bone), w.U64(skel + 0x20, matrices), w.U16(skel + 0x3c, 1), w.U16(skel + 0x3e, 1);
    w.U64(bone, w.Str("Jnt_Body")), w.U16(bone + 0x1a, 0xffff);
    for (int k = 0; k < 3; ++k) w.F(bone + 0x28 + 4 * k, 1.0f);
    w.U64(shape + 0x10, w.Str("Body__m_Body")), w.U64(shape + 0x18, vtx), w.U64(shape + 0x20, mesh);
    w.U64(mat + 0x10, w.Str("m_Body")), w.U64(mat + 0x38, names), w.U8(mat + 0xa9, quint8(textures.size()));
    for (int t = 0; t < textures.size(); ++t) w.U64(names + 8 * t, w.Str(textures[t]));
    const char* an[3] = {"_p0", "_n0", "_u0"};
    const quint16 fmt[3] = {0x1805, 0x0e02, 0x1205}, off[3] = {0, 12, 16};
    for (int a = 0; a < 3; ++a) w.U64(attrs + 16 * a, w.Str(an[a])), w.U16(attrs + 16 * a + 8, fmt[a]), w.U16(attrs + 16 * a + 0xc, off[a]);
    const quint32 stride = 20;
    w.U64(vtx + 0x10, attrs), w.U64(vtx + 0x38, sizes), w.U64(vtx + 0x40, strides);
    w.U8(vtx + 0x54, 3), w.U8(vtx + 0x55, 1), w.U32(vtx + 0x58, n);
    w.U32(sizes, stride * n), w.U32(strides, stride);
    // buffers: vertices then 16-bit indices, after a 0x100 aligned base
    const qint64 base = (w.d.size() + 0xff) / 0x100 * 0x100;
    w.d.resize(base + stride * n + 2 * n + 8, '\0');
    w.U64(base_ptr + 8, base);
    w.U32(vtx + 0x50, 0);
    for (quint32 i = 0; i < n; ++i) {
        const qint64 p = base + qint64(i) * stride;
        for (int k = 0; k < 3; ++k) w.F(p + 4 * k, pos[3 * i + k]);
        w.U32(p + 12, quint32(511) << 20); // normal (0, 0, 1)
        const qfloat16 u(pos[3 * i] * 0.5f + 0.5f), v(pos[3 * i + 1] * 0.5f + 0.5f);
        std::memcpy(w.d.data() + p + 16, &u, 2), std::memcpy(w.d.data() + p + 18, &v, 2);
    }
    const qint64 ib = base + stride * n;
    for (quint32 i = 0; i < n; ++i) w.U16(ib + 2 * i, quint16(i));
    w.U32(mesh + 0x20, quint32(ib - base)), w.U32(mesh + 0x24, 3), w.U32(mesh + 0x28, 1), w.U32(mesh + 0x2c, n), w.U32(mesh + 0x30, 0);
    return w.d;
}
} // namespace FakeBfres
