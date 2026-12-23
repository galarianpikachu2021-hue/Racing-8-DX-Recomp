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

#include "bfres_model.h"

namespace Mii {
namespace {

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
        Bfres::File f{Bfres::ReadSzs(dir + (g ? QStringLiteral("/Driver/MiiF.szs") : QStringLiteral("/Driver/MiiM.szs")))};
        if (!f.Valid()) return fail(QStringLiteral("no Mii suit model"));
        const qint64 mii = f.Model(QStringLiteral("Mii")), helmet = f.Model(QStringLiteral("Helmet")), face = f.Model(QStringLiteral("MiiFace"));
        Bfres::Shape body, hat, stand_in;
        if (mii < 0 || helmet < 0 || face < 0 || !Bfres::ReadShape(f, mii, 0, &body) || !Bfres::ReadShape(f, helmet, 0, &hat) || !Bfres::ReadShape(f, face, 0, &stand_in))
            return fail(QStringLiteral("the Mii suit model is not in the expected layout"));
        const std::vector<Bfres::Bone> bones = Bfres::Bones(f, mii);
        const std::vector<int> matrix_bone = Bfres::MatrixBones(f, mii);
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
        fig.helmet = Bfres::Transformed(hat.mesh, at_head);
        const Renderer::Mesh placed = Bfres::Transformed(stand_in.mesh, at_head);
        std::array<float, 6> box{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
        for (const auto& p : placed.pos)
            for (int k = 0; k < 3; ++k) {
                box[static_cast<size_t>(k)] = std::min(box[static_cast<size_t>(k)], p[static_cast<size_t>(k)]);
                box[static_cast<size_t>(k + 3)] = std::max(box[static_cast<size_t>(k + 3)], p[static_cast<size_t>(k)]);
            }
        fig.face_box = box;
    }
    for (int c = 0; c < 12; ++c) {
        const QByteArray tex = Bfres::ReadSzs(dir + QStringLiteral("/DriverTex/Mii_Tex%1.szs").arg(c, 2, 10, QLatin1Char('0')));
        body_tex[c] = Bfres::Texture(tex, QStringLiteral("Mii_Alb"));
        helmet_tex[c] = Bfres::Texture(tex, QStringLiteral("MiiHelmet_Alb"));
        if (body_tex[c].isNull() || helmet_tex[c].isNull()) return fail(QStringLiteral("no Mii suit colours"));
    }
    loaded = true;
    return true;
}

QImage Suit::BodyTexture(int colour) const { return body_tex[std::clamp(colour, 0, 11)]; }
QImage Suit::HelmetTexture(int colour) const { return helmet_tex[std::clamp(colour, 0, 11)]; }

} // namespace Mii
