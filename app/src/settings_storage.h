// SPDX-License-Identifier: GPL-3.0-or-later
// Where the launcher keeps its own small settings (window choices, update channel, ...). By default Qt uses the registry on Windows
// (HKCU\Software\KartRecomp) and ~/.config on Linux; the Windows build is meant to be portable, so it keeps them in a file beside
// the rest of its data instead and leaves nothing behind when the folder is deleted.
#pragma once
#include <QString>

namespace SettingsStorage {
/// From now on QSettings() reads and writes <dir>/<organization>/<application>.ini. With `migrate_native`, the values the native store
/// (the registry) already holds are copied in once (only when the .ini does not exist yet), so a launcher that ran before keeps its choices.
/// Call after the application and organization names are set and before any QSettings is used.
void UseFolder(const QString& dir, bool migrate_native);
} // namespace SettingsStorage
