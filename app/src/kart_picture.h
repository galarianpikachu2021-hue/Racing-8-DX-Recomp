// SPDX-License-Identifier: GPL-3.0-or-later
// Kart mod pictures for More than CTGP: the mod's kart body drawn by the launcher's software renderer the way the game's own kart icons
// look (tc_KP_<body>^l: the body and its arms without wheels, seen from the front left and a little above, glossy paint, a neutral "8"
// emblem, a dark outline and a soft light rim), then fitted into the space the original kart takes in its icon so every kart lines up.
// Everything is read from the player's own files: the mod's entry and the game files the launcher keeps in its cache.
#pragma once

#include <QImage>
#include <QRect>
#include <QString>

namespace KartPicture {

/// Camera of the game's kart icons (degrees). Found by matching the outline of the game's own vehicles against their icons; karts,
/// bikes and ATVs (BodyK_ / BodyB_ / BodyV_) each have their own.
struct Pose {
    float yaw = 0, pitch = 0, fov = 30;
};
Pose IconPose(const QString& body);

/// Bounds of the pixels whose alpha is above `threshold`; a null rectangle when there are none.
QRect AlphaBounds(const QImage& image, int threshold = 8);
/// `kart` (any size, transparent around it) scaled to fit inside `box` and placed on a transparent `size` picture: centred across,
/// resting on the box's bottom. Never scaled up past 2x.
QImage Fit(const QImage& kart, const QRect& box, const QSize& size);
/// The game icon's edge on a kart picture: a dark outline and a soft light rim outside it (`width` scales both, 1 = game size).
QImage Outline(const QImage& kart, float width = 1.0f);

/// The kart body `body` ("BodyK_Std") of the mod in `entry_dir` (romfs/Kart/Body/<body>.szs, romfs/Kart/BodyTex/...) as a picture of
/// `size` (transparent background, no outline), seen with `pose` (default: IconPose(body)). Textures the mod does not ship come from `game_dir` (the game's Kart/ folders). Null
/// with `error` when the model cannot be read.
QImage Render(const QString& entry_dir, const QString& game_dir, const QString& body, const QSize& size, QString* error,
              const Pose* pose = nullptr);

/// The game's own icon of `body` from `game_dir` (UI/cmn/menu.sarc or the per-character UI/cmn/menu/tc_KP_*^l.bntx); null when missing.
QImage BaseIcon(const QString& game_dir, const QString& body);

/// The finished picture: Render, fitted into `base`'s kart space (the base icon's outline inset by its rim), with the icon's edge.
QImage Make(const QString& entry_dir, const QString& game_dir, const QString& body, const QImage& base, QString* error);

} // namespace KartPicture
