// SPDX-License-Identifier: GPL-3.0-or-later
// A mod download as a list of files, whatever it came as: a folder, a zip, or a rar / 7z (unpacked with the system's own archive
// tool). Archives inside it (a pack of zips, a rar of rars) are opened too; their files are listed under "<archive name>/...".
#pragma once

#include <QList>
#include <QString>

#include <functional>
#include <memory>
#include <vector>

namespace ModSource {
/// One file of a download and how to write it out.
struct File {
    QString name; ///< path inside the download, '/'-separated
    std::function<bool(const QString& dest, QString* error)> write;
};
struct Source {
    QList<File> files;
    std::vector<std::shared_ptr<void>> keep; ///< open archives / unpack folders the files need
};
/// Lists `path` into `out` (appends). `work_dir` gets the unpack folders (removed when `out` goes). `nested`: also open the zip / rar /
/// 7z files found inside (to this depth).
bool Open(const QString& path, const QString& work_dir, Source* out, QString* error, int nested = 2);
} // namespace ModSource
