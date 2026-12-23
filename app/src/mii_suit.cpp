// SPDX-License-Identifier: GPL-3.0-or-later
#include "mii_suit.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

#include <QFile>
#include <QFloat16>
#include <QtEndian>
#include <QtMath>

#include "ctgp_ceremony.h"

namespace Mii {
namespace {

// ---- a minimal reader for the game's model files (Switch BFRES 0.5, as in Mario Kart 8 Deluxe): just what the suit needs.
// Offsets found by reading MiiM.bfres against a full BFRES library's output (bone positions, skin indices, shape sizes).
struct Bfres {
    QByteArray d;
    quint16 U16(qint64 o) const { return o + 2 <= d.size() ? qFromLittleEndian<quint16>(d.constData() + o) : 0; }
    quint32 U32(qint64 o) const { return o + 4 <= d.size() ? qFromLittleEndian<quint32>(d.constData() + o) : 0; }
    quint64 U64(qint64 o) const { return o + 8 <= d.size() ? qFromLittleEndian<quint64>(d.constData() + o) : 0; }
    float F(qint64 o) const {
        const quint32 v = U32(o);
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    }
    QString Str(qint64 o) const {
        const int n = U16(o);
        return o + 2 + n <= d.size() ? QString::fromLatin1(d.constData() + o + 2, n) : QString();
    }
    bool Valid() const { return d.size() > 0xc0 && d.startsWith("FRES    "); }
    qint64 BufferBase() const { return static_cast<qint64>(U64(static_cast<qint64>(U64(0x90)) + 8)); }
    /// The model named `name` (FMDL record position), or -1.
    qint64 Model(const QString& name) const {
        const qint64 first = static_cast<qint64>(U64(0x28));
        for (int i = 0; i < U16(0xbc); ++i) {
            const qint64 m = first + i * 0x78;
            if (m + 0x78 > d.size() || std::memcmp(d.constData() + m, "FMDL", 4) != 0) break;
            if (Str(static_cast<qint64>(U64(m + 0x10))) == name) return m;
        }
        return -1;
    }
};

struct Bone {
    QString name;
    int parent = -1;
    QMatrix4x4 world; ///< bind pose, model space
};

std::vector<Bone> Bones(const Bfres& f, qint64 model) {
    std::vector<Bone> out;
    const qint64 skel = static_cast<qint64>(f.U64(model + 0x20));
    const qint64 array = static_cast<qint64>(f.U64(skel + 0x18));
    for (int i = 0; i < f.U16(skel + 0x3c); ++i) {
        const qint64 o = array + i * 0x50;
        Bone b;
        b.name = f.Str(static_cast<qint64>(f.U64(o)));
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

/// Smooth-skin matrix index -> bone.
std::vector<int> MatrixBones(const Bfres& f, qint64 model) {
    const qint64 skel = static_cast<qint64>(f.U64(model + 0x20));
    const qint64 list = static_cast<qint64>(f.U64(skel + 0x20));
    std::vector<int> out;
    for (int i = 0; i < f.U16(skel + 0x3e); ++i) out.push_back(f.U16(list + 2 * i));
    return out;
}

struct Shape {
    Renderer::Mesh mesh;
    std::vector<std::array<int, 4>> index; ///< skin: matrix indices
    std::vector<std::array<float, 4>> weight;
};

/// The model's first shape, level of detail 0: positions, normals, first texture coordinates, skin, triangles.
bool ReadShape(const Bfres& f, qint64 model, Shape* out) {
    if (f.U16(model + 0x6a) < 1) return false;
    const qint64 sh = static_cast<qint64>(f.U64(model + 0x30));
    const qint64 vtx = static_cast<qint64>(f.U64(sh + 0x18));
    if (sh + 0x70 > f.d.size() || std::memcmp(f.d.constData() + sh, "FSHP", 4) != 0 || std::memcmp(f.d.constData() + vtx, "FVTX", 4) != 0) return false;
    const int attrs = static_cast<uchar>(f.d[vtx + 0x54]), buffers = static_cast<uchar>(f.d[vtx + 0x55]);
    const quint32 count = f.U32(vtx + 0x58);
    std::vector<qint64> start(static_cast<size_t>(buffers)), stride(static_cast<size_t>(buffers));
    qint64 at = f.BufferBase() + f.U32(vtx + 0x50);
    for (int b = 0; b < buffers; ++b) {
        start[static_cast<size_t>(b)] = at;
        stride[static_cast<size_t>(b)] = f.U32(static_cast<qint64>(f.U64(vtx + 0x40)) + 16 * b);
        at += (f.U32(static_cast<qint64>(f.U64(vtx + 0x38)) + 16 * b) + 7) / 8 * 8;
    }
    const qint64 mesh = static_cast<qint64>(f.U64(sh + 0x20));
    const quint32 ifmt = f.U32(mesh + 0x28), icount = f.U32(mesh + 0x2c), first = f.U32(mesh + 0x30);
    const qint64 ib = f.BufferBase() + f.U32(mesh + 0x20);
    if (count == 0 || count > 65535 || f.U32(mesh + 0x24) != 3 || ifmt > 2 || ib + qint64(icount) * 4 > f.d.size() + 4 || at > f.d.size()) return false;
    out->mesh.pos.assign(count, {0, 0, 0});
    out->mesh.normal.assign(count, {0, 0, 1});
    out->mesh.uv.assign(count, {0, 0});
    out->index.assign(count, {0, 0, 0, 0});
    out->weight.assign(count, {1, 0, 0, 0});
    for (int a = 0; a < attrs; ++a) {
        const qint64 r = static_cast<qint64>(f.U64(vtx + 0x10)) + 16 * a;
        const QString name = f.Str(static_cast<qint64>(f.U64(r)));
        const quint16 fmt = f.U16(r + 8), offset = f.U16(r + 0xc), buffer = f.U16(r + 0xe);
        if (buffer >= buffers) continue;
        for (quint32 i = 0; i < count; ++i) {
            const qint64 p = start[buffer] + qint64(i) * stride[buffer] + offset;
            const uchar* b = reinterpret_cast<const uchar*>(f.d.constData() + p);
            if (p + 12 > f.d.size()) return false;
            if (name == QLatin1String("_p0") && fmt == 0x1805) out->mesh.pos[i] = {f.F(p), f.F(p + 4), f.F(p + 8)};
            else if (name == QLatin1String("_n0") && fmt == 0x0e02) {
                const quint32 v = f.U32(p);
                std::array<float, 3> n;
                for (int k = 0; k < 3; ++k) {
                    int c = static_cast<int>((v >> (10 * k)) & 0x3ff);
                    if (c >= 512) c -= 1024;
                    n[static_cast<size_t>(k)] = std::max(-1.0f, static_cast<float>(c) / 511.0f);
                }
                out->mesh.normal[i] = n;
            } else if (name == QLatin1String("_u0") && fmt == 0x1201) out->mesh.uv[i] = {f.U16(p) / 65535.0f, f.U16(p + 2) / 65535.0f};
            else if (name == QLatin1String("_u0") && fmt == 0x1205) {
                qfloat16 u, v;
                const quint16 hu = f.U16(p), hv = f.U16(p + 2);
                std::memcpy(&u, &hu, 2);
                std::memcpy(&v, &hv, 2);
                out->mesh.uv[i] = {static_cast<float>(u), static_cast<float>(v)};
            }
            else if (name == QLatin1String("_i0") && fmt == 0x0b03) out->index[i] = {b[0], b[1], b[2], b[3]};
            else if (name == QLatin1String("_w0") && fmt == 0x0b01) out->weight[i] = {b[0] / 255.0f, b[1] / 255.0f, b[2] / 255.0f, b[3] / 255.0f};
        }
    }
    out->mesh.index.resize(icount);
    for (quint32 i = 0; i < icount; ++i) {
        const quint32 v = (ifmt == 0 ? static_cast<uchar>(f.d[ib + i]) : ifmt == 1 ? f.U16(ib + 2 * i) : f.U32(ib + 4 * i)) + first;
        if (v >= count) return false;
        out->mesh.index[i] = static_cast<uint16_t>(v);
    }
    return true;
}

Renderer::Mesh Transformed(const Renderer::Mesh& in, const QMatrix4x4& m) {
    Renderer::Mesh out = in;
    const QMatrix3x3 nm = m.normalMatrix();
    for (size_t i = 0; i < in.pos.size(); ++i) {
        const QVector3D p = m.map(QVector3D(in.pos[i][0], in.pos[i][1], in.pos[i][2]));
        out.pos[i] = {p.x(), p.y(), p.z()};
        const float* d = nm.constData();
        const auto& n = in.normal[i];
        out.normal[i] = {d[0] * n[0] + d[3] * n[1] + d[6] * n[2], d[1] * n[0] + d[4] * n[1] + d[7] * n[2], d[2] * n[0] + d[5] * n[1] + d[8] * n[2]};
    }
    return out;
}

QByteArray ReadModel(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = file.readAll();
    return raw.startsWith("Yaz0") ? CtgpCeremony::Yaz0Decode(raw) : raw;
}

QImage Texture(const QByteArray& bfres, const QString& name) {
    const qint64 at = bfres.indexOf("BNTX");
    if (at < 0) return {};
    QString error;
    const CtgpCeremony::Rgba img = CtgpCeremony::DecodeTexture(bfres.mid(at), &error, name);
    if (img.isNull()) return {};
    return QImage(reinterpret_cast<const uchar*>(img.px.constData()), img.w, img.h, img.w * 4, QImage::Format_RGBA8888).copy();
}

/// How far the arms come down from the T-pose (degrees): hands beside the hips, as the character screen shows them.
constexpr float kArmDown = 72.0f;

} // namespace

bool Suit::Load(const QString& dir, QString* error) {
    loaded = false;
    const auto fail = [&](const QString& why) {
        if (error) *error = why;
        return false;
    };
    for (int g = 0; g < 2; ++g) {
        Bfres f{ReadModel(dir + (g ? QStringLiteral("/Driver/MiiF.szs") : QStringLiteral("/Driver/MiiM.szs")))};
        if (!f.Valid()) return fail(QStringLiteral("no Mii suit model"));
        const qint64 mii = f.Model(QStringLiteral("Mii")), helmet = f.Model(QStringLiteral("Helmet")), face = f.Model(QStringLiteral("MiiFace"));
        Shape body, hat, stand_in;
        if (mii < 0 || helmet < 0 || face < 0 || !ReadShape(f, mii, &body) || !ReadShape(f, helmet, &hat) || !ReadShape(f, face, &stand_in))
            return fail(QStringLiteral("the Mii suit model is not in the expected layout"));
        const std::vector<Bone> bones = Bones(f, mii);
        const std::vector<int> matrix_bone = MatrixBones(f, mii);
        const auto find = [&](const char* name) {
            for (size_t i = 0; i < bones.size(); ++i)
                if (bones[i].name == QLatin1String(name)) return static_cast<int>(i);
            return -1;
        };
        const int head = find("Head"), arm_l = find("ArmL"), arm_r = find("ArmR");
        if (head < 0 || arm_l < 0 || arm_r < 0) return fail(QStringLiteral("the Mii suit has no head or arm joints"));
        // Each arm (with everything under it) turns down about its shoulder joint; the skin weights blend it into the shoulder.
        const auto under = [&](int root) {
            std::set<int> s{root};
            for (size_t i = 0; i < bones.size(); ++i)
                for (int p = bones[i].parent; p >= 0; p = bones[static_cast<size_t>(p)].parent)
                    if (p == root) s.insert(static_cast<int>(i));
            return s;
        };
        const std::set<int> left = under(arm_l), right = under(arm_r);
        const auto turn = [&](int joint, float degrees) {
            const QVector3D pivot = bones[static_cast<size_t>(joint)].world.map(QVector3D());
            QMatrix4x4 m;
            m.translate(pivot);
            m.rotate(degrees, 0, 0, 1);
            m.translate(-pivot);
            return m;
        };
        const QMatrix4x4 turn_l = turn(arm_l, -kArmDown), turn_r = turn(arm_r, kArmDown), none;
        Figure& fig = figures[g];
        fig.body = body.mesh;
        for (size_t i = 0; i < body.mesh.pos.size(); ++i) {
            QVector3D p, n;
            float total = 0;
            const QVector3D p0(body.mesh.pos[i][0], body.mesh.pos[i][1], body.mesh.pos[i][2]);
            const QVector3D n0(body.mesh.normal[i][0], body.mesh.normal[i][1], body.mesh.normal[i][2]);
            for (int k = 0; k < 4; ++k) {
                const float w = body.weight[i][static_cast<size_t>(k)];
                const size_t j = static_cast<size_t>(body.index[i][static_cast<size_t>(k)]);
                if (w <= 0 || j >= matrix_bone.size()) continue;
                const int bone = matrix_bone[j];
                const QMatrix4x4& m = left.count(bone) ? turn_l : right.count(bone) ? turn_r : none;
                p += w * m.map(p0);
                n += w * m.mapVector(n0);
                total += w;
            }
            if (total <= 0) continue;
            p /= total;
            n.normalize();
            fig.body.pos[i] = {p.x(), p.y(), p.z()};
            fig.body.normal[i] = {n.x(), n.y(), n.z()};
        }
        // the helmet and the stand-in face hang on the head joint
        const QMatrix4x4& at_head = bones[static_cast<size_t>(head)].world;
        fig.helmet = Transformed(hat.mesh, at_head);
        const Renderer::Mesh placed = Transformed(stand_in.mesh, at_head);
        std::array<float, 6> box{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
        for (const auto& p : placed.pos)
            for (int k = 0; k < 3; ++k) {
                box[static_cast<size_t>(k)] = std::min(box[static_cast<size_t>(k)], p[static_cast<size_t>(k)]);
                box[static_cast<size_t>(k + 3)] = std::max(box[static_cast<size_t>(k + 3)], p[static_cast<size_t>(k)]);
            }
        fig.face_box = box;
    }
    for (int c = 0; c < 12; ++c) {
        const QByteArray tex = ReadModel(dir + QStringLiteral("/DriverTex/Mii_Tex%1.szs").arg(c, 2, 10, QLatin1Char('0')));
        body_tex[c] = Texture(tex, QStringLiteral("Mii_Alb"));
        helmet_tex[c] = Texture(tex, QStringLiteral("MiiHelmet_Alb"));
        if (body_tex[c].isNull() || helmet_tex[c].isNull()) return fail(QStringLiteral("no Mii suit colours"));
    }
    loaded = true;
    return true;
}

QImage Suit::BodyTexture(int colour) const { return body_tex[std::clamp(colour, 0, 11)]; }
QImage Suit::HelmetTexture(int colour) const { return helmet_tex[std::clamp(colour, 0, 11)]; }

} // namespace Mii
