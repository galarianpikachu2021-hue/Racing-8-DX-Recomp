// SPDX-License-Identifier: GPL-3.0-or-later
// A controller drawn live (Controllers tab): its sticks move and its buttons light up as the real one is used, so it is plain
// which controller a player has.
#pragma once

#include <QString>
#include <QWidget>

class QTimer;

class PadView : public QWidget {
    Q_OBJECT
public:
    enum class Shows { Nothing, Keyboard, Missing, Pad }; ///< Missing: a controller that isn't there now (drawn faint)
    struct State {
        QString type;         ///< "xbox", "ps", "switch", "other" or "none" (no known layout): where the sticks are, what the face buttons say
        quint32 buttons = 0;  ///< bit n = SDL_GamepadButton n
        int axes[6] = {};     ///< -127..127: left x, left y, right x, right y, left trigger, right trigger
        bool used() const;    ///< something is held or pushed
    };

    explicit PadView(QWidget* parent = nullptr);
    void display(Shows what);
    void setState(const State& s);
    Shows shows() const { return what; }
    bool lit() const { return glowing; }
    QSize sizeHint() const override { return {180, 116}; }
    QSize minimumSizeHint() const override { return {130, 84}; }

    /// "@pad <guid> <port> <type> <buttons, hex> <6 axes>" from the engine; `key` gets "<guid>:<port>".
    static bool Parse(const QString& line, QString* key, State* out);

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    Shows what = Shows::Nothing;
    State state;
    bool glowing = false; ///< used now or a moment ago
    QTimer* fade = nullptr;
};
