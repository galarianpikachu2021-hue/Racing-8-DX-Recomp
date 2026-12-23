// SPDX-License-Identifier: GPL-3.0-or-later
#include "aspect_ui.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <cmath>
#include <cstring>

#include "menu_merge.h"

namespace AspectUi {
namespace {

// Layouts (hashed member names) whose root pane is not squeezed.
const QSet<QString> kNoRootSqueeze{QStringLiteral("b061c76e"), QStringLiteral("904e307e"), QStringLiteral("5078a7b0"),
                                   QStringLiteral("c1e2251e"), QStringLiteral("79edb528"), QStringLiteral("1ef48ed7")};
// Root pane also widened vertically by 1/s (the menu background, the loading screen).
const QSet<QString> kRootStretchY{QStringLiteral("cc5d377a"), QStringLiteral("b291a57f")};

enum Field { TX = 0x20, TY = 0x24, SX = 0x38, SY = 0x3C }; // from the pane name (pane section + 0x0C)
struct Set {
    const char* layout;
    const char* pane;
    Field field;
    bool inverse; ///< 1/s instead of s
};
// Single values set on top of the root squeeze: full-screen backgrounds, fades and captures widened back, a few pieces squeezed.
constexpr Set kSets[] = {
    {"b061c76e", "N_Pause_00", SX, false}, {"b061c76e", "N_All_00", SX, false}, {"4141b313", "RootPane", SX, false},
    {"64f64f62", "RootPane", SX, false}, {"0468a66a", "RootPane", SX, false}, {"196a863d", "RootPane", SX, false},
    {"196a863d", "N_Logo_01", SX, false}, {"196a863d", "N_Logo_00", SX, false}, {"196a863d", "N_All_01", SY, true},
    {"196a863d", "N_CheckBG_00", SX, true}, {"196a863d", "N_CheckBG_00", SY, true}, {"196a863d", "P_Black_BG_00", SX, true},
    {"196a863d", "P_Black_BG_00", SY, true}, {"196a863d", "P_BG_02", SX, true}, {"196a863d", "P_BG_02", SY, true},
    {"ca612e43", "L_Fade_00", SX, true}, {"b061c76e", "L_Fade_00", SX, true}, {"a136fd7c", "L_Fade_00", SX, true},
    {"639520ee", "L_Fade_00", SX, true}, {"fe743133", "P_BG_00", SX, true}, {"cc5d377a", "P_BlueBG_00", SX, true},
    {"cc5d377a", "P_Sparkle_00", SX, true}, {"cc5d377a", "P_Monogram_00", SX, true}, {"cc5d377a", "N_TitelePicAll_00", SX, true},
    {"cc5d377a", "P_TiteleBGBack_00", SY, true}, {"cc5d377a", "P_TiteleBG_00", SY, true}, {"cc5d377a", "P_TiteleBG_01", SY, true},
    {"61e313d5", "N_All_00", SX, true}, {"61e313d5", "N_All_00", SY, true}, {"9a7a5a0e", "N_Capture_00", SX, true},
    {"9a7a5a0e", "N_Capture_01", SX, true}, {"9a7a5a0e", "N_Capture_00", SY, true}, {"9a7a5a0e", "N_Capture_01", SY, true},
    {"44e1a771", "N_Capture_00", SX, true}, {"44e1a771", "N_Capture_00", SY, true},
    {"46305bab", "P_BG_00", SX, true}, // common.sarc cm_Window_00: the dialog's dimmer keeps the full width
    // race.sarc rc_HighlightAward_00 (the award coin before the ceremony): its full-screen blur, black-out and cinematic bars keep the width
    {"978ee6e3", "P_Blur_00", SX, true}, {"978ee6e3", "P_BlurMask_00", SX, true}, {"978ee6e3", "P_BlackOutBG_00", SX, true},
    {"978ee6e3", "P_CinematicsPtn_Up", SX, true}, {"978ee6e3", "P_CinematicsPtn_Ud", SX, true},
};
// Panes moved outwards (x position times 1/s): the race HUD's corner pieces, and title/menu pieces that sit on the wide background.
const QHash<QString, QStringList>& Spread() {
    static const QHash<QString, QStringList> map{
        {QStringLiteral("196a863d"), {QStringLiteral("N_LensFlare_00"), QStringLiteral("N_All_01")}},
        {QStringLiteral("ca612e43"),
         {QStringLiteral("L_RaceNum_00"), QStringLiteral("L_BtTimer_Ml"), QStringLiteral("N_BtInfoView_01"), QStringLiteral("N_BtInfoView_00"),
          QStringLiteral("L_BtStartRule_00"), QStringLiteral("L_BtKeidoroWantedPos00"), QStringLiteral("L_BtTeamScore_00"),
          QStringLiteral("L_ShineScore_00")}},
        {QStringLiteral("b061c76e"),
         {QStringLiteral("L_BtScore_00"), QStringLiteral("L_BtCoinCount_00"), QStringLiteral("L_BtKeidoroCoin_00"), QStringLiteral("L_Alarm_00"),
          QStringLiteral("L_Alarm_01"), QStringLiteral("N_ItemBoxPos_00"), QStringLiteral("L_ItemBox_00"), QStringLiteral("L_Rank_00"),
          QStringLiteral("L_LapCoin_00")}},
        {QStringLiteral("a136fd7c"),
         {QStringLiteral("N_BtScore_MlTeamPos_00"), QStringLiteral("L_BtCoinCount_00"), QStringLiteral("L_BtKeidoroCoin_00"),
          QStringLiteral("L_BtStartRule_00")}},
        {QStringLiteral("639520ee"),
         {QStringLiteral("N_BtScore_MlTeamPos_00"), QStringLiteral("L_BtCoinCount_00"), QStringLiteral("L_BtKeidoroCoin_00"),
          QStringLiteral("L_BtStartRule_00")}},
        {QStringLiteral("4141b313"), {QStringLiteral("N_All_00")}},
        {QStringLiteral("cc5d377a"),
         {QStringLiteral("N_Single_00"), QStringLiteral("N_Multi_00"), QStringLiteral("N_Multi_Open_00"), QStringLiteral("N_Multi_Open_01"),
          QStringLiteral("N_Multi_Open_02"), QStringLiteral("N_Multi_Open_03"), QStringLiteral("N_Multi_Open_04"),
          QStringLiteral("N_Single_Open_00"), QStringLiteral("N_Single_Open_01"), QStringLiteral("N_Single_Open_02"),
          QStringLiteral("N_Single_Open_03"), QStringLiteral("N_Single_Open_04"), QStringLiteral("N_Online_00"),
          QStringLiteral("N_LocalCommun_00"), QStringLiteral("N_Record_00"), QStringLiteral("N_amiibo_00"), QStringLiteral("N_MKTV_00"),
          QStringLiteral("N_Html_00"), QStringLiteral("N_LABO_00"), QStringLiteral("N_DLC_00"), QStringLiteral("N_Sound_00"),
          QStringLiteral("P_BoardShM_00"), QStringLiteral("P_BoardShL_00"), QStringLiteral("W_BoardBlur_M_00"),
          QStringLiteral("W_BoardBlur_L_00"), QStringLiteral("P_Sparkle_01"), QStringLiteral("P_Monogram_01"),
          QStringLiteral("P_Monogram_02"), QStringLiteral("P_Sparkle_02")}},
        {QStringLiteral("9a7a5a0e"), {QStringLiteral("N_PressABtn_00"), QStringLiteral("N_Logo_00")}},
        {QStringLiteral("6ec7bb3c"), {QStringLiteral("N_Btn_00")}},
        {QStringLiteral("44e1a771"), {QStringLiteral("N_Board_00"), QStringLiteral("N_Single_00"), QStringLiteral("N_Multi_00")}},
    };
    return map;
}

quint16 U16(const QByteArray& d, int at) { return static_cast<quint16>(static_cast<quint8>(d[at]) | (static_cast<quint8>(d[at + 1]) << 8)); }
quint32 U32(const QByteArray& d, int at) {
    return static_cast<quint32>(static_cast<quint8>(d[at])) | (static_cast<quint32>(static_cast<quint8>(d[at + 1])) << 8) |
           (static_cast<quint32>(static_cast<quint8>(d[at + 2])) << 16) | (static_cast<quint32>(static_cast<quint8>(d[at + 3])) << 24);
}

/// Pane name -> offset of the name, for every pane section of a little-endian BFLYT (the first pane of a name wins).
QHash<QString, int> Panes(const QByteArray& b) {
    QHash<QString, int> out;
    if (b.size() < 0x14 || !b.startsWith("FLYT")) return out;
    static const QByteArray kinds[] = {"pan1", "pic1", "txt1", "wnd1", "bnd1", "prt1", "scr1", "ali1"};
    int pos = U16(b, 6);
    const int count = U16(b, 0x10);
    for (int i = 0; i < count && pos + 8 <= b.size(); ++i) {
        const QByteArray magic = b.mid(pos, 4);
        const quint32 size = U32(b, pos + 4);
        for (const auto& k : kinds) {
            if (magic == k && pos + 0x24 <= b.size()) {
                const QByteArray raw = b.mid(pos + 0x0C, 0x18);
                const QString name = QString::fromLatin1(raw.left(raw.indexOf('\0') < 0 ? raw.size() : raw.indexOf('\0')));
                if (!out.contains(name)) out.insert(name, pos + 0x0C);
                break;
            }
        }
        if (size < 8) break;
        pos += static_cast<int>(size);
    }
    return out;
}

float GetF(const QByteArray& b, int at) {
    float f;
    std::memcpy(&f, b.constData() + at, 4);
    return f;
}
void PutF(QByteArray& b, int at, float f) { std::memcpy(b.data() + at, &f, 4); }

/// Patches every BFLYT of a layout archive (Yaz0 SARC, members named by hash) in place: the sizes never change, so the archive keeps
/// its exact structure. Returns the new .szs, or an empty array when nothing changed. `changed` counts the layouts touched.
QByteArray PatchSzs(const QByteArray& szs, double s, int& changed, const QSet<QString>* only = nullptr) {
    QByteArray raw = MenuMerge::Yaz0Decode(szs);
    if (raw.size() < 0x20 || !raw.startsWith("SARC") || U16(raw, 6) != 0xFEFF || std::memcmp(raw.constData() + 0x14, "SFAT", 4) != 0) return {};
    const quint32 data_off = U32(raw, 0x0C);
    const int count = U16(raw, 0x1A);
    const int names_off = 0x20 + 16 * count + 8;
    bool any = false;
    for (int i = 0; i < count; ++i) {
        const int node = 0x20 + 16 * i;
        const quint32 hash = U32(raw, node), attr = U32(raw, node + 4), start = data_off + U32(raw, node + 8), end = data_off + U32(raw, node + 12);
        if (end > static_cast<quint32>(raw.size()) || start > end) continue;
        QString key;
        if ((attr >> 24) == 1) {
            const int noff = names_off + static_cast<int>(attr & 0xFFFFFF) * 4;
            key = QString::fromLatin1(raw.constData() + noff);
        } else {
            key = QStringLiteral("%1").arg(hash, 8, 16, QLatin1Char('0'));
        }
        QByteArray member = raw.mid(static_cast<int>(start), static_cast<int>(end - start));
        // Scenes the engine draws 16:9 keep the game's own layouts: the title screen's demo race and the award replay, filmed by
        // replay cameras that keep the 16:9 projection (the engine shows those frames 16:9 in the middle). Everything else in the
        // race archive (HUD, results, pause, highlight reel) is seen over the wide race camera and is squeezed.
        // Same list as KEEP_16_9 in tools/aspect/aspect_ui.py.
        // The award coin (rc_HighlightAward_00, 978ee6e3) is no longer kept: the award replay behind it is a wide frame now, and the
        // unsqueezed coin came out twice as wide at 32:9. Its page (c16f811f) stays: squeezing it would squeeze the replay viewer twice.
        static const QSet<QString> keep{QStringLiteral("8c72b105"), QStringLiteral("10ae858e"), QStringLiteral("c16f811f")};
        if (s < 1.0 && keep.contains(key)) continue;
        if (only && !only->contains(key)) continue;
        if (!member.startsWith("FLYT") || !PatchLayout(key, member, s)) continue;
        std::memcpy(raw.data() + start, member.constData(), static_cast<size_t>(member.size()));
        any = true;
        ++changed;
    }
    return any ? MenuMerge::Yaz0Encode(raw) : QByteArray{};
}

} // namespace

bool PatchLayout(const QString& key, QByteArray& b, double s) {
    const QHash<QString, int> panes = Panes(b);
    if (panes.isEmpty()) return false;
    const QByteArray before = b;
    const auto put = [&](const QString& pane, Field f, double v) {
        if (const auto it = panes.find(pane); it != panes.end() && *it + f + 4 <= b.size()) PutF(b, *it + f, static_cast<float>(v));
    };
    if (s > 1.0) {
        // Narrower than 16:9 (16:10 Steam Deck, 4:3): the renderer narrows the UI by v = 1/s, so the layouts keep the full width and give
        // up height instead (v of it, centred): every root pane's height x v, so each menu is the 16:9 menu made smaller with its true
        // shape (the main menu's character art, boards and buttons included), faders and the title capture wider, result screens
        // smaller, and the race HUD squeezed through its own container. Full-screen pictures are grown evenly to cover the screen
        // (cropped at the sides) instead of stretched, so nothing is squashed.
        const double v = 1.0 / s;
        static const QSet<QString> keep{QStringLiteral("b061c76e"), QStringLiteral("61e313d5")}; // race HUD, loading window
        if (!keep.contains(key)) put(QStringLiteral("RootPane"), SY, v);
        static const QSet<QString> smaller{QStringLiteral("64f64f62"), QStringLiteral("0468a66a"), QStringLiteral("4141b313")};
        static const QSet<QString> wider{QStringLiteral("5078a7b0"), QStringLiteral("c1e2251e"), QStringLiteral("79edb528")};
        if (smaller.contains(key)) put(QStringLiteral("RootPane"), SX, v);
        if (wider.contains(key)) put(QStringLiteral("RootPane"), SX, 1.0 / v);
        if (key == QLatin1String("b061c76e")) {
            put(QStringLiteral("N_All_00"), SY, v);
            put(QStringLiteral("N_Pause_00"), SY, v);
            put(QStringLiteral("L_Fade_00"), SY, 1.0 / v); // the course intro's white haze sits in N_All_00: keep it full height
        }
        if (key == QLatin1String("9a7a5a0e")) put(QStringLiteral("N_Capture_01"), SX, 1.0 / v);
        // Full-screen pictures (fades, backgrounds, blurs: 1280x720 in layout units) in squeezed layouts cover the screen: grown by 1/v
        // both ways (true shape, full height, the sides cropped), so a fade or the course intro's white haze has no bands at the top
        // and bottom and a picture is never squashed.
        if (keep.contains(key)) return b != before;
        int pos = U16(b, 6);
        const int count = U16(b, 0x10);
        for (int i = 0; i < count && pos + 8 <= b.size(); ++i) {
            const quint32 size = U32(b, pos + 4);
            if (std::memcmp(b.constData() + pos, "pic1", 4) == 0 && pos + 0x0C + 0x48 <= b.size()) {
                const int n = pos + 0x0C;
                const float sx = GetF(b, n + SX), sy = GetF(b, n + SY), w = GetF(b, n + 0x40), h = GetF(b, n + 0x44);
                if (std::fabs(w * sx) >= 1270.0f && std::fabs(h * sy) >= 710.0f) {
                    PutF(b, n + SX, static_cast<float>(sx / v));
                    PutF(b, n + SY, static_cast<float>(sy / v));
                }
            }
            if (size < 8) break;
            pos += static_cast<int>(size);
        }
        return b != before;
    }
    if (!kNoRootSqueeze.contains(key)) put(QStringLiteral("RootPane"), SX, s);
    if (kRootStretchY.contains(key)) put(QStringLiteral("RootPane"), SY, 1.0 / s);
    for (const Set& e : kSets) {
        if (key != QLatin1String(e.layout)) continue;
        const double v = e.inverse ? 1.0 / s : s;
        // A mirrored pane (scale -1, e.g. the award's upper cinematic bar) keeps its sign.
        const auto it = panes.find(QString::fromLatin1(e.pane));
        const bool mirrored = it != panes.end() && *it + e.field + 4 <= b.size() && GetF(b, *it + e.field) < 0.0f;
        put(QString::fromLatin1(e.pane), e.field, mirrored ? -v : v);
    }
    if (const auto it = Spread().find(key); it != Spread().end()) {
        for (const QString& pane : *it) {
            if (const auto p = panes.find(pane); p != panes.end()) PutF(b, *p + TX, static_cast<float>(GetF(b, *p + TX) / s));
        }
    }
    return b != before;
}

int Generate(double aspect, const QStringList& source_dirs, const QString& vanilla_cmn_dir, const QString& out_dir, QString* error) {
    if (aspect < 1.32 || std::abs(aspect - 16.0 / 9.0) < 1e-4) { // 4:3 is the narrowest shape the layouts handle
        if (error) *error = QStringLiteral("unsupported aspect ratio");
        return -1;
    }
    const double s = (16.0 / 9.0) / aspect;
    const QDir vanilla(QFileInfo(vanilla_cmn_dir).absoluteFilePath());
    if (!vanilla.exists()) {
        if (error) *error = QCoreApplication::translate("Messages", "The game's own UI files are missing (%1).").arg(vanilla_cmn_dir);
        return -1;
    }
    const QString out_cmn = QDir(out_dir).filePath(QStringLiteral("romfs/UI/cmn"));
    int changed = 0;
    QDirIterator it(vanilla.absolutePath(), {QStringLiteral("*.sarc"), QStringLiteral("*.szs")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString rel = vanilla.relativeFilePath(path);
        // Only the race HUD is made wide: menus, the title and loading screens keep the game's own 16:9 layouts, which the engine shows
        // in the middle of the window with chequered flag bars at the sides (a race frame is the only wide one).
        // (16:10, narrower than 16:9, still changes every layout: the 16:9 picture would otherwise have bars above and below.)
        // Exception: the common dialog window (quit confirmation in a race), drawn over the wide race picture.
        const bool dialog_only = s < 1.0 && rel == QLatin1String("common.sarc");
        if (s < 1.0 && rel != QLatin1String("race.sarc") && !dialog_only) continue;
        static const QSet<QString> dialog_keys{QStringLiteral("46305bab")};
        // The archive a mod already replaces (the first in load order) is the one to adapt, else the game's own.
        QString src = path;
        for (const QString& mod : source_dirs) {
            const QString cand = QDir(mod).filePath(QStringLiteral("romfs/UI/cmn/") + rel);
            if (QFileInfo::exists(cand)) {
                src = cand;
                break;
            }
        }
        QFile f(src);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QByteArray data = f.readAll();
        QByteArray result;
        if (rel.endsWith(QLatin1String(".sarc"))) {
            MenuMerge::Archive arc;
            if (!arc.read(data)) continue;
            bool any = false;
            for (auto& m : arc.members) {
                if (!m.name.endsWith(QLatin1String(".szs"))) continue;
                const QByteArray patched = PatchSzs(m.data, s, changed, dialog_only ? &dialog_keys : nullptr);
                if (!patched.isEmpty()) {
                    m.data = patched;
                    any = true;
                }
            }
            if (any) result = arc.write();
        } else {
            result = PatchSzs(data, s, changed, dialog_only ? &dialog_keys : nullptr);
        }
        if (result.isEmpty()) continue;
        const QString dst = QDir(out_cmn).filePath(rel);
        QDir().mkpath(QFileInfo(dst).absolutePath());
        QFile o(dst);
        if (!o.open(QIODevice::WriteOnly | QIODevice::Truncate) || o.write(result) != result.size()) {
            if (error) *error = QCoreApplication::translate("Messages", "Could not write %1.").arg(dst);
            return -1;
        }
    }
    return changed;
}

} // namespace AspectUi
