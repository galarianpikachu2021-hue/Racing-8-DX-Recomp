// SPDX-License-Identifier: GPL-3.0-or-later
#include "mod_source.h"
#include "zip_archive.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace ModSource {
namespace {
bool IsArchive(const QString& name) {
    const QString s = QFileInfo(name).suffix().toLower();
    return s == QLatin1String("zip") || s == QLatin1String("rar") || s == QLatin1String("7z");
}
bool Fail(QString* error, const QString& message) {
    if (error) *error = message;
    return false;
}
/// Unpacks a rar / 7z with the tools a system may have (Windows 10+ ships tar.exe = bsdtar, which reads rar and 7z).
bool Unpack(const QString& path, const QString& into) {
    const QList<QPair<QString, QStringList>> tools = {
        {QStringLiteral("7z"), {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + into, path}},
        {QStringLiteral("bsdtar"), {QStringLiteral("-xf"), path, QStringLiteral("-C"), into}},
        {QStringLiteral("unrar"), {QStringLiteral("x"), QStringLiteral("-o+"), QStringLiteral("-inul"), path, into + QLatin1Char('/')}},
        {QStringLiteral("tar"), {QStringLiteral("-xf"), path, QStringLiteral("-C"), into}},
    };
    for (const auto& [tool, args] : tools) {
        if (QStandardPaths::findExecutable(tool).isEmpty()) continue;
        QProcess p;
        p.start(tool, args);
        if (p.waitForFinished(30 * 60 * 1000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return true;
        QDir(into).removeRecursively();
        QDir().mkpath(into);
    }
    return false;
}
} // namespace

bool Open(const QString& path, const QString& work_dir, Source* out, QString* error, int nested) {
    const QFileInfo info(path);
    QDir().mkpath(work_dir);
    QList<File> files;
    QString folder;
    if (info.isDir()) {
        folder = path;
    } else if (info.suffix().compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0) {
        auto zip = std::make_shared<ZipArchive>();
        if (!zip->open(path, error)) return false;
        out->keep.push_back(zip);
        for (const ZipEntry& e : zip->entries()) {
            if (e.is_directory()) continue;
            const ZipEntry* entry = &e;
            const QString rel = ZipArchive::safeRelativePath(e.name);
            if (rel.isEmpty()) continue;
            files.append({rel, [zip, entry](const QString& dest, QString* err) {
                              QDir().mkpath(QFileInfo(dest).absolutePath());
                              return zip->extract(*entry, dest, err);
                          }});
        }
    } else {
        auto tmp = std::make_shared<QTemporaryDir>(QDir(work_dir).filePath(QStringLiteral("unpack-XXXXXX")));
        if (!tmp->isValid()) return Fail(error, QStringLiteral("cannot make a folder to unpack into"));
        if (!Unpack(path, tmp->path()))
            return Fail(error, QStringLiteral("cannot unpack %1: unpack it yourself and add the folder (no tool for this kind of archive)").arg(info.fileName()));
        out->keep.push_back(tmp);
        folder = tmp->path();
    }
    if (!folder.isEmpty()) {
        QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            files.append({QDir(folder).relativeFilePath(file), [file](const QString& dest, QString* err) {
                              QDir().mkpath(QFileInfo(dest).absolutePath());
                              QFile::remove(dest);
                              if (QFile::copy(file, dest)) return true;
                              return Fail(err, QStringLiteral("cannot copy %1").arg(file));
                          }});
        }
    }
    for (File& f : files) {
        if (nested <= 0 || !IsArchive(f.name)) {
            out->files.append(std::move(f));
            continue;
        }
        // an archive inside: write it out and list its files under its own name
        auto tmp = std::make_shared<QTemporaryDir>(QDir(work_dir).filePath(QStringLiteral("inner-XXXXXX")));
        if (!tmp->isValid()) return Fail(error, QStringLiteral("cannot make a folder to unpack into"));
        out->keep.push_back(tmp);
        const QString copy = QDir(tmp->path()).filePath(QFileInfo(f.name).fileName());
        if (!f.write(copy, error)) return false;
        Source inner;
        if (!Open(copy, tmp->path(), &inner, error, nested - 1)) return false;
        const QString prefix = f.name.left(f.name.size() - QFileInfo(f.name).suffix().size() - 1) + QLatin1Char('/');
        for (File& g : inner.files) out->files.append({prefix + g.name, std::move(g.write)});
        for (auto& k : inner.keep) out->keep.push_back(std::move(k));
    }
    return true;
}
} // namespace ModSource
