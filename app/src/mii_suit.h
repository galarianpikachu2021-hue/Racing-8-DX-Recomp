// SPDX-License-Identifier: GPL-3.0-or-later
// The game's Mii racer suit for the launcher's Mii preview: the default racing suit and helmet (Driver/MiiM.szs, MiiF.szs) in the
// Mii's favourite colour (DriverTex/Mii_Tex00..11.szs), read from the player's own game files (the launcher writes them into its
// cache with the engine; nothing is shipped). The suit's bind pose is a T-pose: the arms are lowered here (a rotation of each arm
// about its shoulder joint, applied through the model's own skin weights) so the figure stands like on the character screen.
#pragma once

#include <array>

#include <QImage>
#include <QMatrix4x4>
#include <QString>

#include "mii_render.h"

namespace Mii {

class Suit {
public:
    /// Reads <dir>/Driver/MiiM.szs, MiiF.szs and <dir>/DriverTex/Mii_Tex00..11.szs. False (and why) when they are missing or not
    /// in the expected layout.
    bool Load(const QString& dir, QString* error = nullptr);
    bool Loaded() const { return loaded; }

    struct Figure {
        Renderer::Mesh body, helmet; ///< model units of the game (feet at y = 0, face towards +z), arms lowered
        /// Where the game puts the Mii's head: its stand-in face shape in the suit file, as a box in model units (min x, y, z,
        /// max x, y, z). The real head is scaled and moved onto this box.
        std::array<float, 6> face_box{};
    };
    const Figure& Of(bool female) const { return figures[female ? 1 : 0]; }
    /// The suit's and the helmet's colour textures for a favourite colour (0..11).
    QImage BodyTexture(int colour) const;
    QImage HelmetTexture(int colour) const;

private:
    bool loaded = false;
    Figure figures[2];
    QImage body_tex[12], helmet_tex[12];
};

} // namespace Mii
