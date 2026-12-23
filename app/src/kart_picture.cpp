// SPDX-License-Identifier: GPL-3.0-or-later
#include "kart_picture.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>

#include "bfres_model.h"
#include "ctgp_ceremony.h"
#include "ctgp_convert.h"
#include "soft_raster.h"

namespace KartPicture {

Pose IconPose(const QString& body) {
    // Measured with local/exp/imptool/kartpose.cpp: the outlines of the game's own vehicles of each kind against their icons, best
    // mean overlap (intersection over union) over yaw, pitch and field of view.
    Pose p;
    const QChar kind = body.size() > 4 ? body[4] : QLatin1Char('K');
    // Bikes 0.68 (6 bikes), ATVs 0.80 (4), karts 0.87 (7).
    if (kind == QLatin1Char('B')) p.yaw = -43.0f, p.pitch = 13.0f, p.fov = 35.0f;
    else if (kind == QLatin1Char('V')) p.yaw = -36.0f, p.pitch = 12.5f, p.fov = 20.0f;
    else p.yaw = -34.0f, p.pitch = 13.5f, p.fov = 60.0f;
    return p;
}

QRect AlphaBounds(const QImage& image, int threshold) {
    const QImage img = image.convertToFormat(QImage::Format_RGBA8888);
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < img.height(); ++y) {
        const uchar* s = img.constScanLine(y);
        for (int x = 0; x < img.width(); ++x)
            if (s[4 * x + 3] > threshold) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    }
    return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
}

QImage Fit(const QImage& kart, const QRect& box, const QSize& size) {
    QImage out(size, QImage::Format_RGBA8888_Premultiplied);
    out.fill(Qt::transparent);
    const QRect have = AlphaBounds(kart);
    if (have.isNull() || box.isEmpty()) return out.convertToFormat(QImage::Format_RGBA8888);
    const QImage crop = kart.copy(have).convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    const double scale = std::min({double(box.width()) / crop.width(), double(box.height()) / crop.height(), 2.0});
    const QSize to(std::max(1, int(std::lround(crop.width() * scale))), std::max(1, int(std::lround(crop.height() * scale))));
    // Several halving steps keep the small picture as smooth as the game's (one big smooth scale aliases thin parts).
    QImage scaled = crop;
    while (scaled.width() > to.width() * 2 && scaled.height() > to.height() * 2)
        scaled = scaled.scaled(scaled.width() / 2, scaled.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    scaled = scaled.scaled(to, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPainter p(&out);
    p.drawImage(QPoint(box.x() + (box.width() - to.width()) / 2, box.y() + box.height() - to.height()), scaled);
    p.end();
    return out.convertToFormat(QImage::Format_RGBA8888);
}

QImage Outline(const QImage& kart, float width) {
    // The game's icons (measured on tc_KP_K_Spo^l, K_Tnk^l): the kart's own edge pixel darkened to about 64 grey, then about two
    // pixels of mid grey (~125) fading out.
    const QImage src = kart.convertToFormat(QImage::Format_RGBA8888);
    const int w = src.width(), h = src.height();
    std::vector<float> a(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) a[static_cast<size_t>(y) * w + x] = src.constScanLine(y)[4 * x + 3] / 255.0f;
    const auto grow = [&](float radius) { // soft dilation: max of alpha * coverage of a disc of `radius`
        std::vector<float> out(a.size(), 0.0f);
        const int r = static_cast<int>(std::ceil(radius + 1));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                float best = 0;
                for (int dy = -r; dy <= r; ++dy)
                    for (int dx = -r; dx <= r; ++dx) {
                        const int sx = x + dx, sy = y + dy;
                        if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
                        const float cover = std::clamp(radius + 0.5f - std::sqrt(float(dx * dx + dy * dy)), 0.0f, 1.0f);
                        best = std::max(best, a[static_cast<size_t>(sy) * w + sx] * cover);
                    }
                out[static_cast<size_t>(y) * w + x] = best;
            }
        return out;
    };
    const std::vector<float> rim = grow(2.6f * width), inner = grow(0.9f * width);
    QImage out(w, h, QImage::Format_RGBA8888);
    for (int y = 0; y < h; ++y) {
        const uchar* s = src.constScanLine(y);
        uchar* d = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            const float ka = a[i];
            // dark line: inside the first ring around the kart and on the kart's own soft edge
            const float line = std::clamp(inner[i] - ka * 0.6f, 0.0f, 1.0f);
            float r = 125, g = 125, b = 125;
            float al = rim[i];
            r = r * (1 - line) + 64 * line, g = g * (1 - line) + 64 * line, b = b * (1 - line) + 64 * line;
            al = std::max(al, line);
            // kart over the rim
            const float kr = s[4 * x], kg = s[4 * x + 1], kb = s[4 * x + 2];
            const float oa = ka + al * (1 - ka);
            if (oa <= 0) {
                d[4 * x] = d[4 * x + 1] = d[4 * x + 2] = d[4 * x + 3] = 0;
                continue;
            }
            const auto mix = [&](float k, float o) { return (k * ka + o * al * (1 - ka)) / oa; };
            d[4 * x] = static_cast<uchar>(std::clamp(mix(kr, r), 0.0f, 255.0f));
            d[4 * x + 1] = static_cast<uchar>(std::clamp(mix(kg, g), 0.0f, 255.0f));
            d[4 * x + 2] = static_cast<uchar>(std::clamp(mix(kb, b), 0.0f, 255.0f));
            d[4 * x + 3] = static_cast<uchar>(std::clamp(oa * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }
    return out;
}

namespace {

float ToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float ToSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

/// The neutral emblem of the game's icons (a grey "8" on a light disc; not in the game files, so it is drawn).
QImage NeutralEmblem() {
    QImage img(256, 256, QImage::Format_RGBA8888_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(160, 160, 160), 6));
    p.setBrush(QColor(236, 236, 236));
    p.drawEllipse(QRectF(8, 8, 240, 240));
    p.translate(128, 128);
    p.rotate(-125); // the icons' emblem "8" lies almost on its side
    QPen pen(QColor(150, 150, 150), 18);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(-34, -78, 68, 74));
    p.drawEllipse(QRectF(-40, -2, 80, 80));
    p.end();
    return img.convertToFormat(QImage::Format_RGBA8888);
}

/// Where a kart's textures come from: the body file itself, the mod's BodyTex files, then the game's.
struct Textures {
    QString entry, game, body, variant;
    QByteArray body_file;
    std::map<QString, QImage> cache;

    QImage FromFile(const QString& path, const QString& name) const {
        if (!QFileInfo::exists(path)) return {};
        return Bfres::Texture(Bfres::ReadSzs(path), name);
    }
    QImage Find(const QString& want) {
        if (auto it = cache.find(want); it != cache.end()) return it->second;
        QString name = want;
        if (name == QLatin1String("Body_Dummy_Alb") || name == QLatin1String("Body_Dummy_Spm")) // the character's colour variant
            name = body + QLatin1Char('_') + variant + name.mid(10);
        QImage img = Bfres::Texture(body_file, name);
        for (const QString& root : {entry + QStringLiteral("/romfs/Kart/BodyTex/"), game + QStringLiteral("/Kart/BodyTex/")})
            if (img.isNull()) img = FromFile(root + name + QStringLiteral(".szs"), name);
        if (img.isNull() && name != want) img = Bfres::Texture(body_file, want);
        cache[want] = img;
        return img;
    }
};

/// Which colour variant a Body_Dummy kart is shown in: Mario's when there is one, else variant "A", "00", else the first.
QString PickVariant(const QString& entry, const QString& game, const QString& body) {
    for (const QString& dir : {entry + QStringLiteral("/romfs/Kart/BodyTex"), game + QStringLiteral("/Kart/BodyTex")}) {
        QStringList names = QDir(dir).entryList({body + QStringLiteral("_*_Alb.szs")}, QDir::Files, QDir::Name);
        if (names.isEmpty()) continue;
        for (QString& n : names) n = n.mid(body.size() + 1).chopped(8);
        for (const char* pref : {"Mro", "A", "00", "Mii00"})
            if (names.contains(QLatin1String(pref))) return QLatin1String(pref);
        return names.first();
    }
    return QStringLiteral("Mro");
}

struct Part {
    SoftRaster::Mesh mesh;
    QImage alb, nrm, spm, bake, emblem_mask;
    bool glass = false, emblem = false, cutout = false;
};

/// Whether a colour texture's alpha is a cut-out mask (nearly all fully clear or fully solid) and not, as in some ported models, another
/// value such as gloss.
bool IsCutoutMask(const QImage& alb) {
    if (alb.isNull() || !alb.hasAlphaChannel()) return false;
    const QImage small = alb.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_RGBA8888);
    int clear = 0, middle = 0;
    for (int y = 0; y < small.height(); ++y)
        for (int x = 0; x < small.width(); ++x) {
            const int a = small.constScanLine(y)[x * 4 + 3];
            clear += a < 40;
            middle += a >= 40 && a <= 215;
        }
    return clear > 0 && middle * 20 < small.width() * small.height(); // under 5 % in between
}

QString Role(const QString& tex) {
    if (tex.startsWith(QLatin1String("Bake_"))) return QStringLiteral("bake");
    if (tex.startsWith(QLatin1String("Emblem"))) return QStringLiteral("emblem");
    if (tex.endsWith(QLatin1String("_Alb")) || tex.contains(QLatin1String("_Alb"))) return QStringLiteral("alb");
    if (tex.endsWith(QLatin1String("_Nrm"))) return QStringLiteral("nrm");
    if (tex.endsWith(QLatin1String("_Spm"))) return QStringLiteral("spm");
    return {};
}

} // namespace

QImage Render(const QString& entry_dir, const QString& game_dir, const QString& body, const QSize& size, QString* error, const Pose* pose_in) {
    const Pose pose = pose_in ? *pose_in : IconPose(body);
    const auto fail = [&](const QString& why) {
        if (error) *error = why;
        return QImage();
    };
    QString path = entry_dir + QStringLiteral("/romfs/Kart/Body/") + body + QStringLiteral(".szs");
    if (!QFileInfo::exists(path)) path = game_dir + QStringLiteral("/Kart/Body/") + body + QStringLiteral(".szs");
    Bfres::File f{Bfres::ReadSzs(path)};
    if (!f.Valid()) return fail(QStringLiteral("The kart model %1 could not be read.").arg(body));
    Textures tex{entry_dir, game_dir, body, PickVariant(entry_dir, game_dir, body), f.d, {}};

    // The body model and, for bikes, the middle-size swing arm (ArmB_*M) that the icons show.
    std::vector<qint64> models;
    qint64 main = f.Model(body);
    for (int i = 0; main < 0 && i < f.Models(); ++i)
        if (f.ModelName(f.ModelAt(i)).startsWith(QLatin1String("Body"))) main = f.ModelAt(i);
    if (main < 0 && f.Models() > 0) main = f.ModelAt(0);
    if (main < 0) return fail(QStringLiteral("The kart model %1 has no body.").arg(body));
    models.push_back(main);
    for (int i = 0; i < f.Models(); ++i) {
        const QString n = f.ModelName(f.ModelAt(i));
        if (f.ModelAt(i) != main && n.startsWith(QLatin1String("Arm")) && n.endsWith(QLatin1Char('M'))) models.push_back(f.ModelAt(i));
    }

    // A bike's arm model hangs on the body's joints: the rear swing arm on Jnt_ArmB, the front fork on Jnt_Handle, the suspension
    // on Jnt_SusB (the arm file's own joints are all at the origin).
    const auto body_bones = Bfres::Bones(f, main);
    const auto body_joint = [&](const QString& arm_bone) -> std::optional<QMatrix4x4> {
        static const std::pair<const char*, const char*> kJoints[] = {{"ArmB_B", "Jnt_ArmB"}, {"ArmB_F", "Jnt_Handle"}, {"Sus", "Jnt_SusB"}};
        for (const auto& [arm, joint] : kJoints)
            if (arm_bone == QLatin1String(arm))
                for (const auto& b : body_bones)
                    if (b.name == QLatin1String(joint)) return b.world;
        return std::nullopt;
    };
    std::vector<Part> parts;
    for (const qint64 m : models) {
        auto bones = Bfres::Bones(f, m);
        if (m != main)
            for (auto& b : bones)
                if (const auto at = body_joint(b.name)) b.world = *at * b.world;
        const auto matrix = Bfres::MatrixBones(f, m);
        const auto mats = Bfres::Materials(f, m);
        for (int s = 0; s < Bfres::Shapes(f, m); ++s) {
            Bfres::Shape shape;
            if (!Bfres::ReadShape(f, m, s, &shape)) continue;
            Part part;
            part.mesh = Bfres::InModelSpace(shape, bones, matrix);
            if (shape.material >= 0 && shape.material < static_cast<int>(mats.size())) {
                const Bfres::Material& mat = mats[static_cast<size_t>(shape.material)];
                part.glass = mat.name.contains(QLatin1String("Glass"), Qt::CaseInsensitive);
                for (const QString& t : mat.textures) {
                    const QString role = Role(t);
                    if (role == QLatin1String("alb") && part.alb.isNull()) part.alb = tex.Find(t);
                    else if (role == QLatin1String("nrm") && part.nrm.isNull()) part.nrm = tex.Find(t);
                    else if (role == QLatin1String("spm") && part.spm.isNull()) part.spm = tex.Find(t);
                    else if (role == QLatin1String("bake") && part.bake.isNull()) part.bake = tex.Find(t);
                    else if (role == QLatin1String("emblem")) part.emblem = true;
                }
            }
            part.cutout = IsCutoutMask(part.alb);
            parts.push_back(std::move(part));
        }
    }
    if (parts.empty()) return fail(QStringLiteral("The kart model %1 has no shapes this reader knows.").arg(body));

    QVector3D lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (const Part& p : parts)
        for (const auto& v : p.mesh.pos)
            for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v[static_cast<size_t>(k)]), hi[k] = std::max(hi[k], v[static_cast<size_t>(k)]);
    const QVector3D centre = (lo + hi) * 0.5f;
    const float radius = std::max(1e-3f, (hi - lo).length() * 0.5f);
    QMatrix4x4 model;
    model.rotate(pose.pitch, 1, 0, 0);
    model.rotate(pose.yaw, 0, 1, 0);
    model.translate(-centre);
    const float dist = radius / std::tan(qDegreesToRadians(pose.fov) * 0.5f) * 1.05f;
    QMatrix4x4 view_proj;
    view_proj.perspective(pose.fov, float(size.width()) / float(size.height()), std::max(0.01f, dist - radius * 2), dist + radius * 2);
    view_proj.translate(0, 0, -dist);
    const QVector3D eye(0, 0, dist);

    const QImage emblem = NeutralEmblem();
    // Studio light of the icons: a key light from the upper left front, a weaker fill from the right, a cool rim from behind.
    const QVector3D key = QVector3D(-0.45f, 0.75f, 0.55f).normalized(), fill = QVector3D(0.8f, 0.15f, 0.45f).normalized(),
                    back = QVector3D(0.1f, 0.5f, -0.85f).normalized();
    SoftRaster::Target target(size.width(), size.height());
    for (int glass_pass = 0; glass_pass < 2; ++glass_pass)
        for (const Part& p : parts) {
            if (p.glass != (glass_pass == 1)) continue;
            SoftRaster::Pass pass;
            pass.blend = p.glass;
            SoftRaster::Draw(target, p.mesh, model, view_proj, pass, [&](const SoftRaster::Fragment& fr, float out[4]) {
                float c[4] = {0.6f, 0.6f, 0.6f, 1.0f};
                if (!p.alb.isNull()) SoftRaster::Sample(p.alb, fr.u, fr.v, c);
                if (!p.glass && p.cutout && c[3] < 0.5f) return false; // cut-out parts
                if (p.emblem && fr.u2 >= 0 && fr.u2 <= 1 && fr.v2 >= 0 && fr.v2 <= 1) {
                    float e[4];
                    SoftRaster::Sample(emblem, fr.u2, fr.v2, e);
                    for (int k = 0; k < 3; ++k) c[k] = c[k] * (1 - e[3]) + e[k] * e[3];
                }
                QVector3D albedo(ToLinear(c[0]), ToLinear(c[1]), ToLinear(c[2]));
                QVector3D n = fr.normal;
                if (!p.nrm.isNull() && !fr.tangent.isNull()) {
                    float t[4];
                    SoftRaster::Sample(p.nrm, fr.u, fr.v, t);
                    // Normal maps keep only x and y (BC5, or BC1 with an empty blue in ported models): z is rebuilt, as the game's shaders do.
                    const float nx = t[0] * 2 - 1, ny = t[1] * 2 - 1, nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                    const QVector3D bent = (fr.tangent * nx + fr.bitangent * ny + n * nz).normalized();
                    if (!bent.isNull()) n = bent;
                }
                float ao = 1.0f;
                if (!p.bake.isNull()) {
                    float b[4];
                    SoftRaster::Sample(p.bake, fr.u1, fr.v1, b);
                    ao = 0.45f + 0.55f * b[0];
                }
                // _Spm is a specular MASK (near white on paint), not a colour: highlights stay white and modest so the paint keeps its hue.
                float spec = 0.5f, gloss = 0.7f;
                if (!p.spm.isNull()) {
                    float s[4];
                    SoftRaster::Sample(p.spm, fr.u, fr.v, s);
                    spec = (s[0] + s[1] + s[2]) / 3.0f;
                    gloss = s[3] < 0.999f ? s[3] : 0.7f;
                }
                const QVector3D spec_col(0.30f * spec, 0.30f * spec, 0.30f * spec);
                const QVector3D v = (eye - fr.world).normalized();
                const float nv = std::max(0.0f, QVector3D::dotProduct(n, v));
                const auto lambert = [&](const QVector3D& l) { return std::max(0.0f, QVector3D::dotProduct(n, l)); };
                const float sky = 0.5f + 0.5f * n.y();
                const float diffuse = 0.20f + 0.22f * sky + 1.05f * lambert(key) + 0.28f * lambert(fill) + 0.22f * lambert(back);
                const float power = 8.0f + gloss * 120.0f;
                const auto blinn = [&](const QVector3D& l) {
                    const QVector3D hv = (l + v).normalized();
                    return std::pow(std::max(0.0f, QVector3D::dotProduct(n, hv)), power) * (power + 8.0f) / 25.0f;
                };
                const float fres = 0.04f + 0.96f * std::pow(1.0f - nv, 5.0f);
                const float env = 0.35f + 0.65f * std::clamp(n.y() * 0.5f + 0.5f, 0.0f, 1.0f); // bright sky, darker floor
                QVector3D col = albedo * diffuse * ao;
                col += spec_col * (blinn(key) * 0.9f + blinn(fill) * 0.3f) * ao;
                col += QVector3D(fres, fres, fres) * (0.45f * spec * env * ao * (0.3f + 0.7f * gloss));
                out[0] = ToSrgb(col.x()), out[1] = ToSrgb(col.y()), out[2] = ToSrgb(col.z());
                out[3] = p.glass ? std::clamp(0.30f + fres * 0.45f, 0.0f, 0.85f) : 1.0f;
                return true;
            });
        }
    return target.Image();
}

QImage BaseIcon(const QString& game_dir, const QString& body) {
    const QString b = body.mid(4); // "K_Std"
    // Bodies in the character's colours have one icon per character (Mario's first).
    const QDir menu(game_dir + QStringLiteral("/UI/cmn/menu"));
    QStringList own = menu.entryList({QStringLiteral("tc_KP_%1_*^l.bntx").arg(b)}, QDir::Files, QDir::Name);
    if (!own.isEmpty()) {
        QString pick = own.first();
        for (const char* pref : {"Mro", "00", "A"})
            if (own.contains(QStringLiteral("tc_KP_%1_%2^l.bntx").arg(b, QLatin1String(pref)))) {
                pick = QStringLiteral("tc_KP_%1_%2^l.bntx").arg(b, QLatin1String(pref));
                break;
            }
        QFile file(menu.filePath(pick));
        if (file.open(QIODevice::ReadOnly)) return Bfres::Texture(file.readAll(), pick.chopped(5));
    }
    CtgpConvert::Sarc sarc, parts;
    if (!sarc.read(Bfres::ReadSzs(game_dir + QStringLiteral("/UI/cmn/menu.sarc")))) return {};
    const QByteArray layout = sarc.files.value(QStringLiteral("mn_L_KartParts_00.szs"));
    if (layout.isEmpty() || !parts.read(layout.startsWith("Yaz0") ? CtgpCeremony::Yaz0Decode(layout) : layout)) return {};
    for (auto it = parts.files.cbegin(); it != parts.files.cend(); ++it)
        if (it.value().startsWith("BNTX")) {
            const QImage img = Bfres::Texture(it.value(), QStringLiteral("tc_KP_%1^l").arg(b));
            if (!img.isNull()) return img;
        }
    return {};
}

QImage Make(const QString& entry_dir, const QString& game_dir, const QString& body, const QImage& base, QString* error) {
    if (base.isNull()) {
        if (error) *error = QStringLiteral("The game's own picture of this kart is missing.");
        return {};
    }
    const QImage kart = Render(entry_dir, game_dir, body, QSize(960, 640), error);
    if (kart.isNull()) return {};
    // The base icon's outline includes its rim (about 2.5 px): the kart itself goes inside that.
    const QRect box = AlphaBounds(base).adjusted(3, 3, -3, -3);
    return Outline(Fit(kart, box, base.size()));
}

} // namespace KartPicture
