// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller_mapper.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QShowEvent>
#include <QLabel>
#include <QPushButton>
#include <QScopeGuard>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

#include "ini_file.h"
#include "launcher_style.h"
#include "pad_view.h"
#include "stick_binding.h"

/// A player's box: outlined when its buttons are the ones listed below; a click picks it.
class PadCard : public QFrame {
public:
    explicit PadCard(std::function<void()> clicked, QWidget* parent = nullptr) : QFrame(parent), picked(std::move(clicked)) {
        setCursor(Qt::PointingHandCursor);
    }
    void setSelected(bool on) {
        if (on == chosen) return;
        chosen = on;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(chosen ? LauncherStyle::Accent() : LauncherStyle::Ink(50), chosen ? 2 : 1));
        p.setBrush(LauncherStyle::Ink(chosen ? 14 : 6));
        p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 9, 9);
    }
    void mousePressEvent(QMouseEvent*) override { picked(); }

private:
    std::function<void()> picked;
    bool chosen = false;
};

namespace {
const QString kSection = QStringLiteral("Controls");

const char* const kButtons[] = {"button_a",     "button_b",      "button_x",     "button_y",      "button_lstick",  "button_rstick",
                                "button_l",     "button_r",      "button_zl",    "button_zr",     "button_plus",    "button_minus",
                                "button_dleft", "button_dup",    "button_dright", "button_ddown", "button_slleft",  "button_srleft",
                                "button_home",  "button_screenshot", "button_slright", "button_srright"};
const char* const kSticks[] = {"lstick", "rstick"};

/// The rows: the Switch input and its setting.
struct Input {
    const char* setting;
    const char* label;
    bool stick;
};
const Input kInputs[] = {
    {"button_a", "A", false},          {"button_b", "B", false},          {"button_x", "X", false},
    {"button_y", "Y", false},          {"button_l", "L", false},          {"button_r", "R", false},
    {"button_zl", "ZL", false},        {"button_zr", "ZR", false},        {"button_plus", "+ (Plus)", false},
    {"button_minus", "- (Minus)", false}, {"button_dup", "D-pad up", false}, {"button_ddown", "D-pad down", false},
    {"button_dleft", "D-pad left", false}, {"button_dright", "D-pad right", false},
    {"button_lstick", "Left stick press", false}, {"button_rstick", "Right stick press", false},
    {"button_home", "Home", false},    {"button_screenshot", "Capture", false},
    {"lstick", "Left stick", true},    {"rstick", "Right stick", true},
};

QMap<QString, QString> Params(const QString& param) {
    QMap<QString, QString> out;
    for (const auto& part : param.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const int c = part.indexOf(QLatin1Char(':'));
        if (c > 0) out.insert(part.left(c), part.mid(c + 1));
    }
    return out;
}

QString Engine(const QString& param) { return Params(param).value(QStringLiteral("engine")); }

/// How the engine's live lines name a controller.
QString LiveKey(const QString& dev) {
    const auto p = Params(dev);
    return p.value(QStringLiteral("guid")) + QLatin1Char(':') + p.value(QStringLiteral("port"), QStringLiteral("0"));
}

/// Same physical controller (or both the keyboard).
bool SameDevice(const QString& a, const QString& b) {
    const auto pa = Params(a), pb = Params(b);
    const QString ea = pa.value(QStringLiteral("engine")), eb = pb.value(QStringLiteral("engine"));
    if (ea.isEmpty() || eb.isEmpty()) return false;
    const auto kbd = [](const QString& e) { return e == QLatin1String("keyboard") || e == QLatin1String("mouse"); };
    if (kbd(ea) || kbd(eb)) return kbd(ea) && kbd(eb); // mouse buttons belong to the keyboard player (#62)
    return ea == eb && pa.value(QStringLiteral("guid")) == pb.value(QStringLiteral("guid")) &&
           pa.value(QStringLiteral("port"), QStringLiteral("0")) == pb.value(QStringLiteral("port"), QStringLiteral("0"));
}

/// "<setting>=<binding>" lines from the engine, with the device taken out of each binding.
QMap<QString, QString> ParseLayout(const QString& out) {
    QMap<QString, QString> d;
    for (const auto& line : out.split(QLatin1Char('\n'))) {
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0) d.insert(line.left(eq).trimmed(), ControllerMapper::StripDevice(line.mid(eq + 1).trimmed()));
    }
    return d;
}

// Profiles: [section] then setting=binding lines.
using ProfileStore = QMap<QString, QMap<QString, QString>>;

ProfileStore LoadProfiles(const QString& path) {
    ProfileStore store;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return store;
    QString section;
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.size() > 2 && line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2);
        } else if (const int eq = line.indexOf(QLatin1Char('=')); !section.isEmpty() && eq > 0) {
            store[section].insert(line.left(eq), line.mid(eq + 1));
        }
    }
    return store;
}

bool SaveProfiles(const QString& path, const ProfileStore& store) {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream out(&f);
    for (auto s = store.cbegin(); s != store.cend(); ++s) {
        out << '[' << s.key() << "]\n";
        for (auto k = s.value().cbegin(); k != s.value().cend(); ++k) out << k.key() << '=' << k.value() << '\n';
        out << '\n';
    }
    out.flush();
    return f.commit();
}

struct KeyName {
    int qt;
    int sdl;
    const char* name;
};
const KeyName kKeys[] = {
    {Qt::Key_Return, 40, "Enter"}, {Qt::Key_Enter, 40, "Enter"}, {Qt::Key_Backspace, 42, "Backspace"}, {Qt::Key_Tab, 43, "Tab"},
    {Qt::Key_Space, 44, "Space"}, {Qt::Key_Minus, 45, "-"}, {Qt::Key_Equal, 46, "="}, {Qt::Key_BracketLeft, 47, "["},
    {Qt::Key_BracketRight, 48, "]"}, {Qt::Key_Backslash, 49, "\\"}, {Qt::Key_Semicolon, 51, ";"}, {Qt::Key_Apostrophe, 52, "'"},
    {Qt::Key_QuoteLeft, 53, "`"}, {Qt::Key_Comma, 54, ","}, {Qt::Key_Period, 55, "."}, {Qt::Key_Slash, 56, "/"},
    {Qt::Key_CapsLock, 57, "Caps Lock"}, {Qt::Key_Insert, 73, "Insert"}, {Qt::Key_Home, 74, "Home"}, {Qt::Key_PageUp, 75, "Page Up"},
    {Qt::Key_Delete, 76, "Delete"}, {Qt::Key_End, 77, "End"}, {Qt::Key_PageDown, 78, "Page Down"}, {Qt::Key_Right, 79, "Right"},
    {Qt::Key_Left, 80, "Left"}, {Qt::Key_Down, 81, "Down"}, {Qt::Key_Up, 82, "Up"}, {Qt::Key_Control, 224, "Ctrl"},
    {Qt::Key_Shift, 225, "Shift"}, {Qt::Key_Alt, 226, "Alt"}, {Qt::Key_Meta, 227, "Super"}, {Qt::Key_AltGr, 230, "Right Alt"},
};

} // namespace

int ControllerMapper::SdlScancode(int qt) {
    if (qt >= Qt::Key_A && qt <= Qt::Key_Z) return 4 + (qt - Qt::Key_A);
    if (qt >= Qt::Key_1 && qt <= Qt::Key_9) return 30 + (qt - Qt::Key_1);
    if (qt == Qt::Key_0) return 39;
    if (qt >= Qt::Key_F1 && qt <= Qt::Key_F9) return 58 + (qt - Qt::Key_F1); // F10 = in-game menu, F11 = fullscreen
    if (qt == Qt::Key_F12) return 69;
    for (const KeyName& k : kKeys)
        if (k.qt == qt) return k.sdl;
    return 0;
}

QString ControllerMapper::SdlKeyName(int sdl) {
    if (sdl >= 4 && sdl <= 29) return QString(QLatin1Char(static_cast<char>('A' + sdl - 4)));
    if (sdl >= 30 && sdl <= 38) return QString::number(sdl - 29);
    if (sdl == 39) return QStringLiteral("0");
    if (sdl >= 58 && sdl <= 69) return QStringLiteral("F%1").arg(sdl - 57);
    for (const KeyName& k : kKeys)
        if (k.sdl == sdl) return QString::fromLatin1(k.name);
    if (sdl == 228) return QStringLiteral("Right Ctrl");
    if (sdl == 229) return QStringLiteral("Right Shift");
    return QStringLiteral("Key #%1").arg(sdl);
}

QString ControllerMapper::StripDevice(const QString& binding) {
    if (!StickBinding::Directions(binding).isEmpty()) return StickBinding::MapDirections(binding, StripDevice);
    QStringList kept;
    for (const auto& part : binding.split(QLatin1Char(','), Qt::SkipEmptyParts))
        if (!part.startsWith(QLatin1String("guid:")) && !part.startsWith(QLatin1String("port:"))) kept << part;
    return kept.join(QLatin1Char(','));
}

QString ControllerMapper::BindToDevice(const QString& stored, const QString& dev) {
    if (!StickBinding::Directions(stored).isEmpty())
        return StickBinding::MapDirections(stored, [&dev](const QString& d) { return BindToDevice(d, dev); });
    if (stored.isEmpty() || Engine(stored) != QLatin1String("sdl")) return stored;
    const auto d = Params(dev);
    return stored + QStringLiteral(",guid:%1,port:%2").arg(d.value(QStringLiteral("guid")), d.value(QStringLiteral("port"), QStringLiteral("0")));
}

ControllerMapper::ControllerMapper(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    auto* note = new QLabel(tr("Move a stick or press a button: the controller lights up on the player who has it. Click a player to see its buttons. Each controller keeps its own layout: whichever player gets it "
                               "gets its buttons. To change one, press Change and then the button you want for it. Swap A/B and "
                               "X/Y suits Xbox and PlayStation controllers (the button labelled A then acts as in-game A). Close "
                               "the game before changing anything."));
    note->setWordWrap(true);
    outer->addWidget(note);

    auto* top = new QHBoxLayout;
    for (int i = 0; i < 4; ++i) {
        cards[i] = new PadCard([this, i] { select(i); });
        auto* box = new QVBoxLayout(cards[i]);
        box->setContentsMargins(9, 8, 9, 9);
        auto* title = new QLabel(tr("Player %1").arg(i + 1));
        title->setAlignment(Qt::AlignCenter);
        QFont f = title->font();
        f.setBold(true);
        title->setFont(f);
        pads[i] = new PadView;
        device[i] = new QComboBox;
        device[i]->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); // long names must not widen the page
        device[i]->setMinimumContentsLength(8);
        box->addWidget(title);
        box->addWidget(pads[i], 1);
        box->addWidget(device[i]);
        top->addWidget(cards[i], 1);
        connect(device[i], &QComboBox::activated, this, [this, i](int index) { chooseDevice(i, index); });
    }
    outer->addLayout(top);

    spare = new QWidget;
    auto* spare_box = new QHBoxLayout(spare);
    spare_box->setContentsMargins(0, 0, 0, 0);
    spare_box->addWidget(new QLabel(tr("Nobody has:")));
    spare_row = new QHBoxLayout;
    spare_box->addLayout(spare_row);
    spare_box->addStretch();
    spare->hide();
    outer->addWidget(spare);

    auto* list = new QHBoxLayout;
    auto_assign = new QCheckBox(tr("Give controllers to players automatically when they connect"));
    refresh = new QPushButton(tr("Refresh"));
    list->addWidget(auto_assign);
    list->addStretch();
    list->addWidget(refresh);
    outer->addLayout(list);

    auto* actions = new QHBoxLayout;
    standard = new QPushButton(tr("Standard layout"));
    swap = new QPushButton(tr("Swap A/B and X/Y"));
    whose = new QLabel;
    QFont heading = whose->font();
    heading.setBold(true);
    whose->setFont(heading);
    actions->addWidget(whose);
    actions->addStretch();
    actions->addWidget(standard);
    actions->addWidget(swap);
    outer->addLayout(actions);

    auto* grid_host = new QWidget;
    auto* grid = new QGridLayout(grid_host);
    grid->setHorizontalSpacing(10);
    grid->setColumnMinimumWidth(4, 24);
    int row = 0, col = 0;
    QFont bold;
    bold.setBold(true);
    for (const Input& in : kInputs) {
        // Left: what the player presses (the controller's own name); right: the Switch input it acts as.
        auto* binding = new QLabel;
        binding->setFont(bold);
        binding->setMinimumWidth(130);
        auto* as = new QLabel(tr("→ In-game %1").arg(tr(in.label)));
        as->setMinimumWidth(150);
        auto* change = new QPushButton(tr("Change"));
        auto* clear = new QPushButton(tr("Clear"));
        const QString setting = QString::fromLatin1(in.setting);
        bound[setting] = binding;
        row_buttons.push_back(change);
        row_buttons.push_back(clear);
        grid->addWidget(binding, row, col * 5);
        grid->addWidget(as, row, col * 5 + 1);
        grid->addWidget(change, row, col * 5 + 2);
        grid->addWidget(clear, row, col * 5 + 3);
        connect(change, &QPushButton::clicked, this, [this, setting] { capture(setting); });
        connect(clear, &QPushButton::clicked, this, [this, setting] {
            if (writePlayer(selected, {{setting, QString()}})) rememberProfile(selected);
        });
        if (++col == 2) {
            col = 0;
            ++row;
        }
    }
    outer->addWidget(grid_host);

    auto* shortcuts = new QGroupBox(tr("Shortcuts (every controller)"));
    auto* sgrid = new QGridLayout(shortcuts);
    const QString does[2] = {tr("→ Open the in-game menu (mods and settings)"), tr("→ Close the game")};
    for (int i = 0; i < 2; ++i) {
        shortcut_bound[i] = new QLabel;
        shortcut_bound[i]->setFont(bold);
        shortcut_bound[i]->setMinimumWidth(180);
        auto* change = new QPushButton(tr("Change"));
        auto* clear = new QPushButton(tr("Clear"));
        auto* normal = new QPushButton(tr("Default"));
        sgrid->addWidget(shortcut_bound[i], i, 0);
        sgrid->addWidget(new QLabel(does[i]), i, 1);
        sgrid->addWidget(change, i, 2);
        sgrid->addWidget(clear, i, 3);
        sgrid->addWidget(normal, i, 4);
        for (auto* b : {change, clear, normal}) shortcut_buttons.push_back(b);
        connect(change, &QPushButton::clicked, this, [this, i] { captureShortcut(i); });
        connect(clear, &QPushButton::clicked, this, [this, i] { setShortcut(i, {}, {}); });
        connect(normal, &QPushButton::clicked, this, [this, i] { setShortcut(i, Shortcuts{}.buttons[i], Shortcuts{}.names[i]); });
    }
    auto* snote = new QLabel(tr("One button, or several held together. F10 on the keyboard always opens the menu."));
    snote->setWordWrap(true);
    sgrid->addWidget(snote, 2, 0, 1, 5);
    sgrid->setColumnStretch(5, 1);
    outer->addWidget(shortcuts);

    auto* bottom = new QHBoxLayout;
    status = new QLabel;
    status->setWordWrap(true);
    cancel = new QPushButton(tr("Cancel"));
    cancel->hide();
    bottom->addWidget(status, 1);
    bottom->addWidget(cancel);
    outer->addLayout(bottom);
    outer->addStretch();

    question_timer = new QTimer(this);
    question_timer->setSingleShot(true);
    connect(question_timer, &QTimer::timeout, this, [this] {
        cancelQuestion();
        status->setText(tr("The game engine didn't answer. Press Refresh to try again."));
    });
    changed_timer = new QTimer(this);
    changed_timer->setSingleShot(true);
    changed_timer->setInterval(300); // controllers come in bursts
    connect(changed_timer, &QTimer::timeout, this, [this] { devicesChanged(); });
    renumber_timer = new QTimer(this);
    renumber_timer->setSingleShot(true);
    connect(renumber_timer, &QTimer::timeout, this, [this] {
        if (locked) return;
        if (question || picking) renumber_timer->start(300);
        else if (isVisible()) devicesChanged();
        else stopHelper(); // a fresh one is asked when the tab is opened again
    });

    connect(refresh, &QPushButton::clicked, this, [this] { refreshDevices(); });
    connect(cancel, &QPushButton::clicked, this, [this] { cancelQuestion(); });
    connect(auto_assign, &QCheckBox::toggled, this, [this](bool on) {
        IniFile ini;
        if (locked || !ini.load(config_path)) return;
        ini.setBool(kSection, QStringLiteral("auto_assign_controllers"), on);
        ini.save();
        autoAssign();
    });
    connect(swap, &QPushButton::clicked, this, [this] {
        const int p = selected;
        const Bindings b = playerBindings(p);
        if (writePlayer(p, {{QStringLiteral("button_a"), b.value(QStringLiteral("button_b"))},
                            {QStringLiteral("button_b"), b.value(QStringLiteral("button_a"))},
                            {QStringLiteral("button_x"), b.value(QStringLiteral("button_y"))},
                            {QStringLiteral("button_y"), b.value(QStringLiteral("button_x"))}})) {
            rememberProfile(p);
            status->setText(tr("A/B and X/Y swapped for %1.").arg(device[selected]->currentText()));
        }
    });
    connect(standard, &QPushButton::clicked, this, [this] {
        const QString dev = deviceOf(selected);
        if (dev.isEmpty()) return;
        const QString key = profileKey(dev);
        ProfileStore store = LoadProfiles(profilesPath());
        if (store.remove(key)) SaveProfiles(profilesPath(), store);
        const auto apply = [this, key, dev] {
            Bindings layout;
            for (auto it = defaults[key].cbegin(); it != defaults[key].cend(); ++it) layout.insert(it.key(), BindToDevice(it.value(), dev));
            applyLayout(layout, false);
            status->setText(tr("Standard layout for %1.").arg(device[selected]->currentText()));
        };
        if (defaults.contains(key)) {
            apply();
            return;
        }
        ask({QStringLiteral("--input-capture"), QStringLiteral("defaults"), dev}, 15000, [this, key, apply](const QString& out) {
            const Bindings d = ParseLayout(out);
            if (d.isEmpty()) {
                status->setText(tr("The controller didn't answer (is it still connected?)."));
                return;
            }
            defaults[key] = d;
            apply();
        });
        setBusy(question, tr("Reading the standard layout..."));
    });
    setLocked(false);
}

ControllerMapper::~ControllerMapper() {
    stopHelper();
}

void ControllerMapper::setPaths(const QString& config, const QString& engine, const QString& work_dir, const QProcessEnvironment& env) {
    config_path = config;
    engine_path = engine;
    engine_dir = work_dir;
    engine_env = env;
    devices_loaded = false;
    devices.clear();
    showPlayer();
    if (isVisible()) refreshDevices();
}

void ControllerMapper::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if ((!devices_loaded || !helper) && !busy && !locked) refreshDevices(); // find the controllers as soon as the tab is opened
    live(true); // also tells whether controllers came or went meanwhile
}

void ControllerMapper::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    live(false);
}

void ControllerMapper::live(bool on) {
    if (on == is_live || !helper || !helper_ready || (on && !isVisible())) return;
    is_live = on;
    coming << false; // its answer is empty
    helper->write(on ? "live on\n" : "live off\n");
}

void ControllerMapper::liveLine(const QString& line) {
    if (line == QLatin1String("@changed")) {
        changed_timer->start();
        return;
    }
    QString key;
    PadView::State state;
    if (!PadView::Parse(line, &key, &state)) return;
    seen[key] = state;
    for (int i = 0; i < 4; ++i)
        if (pads[i]->shows() == PadView::Shows::Pad && pad_keys[i] == key) pads[i]->setState(state);
    if (PadView* view = spare_pads.value(key)) view->setState(state);
}

void ControllerMapper::devicesChanged() {
    if (locked || !isVisible()) return;
    if (question || picking) { // a button is being asked for: after that
        changed_timer->start();
        return;
    }
    // Identical controllers are numbered in a fixed order when the engine starts, as the game will number them. A fresh engine
    // process gives those numbers; not again and again when controllers are still arriving after its start (see refreshDevices).
    late = helper && helper_age.elapsed() <= 5000;
    if (!late) stopHelper();
    refreshDevices();
}

void ControllerMapper::select(int p) {
    if (busy || p == selected) return;
    selected = p;
    showPlayer();
}

void ControllerMapper::showCards(const IniFile& ini) {
    QStringList held;
    for (int p = 0; p < 4; ++p) {
        cards[p]->setSelected(p == selected);
        const QString dev = deviceOf(ini, p);
        // The combo: nobody, keyboard, the controllers found, and this player's controller if it isn't plugged in.
        QList<Device> list{{tr("Nobody (not playing)"), QString(), true}, {tr("Keyboard"), QStringLiteral("engine:keyboard"), true}};
        for (const Device& d : devices) list << d;
        int now = dev.isEmpty() ? 0 : -1;
        for (int i = 1; i < list.size() && now < 0; ++i)
            if (SameDevice(list[i].param, dev)) now = i;
        if (now < 0) {
            const QString name = LoadProfiles(profilesPath()).value(profileKey(dev)).value(QStringLiteral("name"), tr("Controller"));
            list << Device{devices_loaded ? tr("%1 (not connected)").arg(name) : name, dev, false};
            now = static_cast<int>(list.size()) - 1;
        }
        {
            const QSignalBlocker b(device[p]);
            device[p]->clear();
            for (const Device& d : list) device[p]->addItem(d.label);
            device[p]->setCurrentIndex(now);
            device[p]->setToolTip(list[now].label);
        }
        combo_devices[p] = list;
        const QString key = LiveKey(dev);
        const bool pad = !dev.isEmpty() && Engine(dev) != QLatin1String("keyboard");
        if (pad_keys[p] != key) pads[p]->display(PadView::Shows::Nothing); // not the old one's buttons
        pad_keys[p] = key;
        pads[p]->display(dev.isEmpty() ? PadView::Shows::Nothing : !pad ? PadView::Shows::Keyboard
                      : list[now].present && !locked ? PadView::Shows::Pad : PadView::Shows::Missing);
        if (pads[p]->shows() == PadView::Shows::Pad && seen.contains(key)) pads[p]->setState(seen[key]);
        if (pad) held << key;
    }
    QStringList free;
    for (const Device& d : devices)
        if (!held.contains(LiveKey(d.param))) free << LiveKey(d.param);
    for (auto it = spare_pads.begin(); it != spare_pads.end();) {
        if (free.contains(it.key())) {
            ++it;
            continue;
        }
        it.value()->parentWidget()->deleteLater();
        it = spare_pads.erase(it);
    }
    for (const Device& d : devices) {
        const QString key = LiveKey(d.param);
        if (!free.contains(key) || spare_pads.contains(key)) continue;
        auto* host = new QWidget;
        auto* box = new QVBoxLayout(host);
        box->setContentsMargins(0, 0, 0, 0);
        box->setSpacing(2);
        auto* view = new PadView;
        view->display(PadView::Shows::Pad);
        if (seen.contains(key)) view->setState(seen[key]);
        auto* name = new QLabel(d.label);
        name->setAlignment(Qt::AlignCenter);
        box->addWidget(view);
        box->addWidget(name);
        spare_row->addWidget(host);
        spare_pads.insert(key, view);
    }
    spare->setVisible(!spare_pads.isEmpty() && !locked);
}

QString ControllerMapper::profilesPath() const {
    return QFileInfo(config_path).dir().filePath(QStringLiteral("controller_profiles.ini"));
}

QString ControllerMapper::profileKey(const QString& dev) const {
    const QString engine = Engine(dev);
    if (engine == QLatin1String("keyboard")) return QStringLiteral("keyboard");
    if (engine == QLatin1String("sdl")) return QStringLiteral("sdl:") + Params(dev).value(QStringLiteral("guid"));
    return {};
}

IniFile ControllerMapper::config() const {
    IniFile ini;
    ini.load(config_path);
    return ini;
}

ControllerMapper::Bindings ControllerMapper::playerBindings(int p) const {
    return playerBindings(config(), p);
}

ControllerMapper::Bindings ControllerMapper::playerBindings(const IniFile& ini, int p) {
    Bindings out;
    if (!ini.isLoaded()) return out;
    for (const char* s : kButtons) out.insert(QString::fromLatin1(s), ini.value(kSection, QStringLiteral("player_%1_%2").arg(p).arg(QLatin1String(s))));
    for (const char* s : kSticks) out.insert(QString::fromLatin1(s), ini.value(kSection, QStringLiteral("player_%1_%2").arg(p).arg(QLatin1String(s))));
    return out;
}

QString ControllerMapper::deviceOf(int p) const {
    return deviceOf(config(), p);
}

QString ControllerMapper::deviceOf(const IniFile& ini, int p) {
    if (!ini.isLoaded()) return {};
    if (!ini.boolValue(kSection, QStringLiteral("player_%1_connected").arg(p), p == 0)) return {};
    const auto a = Params(ini.value(kSection, QStringLiteral("player_%1_button_a").arg(p)));
    const QString engine = a.value(QStringLiteral("engine"));
    if (engine == QLatin1String("sdl"))
        return QStringLiteral("engine:sdl,guid:%1,port:%2").arg(a.value(QStringLiteral("guid")), a.value(QStringLiteral("port"), QStringLiteral("0")));
    if (engine.isEmpty() || engine == QLatin1String("keyboard") || engine == QLatin1String("mouse")) return QStringLiteral("engine:keyboard");
    return QStringLiteral("engine:") + engine;
}

bool ControllerMapper::writePlayer(int p, const Bindings& values, const QString& connected) {
    if (locked) return false;
    IniFile ini;
    if (!ini.load(config_path)) {
        status->setText(tr("Start the game once so it creates its config, then map the controls."));
        return false;
    }
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        ini.setValue(kSection, QStringLiteral("player_%1_%2").arg(p).arg(it.key()), QLatin1Char('"') + it.value() + QLatin1Char('"'));
    if (!connected.isEmpty()) ini.setValue(kSection, QStringLiteral("player_%1_connected").arg(p), connected);
    if (!ini.save()) {
        status->setText(tr("Could not write %1").arg(QDir::toNativeSeparators(config_path)));
        return false;
    }
    showPlayer();
    return true;
}

void ControllerMapper::rememberProfile(int p) {
    const QString dev = deviceOf(p);
    const QString key = profileKey(dev);
    if (key.isEmpty()) return;
    ProfileStore store = LoadProfiles(profilesPath());
    auto& profile = store[key];
    if (key == QLatin1String("keyboard")) profile.insert(QStringLiteral("name"), tr("Keyboard"));
    for (const Device& d : devices)
        if (SameDevice(d.param, dev)) profile.insert(QStringLiteral("name"), d.label);
    const Bindings b = playerBindings(p);
    for (auto it = b.cbegin(); it != b.cend(); ++it) profile.insert(it.key(), StripDevice(it.value()));
    SaveProfiles(profilesPath(), store);
}

ControllerMapper::Bindings ControllerMapper::bindLayout(const Bindings& source, const QString& dev) {
    Bindings layout;
    for (const char* s : kButtons) layout.insert(QString::fromLatin1(s), BindToDevice(source.value(QString::fromLatin1(s)), dev));
    for (const char* s : kSticks) layout.insert(QString::fromLatin1(s), BindToDevice(source.value(QString::fromLatin1(s)), dev));
    return layout;
}

void ControllerMapper::applyLayout(const Bindings& layout, bool remember) {
    const int p = selected;
    if (writePlayer(p, layout, QStringLiteral("true")) && remember) rememberProfile(p);
}

namespace {
QString MouseButtonName(int b) {
    switch (b) {
    case 0: return ControllerMapper::tr("Left mouse button");
    case 1: return ControllerMapper::tr("Right mouse button");
    case 2: return ControllerMapper::tr("Middle mouse button");
    case 3: return ControllerMapper::tr("Mouse back button");
    case 4: return ControllerMapper::tr("Mouse forward button");
    case 5: return ControllerMapper::tr("Mouse extra button 1");
    case 6: return ControllerMapper::tr("Mouse extra button 2");
    default: return ControllerMapper::tr("Mouse button %1").arg(b + 1);
    }
}
} // namespace

QString ControllerMapper::describe(const QString& binding, const QString& dev) const {
    if (binding.isEmpty()) return tr("(nothing)");
    const auto p = Params(binding);
    const QString engine = p.value(QStringLiteral("engine"));
    if (engine == QLatin1String("keyboard")) return SdlKeyName(p.value(QStringLiteral("code")).toInt());
    if (engine == QLatin1String("mouse")) return MouseButtonName(p.value(QStringLiteral("button")).toInt());
    if (engine == QLatin1String("analog_from_button")) { // the four directions (up, down, left, right), e.g. "W S A D"
        QStringList parts;
        for (const QString& d : StickBinding::Directions(binding)) parts << describe(d, dev);
        return parts.join(QLatin1Char(' '));
    }
    const QString key = profileKey(dev);
    if (p.contains(QStringLiteral("axis_x"))) {
        const auto d = defaults.value(key);
        for (const char* stick : kSticks) {
            const auto s = Params(d.value(QString::fromLatin1(stick)));
            if (!s.isEmpty() && s.value(QStringLiteral("axis_x")) == p.value(QStringLiteral("axis_x")) &&
                s.value(QStringLiteral("axis_y")) == p.value(QStringLiteral("axis_y")))
                return QLatin1String(stick) == QLatin1String("lstick") ? tr("Left stick") : tr("Right stick");
        }
        return tr("Stick (axes %1/%2)").arg(p.value(QStringLiteral("axis_x")), p.value(QStringLiteral("axis_y")));
    }
    for (const auto& [param, name] : names.value(key)) {
        const auto c = Params(param);
        const auto same = [&](const char* k) { return p.value(QLatin1String(k)) == c.value(QLatin1String(k)); };
        if (p.contains(QStringLiteral("button")) && c.contains(QStringLiteral("button")) && same("button")) return name;
        if (p.contains(QStringLiteral("hat")) && c.contains(QStringLiteral("hat")) && same("hat") && same("direction")) return name;
        if (p.contains(QStringLiteral("axis")) && c.contains(QStringLiteral("axis")) && same("axis") &&
            p.value(QStringLiteral("invert"), QStringLiteral("+")) == c.value(QStringLiteral("invert"), QStringLiteral("+")))
            return name;
    }
    if (p.contains(QStringLiteral("hat"))) return tr("D-pad %1").arg(p.value(QStringLiteral("direction")));
    if (p.contains(QStringLiteral("axis"))) return tr("Axis %1").arg(p.value(QStringLiteral("axis")));
    if (p.contains(QStringLiteral("button"))) return tr("Button %1").arg(p.value(QStringLiteral("button")));
    return engine;
}

void ControllerMapper::showPlayer() {
    const int p = selected;
    const IniFile ini = config(); // read once for the whole page
    const QString dev = deviceOf(ini, p);
    {
        const QSignalBlocker b(auto_assign);
        auto_assign->setChecked(ini.isLoaded() && ini.boolValue(kSection, QStringLiteral("auto_assign_controllers"), true));
    }
    showCards(ini);
    whose->setText(tr("Buttons of Player %1").arg(p + 1));
    const auto shown = combo_devices[p].value(device[p]->currentIndex());
    const Bindings b = playerBindings(ini, p);
    for (const Input& in : kInputs) {
        const QString setting = QString::fromLatin1(in.setting);
        bound[setting]->setText(dev.isEmpty() ? QStringLiteral("-") : describe(b.value(setting), dev));
    }
    const bool usable = !locked && !busy && !dev.isEmpty();
    if (!usable) parkFocus();
    for (auto* button : row_buttons) button->setEnabled(usable);
    for (auto* button : shortcut_buttons) button->setEnabled(!locked && !busy);
    showShortcuts();
    standard->setEnabled(usable);
    swap->setEnabled(usable && Engine(dev) != QLatin1String("keyboard"));
    restoreFocus();
    // The names of this controller's inputs ("LB", "Cross") and its standard layout, once per session.
    if (Engine(dev) == QLatin1String("sdl") && !names.contains(profileKey(dev)) && !busy && !question && shown.present)
        loadNames(dev, [this] { showPlayer(); });
}

void ControllerMapper::loadNames(const QString& dev, std::function<void()> then) {
    const QString key = profileKey(dev);
    names[key]; // asked once, even if it fails
    ask({QStringLiteral("--input-capture"), QStringLiteral("names"), dev}, 10000, [this, key, dev, then](const QString& out) {
        QList<QPair<QString, QString>> list;
        for (const auto& line : out.split(QLatin1Char('\n'))) {
            const int tab = line.indexOf(QLatin1Char('\t'));
            if (tab > 0) list << qMakePair(line.left(tab), line.mid(tab + 1).trimmed());
        }
        names[key] = list;
        if (defaults.contains(key)) {
            then();
            return;
        }
        // The standard layout too: it names the sticks and is what "Standard layout" restores.
        QTimer::singleShot(0, this, [this, key, dev, then] {
            ask({QStringLiteral("--input-capture"), QStringLiteral("defaults"), dev}, 10000, [this, key, then](const QString& out2) {
                const Bindings d = ParseLayout(out2);
                if (!d.isEmpty()) defaults[key] = d;
                then();
            });
        });
    });
}

bool ControllerMapper::startHelper() {
    if (helper) return true;
    if (engine_path.isEmpty() || !QFileInfo::exists(engine_path)) {
        status->setText(tr("The game engine isn't set up yet (Setup page)."));
        return false;
    }
    helper = new QProcess(this);
    helper_ready = false;
    helper_buffer.clear();
    answer_lines.clear();
    coming.clear();
    seen.clear();
    is_live = false;
    helper_age.start();
    helper->setProcessEnvironment(engine_env);
    helper->setWorkingDirectory(engine_dir);
    connect(helper, &QProcess::readyReadStandardOutput, this, [this] { helperOutput(); });
    connect(helper, &QProcess::finished, this, [this] {
        // Gone (killed, or crashed): a question that was out gets an empty answer.
        helper->deleteLater();
        helper = nullptr;
        helper_ready = false;
        is_live = false;
        pending_line.clear();
        if (question) {
            question = false;
            question_timer->stop();
            auto done = std::move(question_done);
            question_done = nullptr;
            setBusy(false);
            if (done) done(QString());
        }
    });
    helper->start(engine_path, {QStringLiteral("--input-capture"), QStringLiteral("serve")});
    if (!helper->waitForStarted(5000)) {
        helper->deleteLater();
        helper = nullptr;
        status->setText(tr("Could not start the game engine to ask about controllers."));
        return false;
    }
    return true;
}

void ControllerMapper::stopHelper() {
    if (!helper) return;
    renumber_timer->stop();
    question_done = nullptr;
    helper->disconnect();
    helper->closeWriteChannel();
    if (!helper->waitForFinished(500)) {
        helper->kill();
        helper->waitForFinished(1000);
    }
    delete helper;
    helper = nullptr;
    helper_ready = false;
    is_live = false;
    question = false;
    pending_line.clear();
}

void ControllerMapper::helperOutput() {
    helper_buffer += helper->readAllStandardOutput();
    for (;;) {
        // Lines: "@..." is live state, anything else belongs to an answer, which ends with a line ".". Windows may send "\r\n".
        const qsizetype end = helper_buffer.indexOf('\n');
        if (end < 0) return;
        const QString line = QString::fromUtf8(helper_buffer.left(end)).trimmed();
        helper_buffer.remove(0, end + 1);
        if (line.startsWith(QLatin1Char('@'))) {
            liveLine(line);
            continue;
        }
        if (line != QLatin1String(".")) {
            answer_lines << line;
            continue;
        }
        const QString answer = answer_lines.join(QLatin1Char('\n'));
        answer_lines.clear();
        if (!helper_ready) { // the first answer is the helper's "ready"
            helper_ready = true;
            if (!pending_line.isEmpty()) {
                coming << true;
                helper->write(pending_line.toUtf8());
            }
            pending_line.clear();
            continue;
        }
        if (coming.isEmpty() || !coming.takeFirst() || !question) continue; // the end of a cancelled question, or of "live"
        question = false;
        question_timer->stop();
        auto done = std::move(question_done);
        question_done = nullptr;
        setBusy(false);
        if (done) done(answer);
    }
}

bool ControllerMapper::ask(QStringList args, int timeout_ms, std::function<void(const QString&)> done) {
    if (question || locked) return false;
    if (!args.isEmpty() && args.first() == QLatin1String("--input-capture")) args.removeFirst();
    if (!startHelper()) return false;
    question = true;
    question_done = std::move(done);
    const QString line = args.join(QLatin1Char(' ')) + QLatin1Char('\n');
    if (helper_ready) {
        coming << true;
        helper->write(line.toUtf8());
    } else {
        pending_line = line;
    }
    question_timer->start(timeout_ms);
    return true;
}

void ControllerMapper::cancelQuestion() {
    if (!question) return;
    question_done = nullptr; // the answer is dropped
    question = false;
    question_timer->stop();
    if (helper && helper_ready) {
        helper->write("cancel\n");
        coming.fill(false);
    } else {
        pending_line.clear();
    }
    setBusy(false);
}

// Qt hands the focus of a control that is switched off or hidden to the next one, and the scroll area jumps to it: to the bottom of
// the page each time a controller came. The page itself keeps the focus meanwhile.
void ControllerMapper::parkFocus() {
    QWidget* w = window()->focusWidget();
    if (!w || w == this || !isAncestorOf(w)) return;
    parked = w;
    setFocus(Qt::OtherFocusReason);
}

void ControllerMapper::restoreFocus() {
    if (!parked || !parked->isEnabled() || !parked->isVisible()) return;
    if (window()->focusWidget() == this) parked->setFocus(Qt::OtherFocusReason);
    parked.clear();
}

void ControllerMapper::setBusy(bool b, const QString& text) {
    parkFocus();
    busy = b;
    cancel->setVisible(b);
    if (!text.isEmpty()) status->setText(text);
    for (auto* d : device) d->setEnabled(!b && !locked);
    refresh->setEnabled(!b && !locked);
    auto_assign->setEnabled(!b && !locked);
    if (!b) {
        showPlayer();
    } else {
        for (auto* button : row_buttons) button->setEnabled(false);
        for (auto* button : shortcut_buttons) button->setEnabled(false);
        standard->setEnabled(false);
        swap->setEnabled(false);
    }
    restoreFocus();
}

void ControllerMapper::refreshDevices() {
    if (question) return;
    ask({QStringLiteral("--input-capture"), QStringLiteral("devices")}, 10000, [this](const QString& out) {
        if (!out.contains(QLatin1String("engine:"))) { // the helper went away: that is not "no controllers"
            status->setText(tr("The game engine didn't answer. Press Refresh to try again."));
            return;
        }
        devices.clear();
        QMap<QString, int> same;
        for (const auto& line : out.split(QLatin1Char('\n'))) {
            const auto p = Params(line.trimmed());
            if (p.value(QStringLiteral("engine")) != QLatin1String("sdl")) continue; // controllers (the keyboard is always listed)
            const QString port = p.value(QStringLiteral("port"), QStringLiteral("0"));
            QString name = p.value(QStringLiteral("display"), tr("Controller"));
            if (name.endsWith(QLatin1Char(' ') + port)) name.chop(port.size() + 1); // "Xbox One Controller 0": identical ones are numbered below
            ++same[name];
            devices << Device{name, QStringLiteral("engine:sdl,guid:%1,port:%2").arg(p.value(QStringLiteral("guid")), port), true,
                              p.value(QStringLiteral("layout")) != QLatin1String("0")};
        }
        QMap<QString, int> number;
        for (Device& d : devices)
            if (const QString name = d.label; same.value(name) > 1) d.label = QStringLiteral("%1 #%2").arg(name).arg(++number[name]);
        devices_loaded = true;
        status->setText(devices.isEmpty() ? tr("No controller found (is it connected and switched on?).")
                                          : tr("%n controller(s) found.", nullptr, static_cast<int>(devices.size())));
        if (late) {
            // Identical controllers that came after the helper's start have their numbers by arrival: once more with a fresh helper.
            late = false;
            QStringList keys, guids;
            for (const Device& d : devices) {
                keys << LiveKey(d.param);
                guids << Params(d.param).value(QStringLiteral("guid"));
            }
            keys.sort();
            if (guids.removeDuplicates() > 0 && keys != renumbered) {
                renumbered = keys;
                renumber_timer->start(static_cast<int>(std::max<qint64>(1, 5100 - helper_age.elapsed())));
            }
        }
        autoAssign();
        showPlayer();
        live(true);
    });
    setBusy(question, tr("Looking for controllers..."));
}

void ControllerMapper::chooseDevice(int p, int index) {
    if (index < 0 || index >= combo_devices[p].size() || locked) return;
    selected = p;
    const Device chosen = combo_devices[p][index];
    const QString old_dev = deviceOf(p);
    if (SameDevice(chosen.param, old_dev) || (chosen.param.isEmpty() && old_dev.isEmpty())) {
        showPlayer();
        return;
    }
    // A choice made here must last: with the automatic way on, the game would hand the controllers out again in its own order.
    if (auto_assign->isChecked()) auto_assign->setChecked(false);
    if (chosen.param.isEmpty()) {
        writePlayer(p, {}, QStringLiteral("false"));
        status->setText(tr("Player %1 isn't playing.").arg(p + 1));
        return;
    }
    const QString key = profileKey(chosen.param);
    const auto give = [this, p, chosen, key, old_dev] {
        // A player that had this controller takes this player's old device (players can share the keyboard).
        if (Engine(chosen.param) == QLatin1String("sdl")) {
            const Bindings mine = playerBindings(p);
            for (int q = 0; q < 4; ++q) {
                if (q == p || !SameDevice(deviceOf(q), chosen.param)) continue;
                writePlayer(q, mine, old_dev.isEmpty() ? QStringLiteral("false") : QStringLiteral("true"));
            }
        }
        const auto profiles = LoadProfiles(profilesPath());
        const bool saved = profiles.contains(key);
        applyLayout(bindLayout(saved ? profiles.value(key) : defaults.value(key), chosen.param), false);
        status->setText(tr("Player %1 plays on %2%3.").arg(p + 1).arg(chosen.label, saved ? tr(" with its saved layout") : QString()));
    };
    if (LoadProfiles(profilesPath()).contains(key) || defaults.contains(key)) {
        give();
        return;
    }
    ask({QStringLiteral("--input-capture"), QStringLiteral("defaults"), chosen.param}, 10000, [this, key, give](const QString& out) {
        const Bindings d = ParseLayout(out);
        if (d.isEmpty()) {
            status->setText(tr("The controller didn't answer (is it still connected?)."));
            return;
        }
        defaults[key] = d;
        give();
    });
    setBusy(question, tr("Reading the controller's layout..."));
}

namespace {
/// "Press the button for In-game X": closes on the first press (a key is caught here; a controller press arrives from the engine
/// helper and calls accept()), or on Cancel / Escape.
class PressDialog : public QDialog {
public:
    PressDialog(QWidget* parent, const QString& text, bool keys) : QDialog(parent), want_keys(keys) {
        setWindowTitle(tr("Change button"));
        auto* l = new QVBoxLayout(this);
        auto* label = new QLabel(text);
        QFont f = label->font();
        f.setPointSizeF(f.pointSizeF() * 1.3);
        label->setFont(f);
        label->setAlignment(Qt::AlignCenter);
        label->setMinimumWidth(380);
        l->addWidget(label);
        auto* cancel = new QPushButton(tr("Cancel"));
        cancel->setAutoDefault(false);
        cancel->setFocusPolicy(Qt::NoFocus); // Space/Enter are keys to bind, not a click
        l->addWidget(cancel, 0, Qt::AlignCenter);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    }
    int key = 0;
    int mouse_button = -1; ///< a mouse button was clicked instead of a key

protected:
    // Takes the keyboard as soon as it opens, wherever the mouse is (focus-follows-mouse desktops otherwise leave it unfocused).
    void showEvent(QShowEvent* e) override {
        QDialog::showEvent(e);
        raise();
        activateWindow();
        setFocus(Qt::OtherFocusReason);
        grabKeyboard();
    }
    void done(int r) override {
        releaseKeyboard();
        QDialog::done(r);
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Escape) {
            reject();
            return;
        }
        if (want_keys && !e->isAutoRepeat()) {
            key = e->key();
            accept();
        }
    }
    // A mouse button (keyboard players): clicked anywhere in this window except on Cancel. The engine numbers them like SDL:
    // 0 left, 1 right, 2 middle (wheel), 3 back, 4 forward, 5/6 the extra buttons of gaming mice (#62).
    void mousePressEvent(QMouseEvent* e) override {
        if (!want_keys) return QDialog::mousePressEvent(e);
        switch (e->button()) {
        case Qt::LeftButton: mouse_button = 0; break;
        case Qt::RightButton: mouse_button = 1; break;
        case Qt::MiddleButton: mouse_button = 2; break;
        case Qt::BackButton: mouse_button = 3; break;
        case Qt::ForwardButton: mouse_button = 4; break;
        case Qt::TaskButton: mouse_button = 5; break;
        case Qt::ExtraButton4: mouse_button = 6; break;
        default: return;
        }
        accept();
    }

private:
    bool want_keys;
};
} // namespace

std::optional<QPair<QString, QString>> ControllerMapper::pressOne(const QString& dev, const QString& what) {
    if (Engine(dev) == QLatin1String("keyboard")) {
        PressDialog dialog(this, tr("Press the key for in-game %1\n(or click a mouse button here)").arg(what), true);
        if (dialog.exec() != QDialog::Accepted) return std::nullopt;
        if (dialog.mouse_button >= 0)
            return QPair{QStringLiteral("engine:mouse,button:%1,port:0,pad:0").arg(dialog.mouse_button), MouseButtonName(dialog.mouse_button)};
        if (!dialog.key) return std::nullopt;
        const int code = SdlScancode(dialog.key);
        if (!code) {
            status->setText(tr("That key can't be used (F10 and F11 are the game's menu and fullscreen keys)."));
            return std::nullopt;
        }
        return QPair{QStringLiteral("engine:keyboard,code:%1,toggle:0").arg(code), SdlKeyName(code)};
    }
    return askController(QStringLiteral("button"), dev, tr("Press the button for in-game %1 on the controller").arg(what));
}

std::optional<QPair<QString, QString>> ControllerMapper::askController(const QString& mode, const QString& dev, const QString& prompt) {
    PressDialog dialog(this, prompt, false);
    QString answer;
    bool answered = false;
    const bool asked = ask({mode, QStringLiteral("3600"), dev}, 3600 * 1000, [&](const QString& out) {
        answer = out;
        answered = true;
        dialog.accept();
    });
    if (!asked) return std::nullopt; // another question is out, or the helper could not start (status says why)
    if (dialog.exec() != QDialog::Accepted || !answered) {
        cancelQuestion(); // also drops the callback, which refers to this stack frame
        return std::nullopt;
    }
    const int tab = answer.indexOf(QLatin1Char('\t'));
    const QString binding = tab > 0 ? answer.left(tab) : answer;
    if (binding.isEmpty()) {
        status->setText(tr("The controller didn't answer: nothing changed."));
        return std::nullopt;
    }
    return QPair{binding, tab > 0 ? answer.mid(tab + 1).trimmed() : binding};
}

void ControllerMapper::capture(const QString& setting) {
    const Input* in = nullptr;
    for (const Input& i : kInputs)
        if (setting == QLatin1String(i.setting)) in = &i;
    const int p = selected;
    const QString dev = deviceOf(p);
    if (!in || dev.isEmpty() || locked || busy) return;
    if (in->stick) return captureStick(setting, tr(in->label));
    const QString label = tr(in->label);
    const auto got = pressOne(dev, label);
    if (got && writePlayer(p, {{setting, got->first}})) {
        rememberProfile(p);
        status->setText(tr("%1 now does in-game %2.").arg(got->second, label));
    }
}

// A stick: each direction picked on its own (any key, button or trigger), or a real joystick found by moving it.
void ControllerMapper::captureStick(const QString& setting, const QString& label) {
    const int p = selected;
    const QString dev = deviceOf(p);
    const bool keyboard = Engine(dev) == QLatin1String("keyboard");
    const QString old = playerBindings(p).value(setting);
    QStringList four = StickBinding::Directions(old);
    if (four.size() != 4) four = {QString(), QString(), QString(), QString()};

    picking = true; // the controllers stay as they are while this window is open
    const auto picked = qScopeGuard([this] { picking = false; });
    QDialog dialog(this);
    dialog.setWindowTitle(label);
    auto* lay = new QVBoxLayout(&dialog);
    auto* now = new QLabel(tr("Now: %1").arg(describe(old, dev)));
    lay->addWidget(now);
    auto* note = new QLabel; // why a pick did not take (the tab's own status line is behind this window)
    note->setWordWrap(true);
    const auto noted = [&](auto&& pick) {
        const QString before = status->text();
        auto got = pick();
        if (!got && status->text() != before) note->setText(status->text());
        if (got) note->clear();
        return got;
    };
    if (!keyboard) {
        auto* joystick = new QPushButton(tr("Use a joystick"));
        joystick->setToolTip(tr("Move the joystick you want a bit: it is found by its movement."));
        lay->addWidget(joystick);
        connect(joystick, &QPushButton::clicked, &dialog, [&] {
            const auto got = noted([&] { return askController(QStringLiteral("stick"), dev, tr("Move the joystick for in-game %1 a bit").arg(label)); });
            if (!got) return;
            if (writePlayer(p, {{setting, got->first}})) {
                rememberProfile(p);
                status->setText(tr("%1 now does in-game %2.").arg(got->second, label));
            }
            dialog.done(QDialog::Rejected); // saved already: nothing more to apply
        });
        lay->addWidget(new QLabel(tr("Or pick each direction:")));
    }
    const char* const names[4] = {QT_TR_NOOP("Up"), QT_TR_NOOP("Down"), QT_TR_NOOP("Left"), QT_TR_NOOP("Right")};
    auto* grid = new QGridLayout;
    QLabel* shown[4];
    QPushButton* save = nullptr;
    const auto refresh = [&] {
        for (int i = 0; i < 4; ++i) shown[i]->setText(four[i].isEmpty() ? tr("(not set)") : describe(four[i], dev));
        if (save) save->setEnabled(!four.contains(QString()));
    };
    for (int i = 0; i < 4; ++i) {
        grid->addWidget(new QLabel(tr(names[i])), i, 0);
        shown[i] = new QLabel;
        QFont bold = shown[i]->font();
        bold.setBold(true);
        shown[i]->setFont(bold);
        shown[i]->setMinimumWidth(140);
        grid->addWidget(shown[i], i, 1);
        auto* change = new QPushButton(tr("Change"));
        grid->addWidget(change, i, 2);
        connect(change, &QPushButton::clicked, &dialog, [&, i] {
            const auto got = noted([&] { return pressOne(dev, QStringLiteral("%1 %2").arg(label, tr(names[i]).toLower())); });
            if (!got) return;
            for (int j = 0; j < 4; ++j)
                if (j != i && four[j] == got->first) four[j].clear(); // one input, one direction
            four[i] = got->first;
            refresh();
        });
    }
    lay->addLayout(grid);
    lay->addWidget(note);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* cancel_button = new QPushButton(tr("Cancel"));
    save = new QPushButton(tr("Save"));
    save->setDefault(true);
    buttons->addWidget(cancel_button);
    buttons->addWidget(save);
    lay->addLayout(buttons);
    connect(cancel_button, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(save, &QPushButton::clicked, &dialog, &QDialog::accept);
    refresh();
    if (dialog.exec() != QDialog::Accepted) return;
    const QString spec = StickBinding::FromDirections(four, old);
    if (!spec.isEmpty() && writePlayer(p, {{setting, spec}})) {
        rememberProfile(p);
        status->setText(tr("in-game %1 is now %2.").arg(label, describe(spec, dev)));
    }
}

QString ControllerMapper::shortcutsPath() const {
    return QFileInfo(config_path).dir().filePath(QStringLiteral("shortcuts.ini"));
}

ControllerMapper::Shortcuts ControllerMapper::LoadShortcuts(const QString& path) {
    Shortcuts s;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return s;
    for (const QString& line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        const int eq = t.indexOf(QLatin1Char('='));
        const QString key = t.left(eq), value = t.mid(eq + 1);
        if (eq < 0) continue;
        if (key == QLatin1String("menu")) s.buttons[0] = value;
        else if (key == QLatin1String("menu_name")) s.names[0] = value;
        else if (key == QLatin1String("quit")) s.buttons[1] = value;
        else if (key == QLatin1String("quit_name")) s.names[1] = value;
    }
    return s;
}

bool ControllerMapper::SaveShortcuts(const QString& path, const Shortcuts& s) {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    f.write(QStringLiteral("menu=%1\nmenu_name=%2\nquit=%3\nquit_name=%4\n").arg(s.buttons[0], s.names[0], s.buttons[1], s.names[1]).toUtf8());
    return f.commit();
}

bool ControllerMapper::ShortcutsClash(const QString& a, const QString& b) {
    const auto la = a.split(QLatin1Char('+'), Qt::SkipEmptyParts), lb = b.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (la.isEmpty() || lb.isEmpty()) return false;
    const auto in = [](const QStringList& x, const QStringList& y) {
        return std::all_of(x.begin(), x.end(), [&](const QString& e) { return y.contains(e); });
    };
    return in(la, lb) || in(lb, la);
}

void ControllerMapper::showShortcuts() {
    const Shortcuts s = LoadShortcuts(shortcutsPath());
    for (int i = 0; i < 2; ++i) shortcut_bound[i]->setText(s.buttons[i].isEmpty() ? tr("(nothing)") : s.names[i].isEmpty() ? s.buttons[i] : s.names[i]);
}

void ControllerMapper::setShortcut(int which, const QString& buttons, const QString& names) {
    if (locked) return;
    Shortcuts s = LoadShortcuts(shortcutsPath());
    if (ShortcutsClash(buttons, s.buttons[1 - which])) {
        status->setText(tr("That overlaps the other shortcut: nothing changed."));
        return;
    }
    s.buttons[which] = buttons;
    s.names[which] = names;
    QDir().mkpath(QFileInfo(shortcutsPath()).absolutePath());
    if (!SaveShortcuts(shortcutsPath(), s)) {
        status->setText(tr("Could not write %1").arg(QDir::toNativeSeparators(shortcutsPath())));
        return;
    }
    showShortcuts();
    if (buttons.isEmpty()) status->setText(which == 0 ? tr("No controller button opens the in-game menu now (F10 still does).") : tr("No controller button closes the game now."));
    else status->setText(which == 0 ? tr("%1 now opens the in-game menu.").arg(names) : tr("%1 now closes the game.").arg(names));
}

void ControllerMapper::captureShortcut(int which) {
    if (locked || busy) return;
    PressDialog dialog(this, which == 0 ? tr("Press a controller button for the in-game menu, or hold several,\nthen let go")
                                        : tr("Press a controller button for closing the game, or hold several,\nthen let go"), false);
    QString answer;
    bool answered = false;
    const bool asked = ask({QStringLiteral("shortcut"), QStringLiteral("3600")}, 3600 * 1000, [&](const QString& out) {
        answer = out;
        answered = true;
        dialog.accept();
    });
    if (!asked) return; // another question is out, or the helper could not start (status says why)
    if (dialog.exec() != QDialog::Accepted || !answered) {
        cancelQuestion(); // also drops the callback, which refers to this stack frame
        return;
    }
    const int tab = answer.indexOf(QLatin1Char('\t'));
    if (tab <= 0) {
        status->setText(tr("The controller didn't answer: the shortcut is unchanged."));
        return;
    }
    setShortcut(which, answer.left(tab), answer.mid(tab + 1).trimmed());
}

void ControllerMapper::autoAssign() {
    // What the game does when it starts (SuyuCmd::AssignInOrder in the engine): controllers fill Player 1, 2, 3, 4 in order, the
    // players after the last one lose theirs, and Player 1 without any has the keyboard.
    if (locked || !devices_loaded || !auto_assign->isChecked()) return;
    if (picking) { // after the stick window
        QTimer::singleShot(300, this, [this] { autoAssign(); });
        return;
    }
    QList<Device> usable;
    for (const Device& d : devices)
        if (d.layout) usable << d;
    const auto profiles = LoadProfiles(profilesPath());
    for (int p = 0; p < 4; ++p) {
        const QString now = deviceOf(p);
        const bool pad = p < usable.size();
        if (!pad && Engine(now) != QLatin1String("sdl") && (p > 0 || !now.isEmpty())) continue; // the keyboard, or nobody
        if (!pad && p > 0) {
            writePlayer(p, {}, QStringLiteral("false"));
            continue;
        }
        const QString dev = pad ? usable[p].param : QStringLiteral("engine:keyboard");
        if (SameDevice(now, dev)) continue;
        const QString key = profileKey(dev);
        if (!profiles.contains(key) && !defaults.contains(key)) {
            // Needs the standard layout first; then look again.
            if (question) { // one question at a time: after the one that is out
                QTimer::singleShot(50, this, [this] { autoAssign(); });
                return;
            }
            ask({QStringLiteral("defaults"), dev}, 10000, [this, key](const QString& out) {
                const Bindings layout = ParseLayout(out);
                if (layout.isEmpty()) return;
                defaults[key] = layout;
                QTimer::singleShot(0, this, [this] { autoAssign(); });
            });
            return;
        }
        const Bindings layout = profiles.contains(key) ? profiles.value(key) : defaults.value(key);
        if (!writePlayer(p, bindLayout(layout, dev), QStringLiteral("true"))) return;
    }
}

void ControllerMapper::setLocked(bool l) {
    locked = l;
    if (l) {
        cancelQuestion();
        stopHelper(); // the game gets the controllers to itself
    }
    setBusy(question);
    if (l) status->setText(tr("The game is running: controls can be changed after it closes."));
    else if (isVisible() && !helper && !engine_path.isEmpty()) refreshDevices(); // the game has closed: look again
}
