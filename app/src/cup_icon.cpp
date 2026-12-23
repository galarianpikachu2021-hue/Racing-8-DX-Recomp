// SPDX-License-Identifier: GPL-3.0-or-later
#include "cup_icon.h"

#include "bntx_edit.h"
#include "layout_edit.h"
#include "menu_merge.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <vector>

#include "ctgp_ceremony.h"

namespace CupIcon {
namespace {

QImage ToImage(const CtgpCeremony::Rgba& r) {
    return QImage(reinterpret_cast<const uchar*>(r.px.constData()), r.w, r.h, QImage::Format_RGBA8888).copy();
}
CtgpCeremony::Rgba FromImage(const QImage& in) {
    const QImage img = in.convertToFormat(QImage::Format_RGBA8888);
    CtgpCeremony::Rgba r{img.width(), img.height(), {}};
    r.px.resize(qsizetype(img.width()) * img.height() * 4);
    for (int y = 0; y < img.height(); ++y) std::memcpy(r.px.data() + qsizetype(y) * img.width() * 4, img.constScanLine(y), size_t(img.width()) * 4);
    return r;
}

enum class Kind { Colour, Line, Normal };

/// Pixels that differ between the two icons (= their emblems), grown by `grow` pixels.
std::vector<bool> EmblemMask(const QImage& a, const QImage& b, int grow) {
    const int w = a.width(), h = a.height();
    std::vector<bool> m(size_t(w) * h, false), out(size_t(w) * h, false);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            const int d = std::abs(qRed(p) - qRed(q)) + std::abs(qGreen(p) - qGreen(q)) + std::abs(qBlue(p) - qBlue(q)) + std::abs(qAlpha(p) - qAlpha(q));
            m[size_t(y) * w + x] = d > 36;
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            bool any = false;
            for (int dy = -grow; dy <= grow && !any; ++dy)
                for (int dx = -grow; dx <= grow && !any; ++dx) {
                    const int xx = x + dx, yy = y + dy;
                    any = xx >= 0 && yy >= 0 && xx < w && yy < h && m[size_t(yy) * w + xx];
                }
            out[size_t(y) * w + x] = any;
        }
    return out;
}

/// The colour of the inner disc's background: the median of unmasked pixels near the centre.
QRgb Background(const QImage& img, const std::vector<bool>& mask) {
    const int w = img.width(), h = img.height();
    std::vector<int> r, g, b, a;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double dx = (x + 0.5) / w - 0.5, dy = (y + 0.5) / h - 0.47;
            if (dx * dx + dy * dy > 0.27 * 0.27 || mask[size_t(y) * w + x]) continue;
            const QRgb p = img.pixel(x, y);
            r.push_back(qRed(p)), g.push_back(qGreen(p)), b.push_back(qBlue(p)), a.push_back(qAlpha(p));
        }
    const auto med = [](std::vector<int>& v) {
        if (v.empty()) return 0;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    };
    return qRgba(med(r), med(g), med(b), med(a));
}

/// Purple frame -> the wanted colour (hue and saturation of the target, lightness kept).
void Recolour(QImage& img, const QColor& to) {
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = QColor::fromRgba(img.pixel(x, y));
            const int hue = c.hslHue();
            if (hue < 250 || hue > 335 || c.hslSaturation() < 40) continue;
            QColor n = QColor::fromHsl(to.hslHue() < 0 ? 0 : to.hslHue(), std::min(255, to.hslSaturation() * c.hslSaturation() / 200 + 40),
                                       std::clamp(c.lightness() * (to.lightness() + 64) / 192, 0, 255), c.alpha());
            img.setPixel(x, y, n.rgba());
        }
}

// Inner rim starts at x=29 on the 200px menu texture and x=30 on the
// 210px race texture. Round the inset once so both sides stay symmetric.
QRect EmblemBox(int w, int h, bool custom) {
    if (custom) {
        const int side = std::min(w, h);
        const int size = side - 2 * qRound(side / 7.0);
        return QRect((w - size) / 2, (h - size) / 2, size, size);
    }
    const int size = qRound(0.40 * w);
    return QRect(w / 2 - size / 2, qRound(0.44 * h) - size / 2, size, size);
}

QImage Fit(const QImage& emblem, int size, bool custom) {
    QImage canvas(size, size, QImage::Format_RGBA8888);
    canvas.fill(Qt::transparent);
    const QImage scaled = emblem.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
    QPainter p(&canvas);
    if (custom) {
        // Older settings can point to rectangular pictures without a saved mask.
        QPainterPath circle;
        circle.addEllipse(QRectF(canvas.rect()));
        p.setRenderHint(QPainter::Antialiasing);
        p.setClipPath(circle);
    }
    p.drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
    return canvas;
}

/// The shape of a picture emblem, for the line and normal-map icons (the shiny coin of the results intro uses them): a picture fills
/// its whole circle, so its alpha is no shape. The shape is what stands out from the picture's own background (the median
/// brightness of its rim): a dark drawing on a light picture, or the other way round. Returned as alpha.
QImage Shape(const QImage& picture) {
    const QImage e = picture.convertToFormat(QImage::Format_ARGB32);
    const int w = e.width(), h = e.height();
    const auto lum = [](QRgb c) { return (0.299 * qRed(c) + 0.587 * qGreen(c) + 0.114 * qBlue(c)) / 255.0; };
    std::vector<double> rim;
    const double cx = w / 2.0, cy = h / 2.0, r = std::min(w, h) / 2.0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const QRgb c = e.pixel(x, y);
            if (qAlpha(c) >= 128 && std::hypot(x + 0.5 - cx, y + 0.5 - cy) > 0.85 * r) rim.push_back(lum(c));
        }
    double bg = 1.0;
    if (!rim.empty()) {
        std::nth_element(rim.begin(), rim.begin() + rim.size() / 2, rim.end());
        bg = rim[rim.size() / 2];
    }
    QImage out(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const QRgb c = e.pixel(x, y);
            const double v = std::clamp((std::abs(lum(c) - bg) - 0.22) / 0.15, 0.0, 1.0) * (qAlpha(c) / 255.0);
            out.setPixel(x, y, qRgba(255, 255, 255, int(std::lround(v * 255))));
        }
    return out;
}

QImage Process(const QImage& coin, const QImage& boo, Kind kind, const QColor& colour, const QImage& emblem) {
    QImage img = coin.convertToFormat(QImage::Format_RGBA8888);
    const int w = img.width(), h = img.height();
    const std::vector<bool> mask = EmblemMask(coin, boo, std::max(1, w / 100));
    const QRgb bg = kind == Kind::Line ? qRgba(0, 0, 0, 255) : Background(img, mask);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (mask[size_t(y) * w + x]) img.setPixel(x, y, bg);
    if (kind == Kind::Colour) Recolour(img, colour);
    const bool custom = !emblem.isNull();
    const QRect box = EmblemBox(w, h, custom);
    const QImage fitted = Fit(custom ? emblem : DefaultEmblem(256), box.width(), custom);
    if (kind == Kind::Colour) {
        QPainter p(&img);
        p.drawImage(box.topLeft(), fitted);
        return img;
    }
    const QImage e = custom ? Shape(fitted) : fitted;
    if (kind == Kind::Line) { // white outline of the emblem's shape, like CTGP's line icons
        const int t = std::max(1, w / 90);
        for (int y = 0; y < e.height(); ++y)
            for (int x = 0; x < e.width(); ++x) {
                if (qAlpha(e.pixel(x, y)) < 128) continue;
                bool edge = false;
                for (int dy = -t; dy <= t && !edge; ++dy)
                    for (int dx = -t; dx <= t && !edge; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        edge = xx < 0 || yy < 0 || xx >= e.width() || yy >= e.height() || qAlpha(e.pixel(xx, yy)) < 128;
                    }
                if (edge) img.setPixel(box.x() + x, box.y() + y, qRgba(255, 255, 255, 255));
            }
    } else { // normal map: the emblem as a raised shape
        const auto height = [&](int x, int y) {
            x = std::clamp(x, 0, e.width() - 1), y = std::clamp(y, 0, e.height() - 1);
            return qAlpha(e.pixel(x, y)) / 255.0;
        };
        const int r = std::max(1, w / 120);
        for (int y = 0; y < e.height(); ++y)
            for (int x = 0; x < e.width(); ++x) {
                const double dx = (height(x + r, y) - height(x - r, y)) * 2.0, dy = (height(x, y + r) - height(x, y - r)) * 2.0;
                if (dx == 0.0 && dy == 0.0) continue;
                double nx = -dx, ny = -dy, nz = 1.0;
                const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
                nx /= len, ny /= len, nz /= len;
                img.setPixel(box.x() + x, box.y() + y,
                             qRgba(int(std::lround(127.5 + nx * 127.5)), int(std::lround(127.5 + ny * 127.5)), int(std::lround(127.5 + nz * 127.5)), 255));
            }
    }
    return img;
}

bool ReadFile(const QString& path, QByteArray* out, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot read %1").arg(path);
        return false;
    }
    *out = f.readAll();
    return true;
}

} // namespace

QImage DefaultEmblem(int size) {
    QImage img(size, size, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = size, arm = 0.26 * s, half = 0.48 * s, c = s / 2;
    QPainterPath plus;
    plus.addRoundedRect(QRectF(c - arm / 2, c - half, arm, 2 * half), arm * 0.3, arm * 0.3);
    plus.addRoundedRect(QRectF(c - half, c - arm / 2, 2 * half, arm), arm * 0.3, arm * 0.3);
    plus.setFillRule(Qt::WindingFill);
    p.setPen(QPen(QColor(30, 30, 40), s * 0.05, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(QColor(255, 255, 255));
    p.drawPath(plus.simplified());
    return img;
}

bool Make(const QString& ctgp_race_dir, const QString& out_dir, const QString& name, const QColor& colour, const QImage& emblem_in, QString* error) {
    if (name.size() != 4) {
        if (error) *error = QStringLiteral("icon names have four characters");
        return false;
    }
    const struct { const char* suffix; Kind kind; } parts[] = {{"130x130^h", Kind::Colour}, {"Line128x128^s", Kind::Line}, {"Line^s", Kind::Line}, {"Nml^l", Kind::Normal}};
    QDir().mkpath(out_dir);
    for (const auto& part : parts) {
        QByteArray coin_file, boo_file;
        const QString suffix = QString::fromLatin1(part.suffix);
        if (!ReadFile(QDir(ctgp_race_dir).filePath(QStringLiteral("ym_CupIconCoin_%1.bntx").arg(suffix)), &coin_file, error) ||
            !ReadFile(QDir(ctgp_race_dir).filePath(QStringLiteral("ym_CupIconBoo_%1.bntx").arg(suffix)), &boo_file, error))
            return false;
        const CtgpCeremony::Rgba coin = CtgpCeremony::DecodeTexture(coin_file, error), boo = CtgpCeremony::DecodeTexture(boo_file, error);
        if (coin.isNull() || boo.isNull() || coin.w != boo.w || coin.h != boo.h) {
            if (error && error->isEmpty()) *error = QStringLiteral("CTGP's cup icons could not be read");
            return false;
        }
        const QImage made = Process(ToImage(coin), ToImage(boo), part.kind, colour, emblem_in);
        QByteArray out = coin_file;
        QString warn;
        if (!CtgpCeremony::EncodeTexture(out, FromImage(made), &warn) && !warn.isEmpty()) {
            if (error) *error = warn;
            return false;
        }
        out.replace(QByteArrayLiteral("ym_CupIconCoin"), QByteArrayLiteral("ym_CupIcon") + name.toLatin1()); // same length
        QSaveFile f(QDir(out_dir).filePath(QStringLiteral("ym_CupIcon%1_%2.bntx").arg(name, suffix)));
        if (!f.open(QIODevice::WriteOnly) || f.write(out) < 0 || !f.commit()) {
            if (error) *error = QStringLiteral("cannot write the icon of %1").arg(name);
            return false;
        }
    }
    return true;
}

namespace {

bool WriteMenu(const MenuMerge::Archive& menu, const QString& out_menu, QString* error) {
    QDir().mkpath(QFileInfo(out_menu).absolutePath());
    QSaveFile f(out_menu);
    if (!f.open(QIODevice::WriteOnly) || f.write(menu.write()) < 0 || !f.commit()) {
        if (error) *error = QStringLiteral("cannot write %1").arg(out_menu);
        return false;
    }
    return true;
}

int MemberWith(const MenuMerge::Archive& a, const char* magic) {
    for (int i = 0; i < a.members.size(); ++i)
        if (a.members[i].data.startsWith(magic)) return i;
    return -1;
}

/// The cup screen's L / R hint copied onto the battle arena screen (see MakeMenu).
bool AddArenaPaging(MenuMerge::Archive& menu, QString* error) {
    MenuMerge::Archive cup, arena;
    const int ci = menu.find(QStringLiteral("mn_GrprCupSlct_00.szs")), ai = menu.find(QStringLiteral("mn_BattleCourseSlct_00.szs"));
    if (ci < 0 || ai < 0 || !cup.read(MenuMerge::Yaz0Decode(menu.members[ci].data)) || !arena.read(MenuMerge::Yaz0Decode(menu.members[ai].data))) {
        if (error) *error = QStringLiteral("the cup or battle arena screen is missing from the menu archive");
        return false;
    }
    const int cl = MemberWith(cup, "FLYT"), cb = MemberWith(cup, "BNTX"), al = MemberWith(arena, "FLYT"), ab = MemberWith(arena, "BNTX");
    if (cl < 0 || cb < 0 || al < 0 || ab < 0) {
        if (error) *error = QStringLiteral("unexpected cup or battle arena screen files");
        return false;
    }
    // The hint: CTGP DX's cup screen has it as N_ChangeIcon_01 (its N_ChangeIcon_00 holds other tabs), the game's own as
    // N_ChangeIcon_00. Copied as N_ArenaPage_00 (the name the engine shows), hidden.
    const QByteArray& cup_layout = cup.members[cl].data;
    const bool ctgp = Flyt::HasPane(cup_layout, QStringLiteral("N_ChangeIcon_01"));
    const QString group = ctgp ? QStringLiteral("N_ChangeIcon_01") : QStringLiteral("N_ChangeIcon_00");
    const QString tab_l = ctgp ? QStringLiteral("P_UndrBase_CTL_00") : QStringLiteral("P_UndrBase_L_00");
    const QString tab_r = ctgp ? QStringLiteral("P_UndrBase_CTR_00") : QStringLiteral("P_UndrBase_R_00");
    QStringList textures;
    QByteArray layout = Flyt::CopyPanes(arena.members[al].data, cup_layout, group, QStringLiteral("N_All_00"), &textures, error,
                                        QStringLiteral("N_ArenaPage_00"));
    if (layout.isEmpty()) return false;
    // The arena board (W_Board_00) spans y -162..270 and x -594..594 here: the tabs sit above its top corners, 0.8 of the cup
    // page's size (the arena box is smaller than the cup screen's).
    constexpr float kScale = 0.8f;
    if (!Flyt::SetPane(layout, QStringLiteral("N_ArenaPage_00"), 0, 292, kScale, kScale) || !Flyt::SetVisible(layout, QStringLiteral("N_ArenaPage_00"), false) ||
        !Flyt::SetPane(layout, tab_l, -540 / kScale, 0, 1, 1) || !Flyt::SetPane(layout, tab_r, 540 / kScale, 0, 1, 1)) {
        if (error) *error = QStringLiteral("the L / R hint panes are missing");
        return false;
    }
    // textures the cup screen's archive does not hold (the button glyphs NXBtnIcon*) come from the common archive, for both screens
    const QStringList in_cup = Bntx::Names(cup.members[cb].data);
    textures.erase(std::remove_if(textures.begin(), textures.end(), [&](const QString& t) { return !in_cup.contains(t); }), textures.end());
    const QByteArray bntx = Bntx::AddFrom(arena.members[ab].data, cup.members[cb].data, textures, error);
    if (bntx.isEmpty()) return false;
    arena.members[al].data = layout;
    arena.members[ab].data = bntx;
    menu.members[ai].data = MenuMerge::Yaz0Encode(arena.write());
    return true;
}

} // namespace

bool MakeMenu(const QString& source_menu, const QString& out_menu, const QList<MenuCup>& cups, bool arena_paging, QString* error) {
    static const QString kLayout = QStringLiteral("mn_L_CupSlctBtn_00.szs"), kCoin = QStringLiteral("ym_CupIconCoin^h"),
                         kBoo = QStringLiteral("ym_CupIconTeresa^h");
    QByteArray raw;
    if (!ReadFile(source_menu, &raw, error)) return false;
    MenuMerge::Archive menu, layout;
    if (!menu.read(raw)) {
        if (error) *error = QStringLiteral("%1 is not a menu archive").arg(source_menu);
        return false;
    }
    if (arena_paging && !AddArenaPaging(menu, error)) return false;
    if (cups.isEmpty()) return WriteMenu(menu, out_menu, error);
    const int li = menu.find(kLayout);
    if (li < 0 || !layout.read(MenuMerge::Yaz0Decode(menu.members[li].data))) {
        if (error) *error = QStringLiteral("%1 has no cup screen layout").arg(source_menu);
        return false;
    }
    int bi = -1;
    for (int i = 0; i < layout.members.size(); ++i)
        if (layout.members[i].data.startsWith("BNTX")) bi = i;
    const QStringList have = bi < 0 ? QStringList() : Bntx::Names(layout.members[bi].data);
    if (!have.contains(kCoin) || !have.contains(kBoo)) {
        if (error) *error = QStringLiteral("the cup screen in %1 is not CTGP DX's (no Coin and Boo cup icons)").arg(source_menu);
        return false;
    }
    QStringList names;
    for (const MenuCup& c : cups) names << QStringLiteral("ym_CupIcon%1^h").arg(c.name);
    const QByteArray& old = layout.members[bi].data;
    const CtgpCeremony::Rgba coin = CtgpCeremony::DecodeTexture(old, error, kCoin), boo = CtgpCeremony::DecodeTexture(old, error, kBoo);
    if (coin.isNull() || boo.isNull() || coin.w != boo.w || coin.h != boo.h) return false;
    // copies of the Coin icon, as BC3 (BC7, the original's format, has the same block size but no encoder here)
    QByteArray bntx = Bntx::AddCopies(old, kCoin, names, 0x1c06, error);
    if (bntx.isEmpty()) return false;
    for (int i = 0; i < cups.size(); ++i) {
        const QImage made = Process(ToImage(coin), ToImage(boo), Kind::Colour, cups[i].colour, cups[i].emblem);
        if (!CtgpCeremony::EncodeTexture(bntx, FromImage(made), error, names[i])) return false;
    }
    layout.members[bi].data = bntx;
    int patterns = 0;
    for (auto& m : layout.members) {
        if (!m.data.startsWith("FLAN")) continue;
        const int n = Flan::AddPatternFrames(m.data, kCoin, names, error);
        if (n < 0) return false;
        patterns += n;
    }
    if (patterns == 0) {
        if (error) *error = QStringLiteral("the cup icon animation was not found in %1").arg(source_menu);
        return false;
    }
    menu.members[li].data = MenuMerge::Yaz0Encode(layout.write());
    return WriteMenu(menu, out_menu, error);
}

} // namespace CupIcon
