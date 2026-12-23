// SPDX-License-Identifier: GPL-3.0-or-later
#include "bfres_model.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QFile>
#include <QFloat16>
#include <QtEndian>
#include <QtMath>

#include "bntx_edit.h"
#include "ctgp_ceremony.h"

namespace Bfres {

quint16 File::U16(qint64 o) const { return o >= 0 && o + 2 <= d.size() ? qFromLittleEndian<quint16>(d.constData() + o) : 0; }
quint32 File::U32(qint64 o) const { return o >= 0 && o + 4 <= d.size() ? qFromLittleEndian<quint32>(d.constData() + o) : 0; }
quint64 File::U64(qint64 o) const { return o >= 0 && o + 8 <= d.size() ? qFromLittleEndian<quint64>(d.constData() + o) : 0; }
float File::F(qint64 o) const {
    const quint32 v = U32(o);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
QString File::Str(qint64 o) const {
    const int n = U16(o);
    return o >= 0 && o + 2 + n <= d.size() ? QString::fromLatin1(d.constData() + o + 2, n) : QString();
}
int File::Models() const { return U16(0xbc); }
qint64 File::ModelAt(int i) const {
    const qint64 m = Off(0x28) + qint64(i) * 0x78;
    if (i < 0 || i >= Models() || m < 0 || m + 0x78 > d.size() || std::memcmp(d.constData() + m, "FMDL", 4) != 0) return -1;
    return m;
}
qint64 File::Model(const QString& name) const {
    for (int i = 0; i < Models(); ++i)
        if (const qint64 m = ModelAt(i); m >= 0 && ModelName(m) == name) return m;
    return -1;
}

std::vector<Bone> Bones(const File& f, qint64 model) {
    std::vector<Bone> out;
    const qint64 skel = f.Off(model + 0x20);
    const qint64 array = f.Off(skel + 0x18);
    const int count = f.U16(skel + 0x3c);
    if (skel <= 0 || array <= 0 || array + qint64(count) * 0x50 > f.d.size()) return out;
    for (int i = 0; i < count; ++i) {
        const qint64 o = array + i * 0x50;
        Bone b;
        b.name = f.Str(f.Off(o));
        const int parent = f.U16(o + 0x1a);
        b.parent = parent == 0xffff || parent >= i ? -1 : parent;
        // scale, Euler XYZ rotation (radians, then an unused w), translation
        QMatrix4x4 local;
        local.translate(f.F(o + 0x44), f.F(o + 0x48), f.F(o + 0x4c));
        local.rotate(qRadiansToDegrees(f.F(o + 0x3c)), 0, 0, 1);
        local.rotate(qRadiansToDegrees(f.F(o + 0x38)), 0, 1, 0);
        local.rotate(qRadiansToDegrees(f.F(o + 0x34)), 1, 0, 0);
        local.scale(f.F(o + 0x28), f.F(o + 0x2c), f.F(o + 0x30));
        b.world = b.parent < 0 ? local : out[static_cast<size_t>(b.parent)].world * local;
        out.push_back(b);
    }
    return out;
}

std::vector<int> MatrixBones(const File& f, qint64 model) {
    const qint64 skel = f.Off(model + 0x20);
    const qint64 list = f.Off(skel + 0x20);
    std::vector<int> out;
    for (int i = 0; i < f.U16(skel + 0x3e); ++i) out.push_back(f.U16(list + 2 * i));
    return out;
}

int Shapes(const File& f, qint64 model) { return f.U16(model + 0x6a); }

namespace {
/// One vertex attribute value as up to four floats. False for a format this reader does not know.
bool Attribute(const File& f, qint64 p, quint16 fmt, std::array<float, 4>& v) {
    v = {0, 0, 0, 1};
    const int type = fmt >> 8, kind = fmt & 0xff; // kind: 1 unorm, 2 snorm, 3 uint, 4 sint, 5 float
    const auto u8 = [&](int k) { return static_cast<uchar>(f.d[p + k]); };
    const auto norm8 = [&](int k) {
        const int b = u8(k);
        if (kind == 1) return b / 255.0f;
        if (kind == 2) return std::max(-1.0f, static_cast<signed char>(b) / 127.0f);
        return static_cast<float>(kind == 4 ? static_cast<signed char>(b) : b);
    };
    const auto norm16 = [&](int k) {
        const quint16 b = f.U16(p + 2 * k);
        if (kind == 1) return b / 65535.0f;
        if (kind == 2) return std::max(-1.0f, static_cast<qint16>(b) / 32767.0f);
        if (kind == 5) {
            qfloat16 h;
            std::memcpy(&h, &b, 2);
            return static_cast<float>(h);
        }
        return static_cast<float>(kind == 4 ? static_cast<qint16>(b) : b);
    };
    int need = 0;
    switch (type) {
    case 0x02: need = 1; break; // 8
    case 0x09: need = 2; break; // 8_8
    case 0x0b: need = 4; break; // 8_8_8_8
    case 0x0e: need = 4; break; // 10_10_10_2
    case 0x12: need = 4; break; // 16_16
    case 0x15: need = 8; break; // 16_16_16_16
    case 0x17: need = 8; break; // 32_32
    case 0x18: need = 12; break; // 32_32_32
    case 0x19: need = 16; break; // 32_32_32_32
    default: return false;
    }
    if (p < 0 || p + need > f.d.size()) return false;
    switch (type) {
    case 0x02: v[0] = norm8(0); break;
    case 0x09: v[0] = norm8(0), v[1] = norm8(1); break;
    case 0x0b: for (int k = 0; k < 4; ++k) v[static_cast<size_t>(k)] = norm8(k); break;
    case 0x0e: {
        const quint32 w = f.U32(p);
        for (int k = 0; k < 3; ++k) {
            int c = static_cast<int>((w >> (10 * k)) & 0x3ff);
            if (kind == 2) {
                if (c >= 512) c -= 1024;
                v[static_cast<size_t>(k)] = std::max(-1.0f, static_cast<float>(c) / 511.0f);
            } else v[static_cast<size_t>(k)] = static_cast<float>(c) / 1023.0f;
        }
        v[3] = static_cast<float>(w >> 30) / 3.0f;
        break;
    }
    case 0x12: v[0] = norm16(0), v[1] = norm16(1); break;
    case 0x15: for (int k = 0; k < 4; ++k) v[static_cast<size_t>(k)] = norm16(k); break;
    default:
        if (kind != 5) return false;
        for (int k = 0; k < need / 4; ++k) v[static_cast<size_t>(k)] = f.F(p + 4 * k);
        break;
    }
    return true;
}
} // namespace

bool ReadShape(const File& f, qint64 model, int i, Shape* out) {
    if (i < 0 || i >= Shapes(f, model)) return false;
    const qint64 sh = f.Off(model + 0x30) + qint64(i) * 0x70;
    const qint64 vtx = f.Off(sh + 0x18);
    if (sh < 0 || vtx < 0 || sh + 0x70 > f.d.size() || vtx + 0x60 > f.d.size() || std::memcmp(f.d.constData() + sh, "FSHP", 4) != 0 ||
        std::memcmp(f.d.constData() + vtx, "FVTX", 4) != 0)
        return false;
    out->name = f.Str(f.Off(sh + 0x10));
    out->material = f.U16(sh + 0x5e);
    out->bone = f.U16(sh + 0x60);
    out->skin_count = static_cast<uchar>(f.d[sh + 0x66]);
    const int attrs = static_cast<uchar>(f.d[vtx + 0x54]), buffers = static_cast<uchar>(f.d[vtx + 0x55]);
    const quint32 count = f.U32(vtx + 0x58);
    std::vector<qint64> start(static_cast<size_t>(buffers)), stride(static_cast<size_t>(buffers));
    qint64 at = f.BufferBase() + f.U32(vtx + 0x50);
    for (int b = 0; b < buffers; ++b) {
        start[static_cast<size_t>(b)] = at;
        stride[static_cast<size_t>(b)] = f.U32(f.Off(vtx + 0x40) + 16 * b);
        at += (f.U32(f.Off(vtx + 0x38) + 16 * b) + 7) / 8 * 8;
    }
    const qint64 mesh = f.Off(sh + 0x20);
    const quint32 ifmt = f.U32(mesh + 0x28), icount = f.U32(mesh + 0x2c), first = f.U32(mesh + 0x30);
    const qint64 ib = f.BufferBase() + f.U32(mesh + 0x20);
    const int isize = ifmt == 0 ? 1 : ifmt == 1 ? 2 : 4;
    if (count == 0 || count > (1u << 22) || f.U32(mesh + 0x24) != 3 || ifmt > 2 || ib + qint64(icount) * isize > f.d.size() || at > f.d.size())
        return false;
    SoftRaster::Mesh& m = out->mesh;
    m = {};
    m.pos.assign(count, {0, 0, 0});
    m.normal.assign(count, {0, 0, 1});
    m.uv.assign(count, {0, 0});
    out->index.assign(count, {0, 0, 0, 0});
    out->weight.assign(count, {1, 0, 0, 0});
    for (int a = 0; a < attrs; ++a) {
        const qint64 r = f.Off(vtx + 0x10) + 16 * a;
        const QString name = f.Str(f.Off(r));
        const quint16 fmt = f.U16(r + 8), offset = f.U16(r + 0xc), buffer = f.U16(r + 0xe);
        if (buffer >= buffers) continue;
        const bool p0 = name == QLatin1String("_p0"), n0 = name == QLatin1String("_n0"), u0 = name == QLatin1String("_u0"),
                   u1 = name == QLatin1String("_u1"), u2 = name == QLatin1String("_u2"), t0 = name == QLatin1String("_t0"),
                   b0 = name == QLatin1String("_b0"), i0 = name == QLatin1String("_i0"), w0 = name == QLatin1String("_w0");
        if (!(p0 || n0 || u0 || u1 || u2 || t0 || b0 || i0 || w0)) continue;
        if (u1) m.uv1.assign(count, {0, 0});
        if (u2) m.uv2.assign(count, {0, 0});
        if (b0) m.bitangent.assign(count, {0, 1, 0});
        if (t0) m.tangent.assign(count, {1, 0, 0, 1});
        std::array<float, 4> v;
        for (quint32 k = 0; k < count; ++k) {
            const qint64 p = start[buffer] + qint64(k) * stride[buffer] + offset;
            if (!Attribute(f, p, fmt, v)) return false;
            if (p0) m.pos[k] = {v[0], v[1], v[2]};
            else if (n0) m.normal[k] = {v[0], v[1], v[2]};
            else if (u0) m.uv[k] = {v[0], v[1]};
            else if (u1) m.uv1[k] = {v[0], v[1]};
            else if (u2) m.uv2[k] = {v[0], v[1]};
            else if (b0) m.bitangent[k] = {v[0], v[1], v[2]};
            else if (t0) m.tangent[k] = {v[0], v[1], v[2], v[3]};
            else if (i0) out->index[k] = {int(v[0]), int(v[1]), int(v[2]), int(v[3])};
            else if (w0) out->weight[k] = v;
        }
    }
    m.index.resize(icount);
    for (quint32 k = 0; k < icount; ++k) {
        const quint32 v = (ifmt == 0 ? static_cast<uchar>(f.d[ib + k]) : ifmt == 1 ? f.U16(ib + 2 * k) : f.U32(ib + 4 * k)) + first;
        if (v >= count) return false;
        m.index[k] = v;
    }
    return true;
}

SoftRaster::Mesh Transformed(const SoftRaster::Mesh& in, const QMatrix4x4& m) {
    SoftRaster::Mesh out = in;
    const QMatrix3x3 nm = m.normalMatrix();
    const float* d = nm.constData();
    for (size_t i = 0; i < in.pos.size(); ++i) {
        const QVector3D p = m.map(QVector3D(in.pos[i][0], in.pos[i][1], in.pos[i][2]));
        out.pos[i] = {p.x(), p.y(), p.z()};
        if (i < in.normal.size()) {
            const auto& n = in.normal[i];
            out.normal[i] = {d[0] * n[0] + d[3] * n[1] + d[6] * n[2], d[1] * n[0] + d[4] * n[1] + d[7] * n[2], d[2] * n[0] + d[5] * n[1] + d[8] * n[2]};
        }
        if (i < in.tangent.size()) {
            const QVector3D t = m.mapVector(QVector3D(in.tangent[i][0], in.tangent[i][1], in.tangent[i][2]));
            out.tangent[i] = {t.x(), t.y(), t.z(), in.tangent[i][3]};
        }
        if (i < in.bitangent.size()) {
            const QVector3D b = m.mapVector(QVector3D(in.bitangent[i][0], in.bitangent[i][1], in.bitangent[i][2]));
            out.bitangent[i] = {b.x(), b.y(), b.z()};
        }
    }
    return out;
}

SoftRaster::Mesh InModelSpace(const Shape& s, const std::vector<Bone>& bones, const std::vector<int>& matrix_bones) {
    const auto world = [&](int bone) { return bone >= 0 && bone < static_cast<int>(bones.size()) ? bones[static_cast<size_t>(bone)].world : QMatrix4x4(); };
    if (s.skin_count == 0) return Transformed(s.mesh, world(s.bone));
    if (s.skin_count == 1) { // rigid: each vertex follows the bone its first index names
        SoftRaster::Mesh out = s.mesh;
        for (size_t i = 0; i < s.mesh.pos.size(); ++i) {
            const int j = s.index[i][0];
            const QMatrix4x4 m = world(j >= 0 && j < static_cast<int>(matrix_bones.size()) ? matrix_bones[static_cast<size_t>(j)] : -1);
            SoftRaster::Mesh one;
            one.pos = {s.mesh.pos[i]};
            one.normal = {s.mesh.normal[i]};
            if (i < s.mesh.tangent.size()) one.tangent = {s.mesh.tangent[i]};
            if (i < s.mesh.bitangent.size()) one.bitangent = {s.mesh.bitangent[i]};
            one = Transformed(one, m);
            out.pos[i] = one.pos[0], out.normal[i] = one.normal[0];
            if (!one.tangent.empty()) out.tangent[i] = one.tangent[0];
            if (!one.bitangent.empty()) out.bitangent[i] = one.bitangent[0];
        }
        return out;
    }
    return s.mesh; // smooth skin: stored in model space
}

std::vector<Material> Materials(const File& f, qint64 model) {
    std::vector<Material> out;
    const qint64 array = f.Off(model + 0x40);
    for (int i = 0; i < f.U16(model + 0x6c); ++i) {
        const qint64 m = array + qint64(i) * 0xb8;
        if (m < 0 || m + 0xb8 > f.d.size() || std::memcmp(f.d.constData() + m, "FMAT", 4) != 0) break;
        Material mat;
        mat.name = f.Str(f.Off(m + 0x10));
        const qint64 names = f.Off(m + 0x38);
        for (int t = 0; t < static_cast<uchar>(f.d[m + 0xa9]); ++t) mat.textures << f.Str(f.Off(names + 8 * t));
        out.push_back(mat);
    }
    return out;
}

QByteArray ReadSzs(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = file.readAll();
    return raw.startsWith("Yaz0") ? CtgpCeremony::Yaz0Decode(raw) : raw;
}

QImage Texture(const QByteArray& file, const QString& name) {
    const qint64 at = file.indexOf("BNTX");
    if (at < 0) return {};
    QString error;
    const CtgpCeremony::Rgba img = CtgpCeremony::DecodeTexture(file.mid(at), &error, name);
    if (img.isNull()) return {};
    return QImage(reinterpret_cast<const uchar*>(img.px.constData()), img.w, img.h, img.w * 4, QImage::Format_RGBA8888).copy();
}

QStringList TextureNames(const QByteArray& file) {
    const qint64 at = file.indexOf("BNTX");
    return at < 0 ? QStringList() : Bntx::Names(file.mid(at));
}

} // namespace Bfres
