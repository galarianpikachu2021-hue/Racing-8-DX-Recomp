// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings_storage.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace SettingsStorage {

void UseFolder(const QString& dir, bool migrate_native) {
    QDir().mkpath(dir);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, dir);
    if (!migrate_native) return;
    QSettings fresh;
    if (QFileInfo::exists(fresh.fileName())) return;
    QSettings old(QSettings::NativeFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    for (const QString& key : old.allKeys()) fresh.setValue(key, old.value(key));
    fresh.sync();
}

} // namespace SettingsStorage
