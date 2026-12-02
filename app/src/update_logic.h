// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher updater's decisions without any widgets (so they are tested): is a release newer, which asset to take, what the
// published checksum says, and replacing the running AppImage without ever leaving the user with none.
#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QString>

namespace UpdateLogic {
/// `tag` is a newer release than `current`. Tags: "v0.2.5" / "0.2.5" (a release), "BETA-0.2.5-6" (beta 6 of 0.2.5; "BETA-0.2.5" is
/// beta 1), "v0.2.5-rc1" (a candidate). Order: by version, then candidates/betas (by number) before the release of that version.
/// Unparsable tags are never newer; a plain version as `current` counts as that version's release.
bool IsNewer(const QString& tag, const QString& current);
/// The release tag of a beta ("BETA-0.2.5-6", "!BETA! 0.2.5 beta 6" is a title, not a tag) or pre-release candidate.
bool IsPrerelease(const QString& tag);
/// The tag among `tags` that is newest by that order ("" when none parses).
QString Newest(const QStringList& tags);
/// The browser_download_url of the asset called `name` in a release's "assets" array ("" when absent).
QString AssetUrl(const QJsonArray& assets, const QString& name);
/// The SHA-256 (64 lower-case hex digits) in the text of a ".sha256" file ("<hash>  <file>", or just the hash); "" when it holds none.
QString ParseSha256(const QByteArray& text);
/// SHA-256 of a file, lower-case hex ("" when it cannot be read).
QString FileSha256(const QString& path);
/// Puts `fresh` in place of `target` in one step (rename over it); `target` is untouched when this fails. "" or the reason.
QString ReplaceFile(const QString& fresh, const QString& target);
} // namespace UpdateLogic
