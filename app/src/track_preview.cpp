// SPDX-License-Identifier: GPL-3.0-or-later
#include "more_cups.h"
#include "ctgp_ceremony.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSaveFile>
#include <QSet>

namespace MoreCups {
namespace {

// Course pictures contain a 290x164 viewport in a 304x256 texture.
QByteArray EncodePicture(QByteArray data, const QImage& source) {
    const auto at = data.indexOf("BRTI");
    if (!data.startsWith("BNTX") || at < 0 || at + 0x80 > data.size() || data.at(at + 0x1d) != 0x20) return {};
    data[at + 0x1d] = 0x1c; // BC7 -> BC3, same block size and sRGB flag
    QImage canvas(304, 256, QImage::Format_RGBA8888);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    const QRect viewport(7, 28, 290, 164);
    painter.setClipRect(viewport);
    if (source.isNull()) {
        // Neutral starting flag until a frame is available for this mod.
        for (int y = 0; y < 192; y += 24)
            for (int x = 0; x < 304; x += 24)
                painter.fillRect(x, y, 24, 24, ((x + y) / 24) % 2 ? QColor(37, 64, 103) : QColor(77, 121, 165));
    } else {
        const auto scaled = source.scaled(viewport.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawImage((304 - scaled.width()) / 2, 28 + (164 - scaled.height()) / 2, scaled);
    }
    painter.end();
    const CtgpCeremony::Rgba image{304, 256, QByteArray(reinterpret_cast<const char*>(canvas.constBits()), canvas.sizeInBytes())};
    QString error;
    if (!CtgpCeremony::EncodeTexture(data, image, &error)) return {};
    return data;
}

QString SuppliedPicture(const QDir& menu, const QString& folder, const QString& alias) {
    const auto entries = menu.entryList(QDir::Files);
    QStringList pictures;
    for (const auto& file : entries)
        if (file.startsWith("ym_CoursePict_", Qt::CaseInsensitive) && file.endsWith("^u.bntx", Qt::CaseInsensitive))
            pictures << file;
    for (const auto& key : {folder + "_00", alias})
        for (const auto& file : pictures)
            if (file.compare("ym_CoursePict_" + key + "^u.bntx", Qt::CaseInsensitive) == 0) return menu.filePath(file);
    // Single-course packs sometimes use a different internal course identifier.
    return pictures.size() == 1 ? menu.filePath(pictures.first()) : QString();
}

} // namespace

QStringList PrepareTrackPreviews(const QJsonObject& settings, QList<TrackMod::Imported>& imported,
                                 const QString& tracks, const QString& mods, const QString& tables) {
    QMap<QString, QString> aliases;
    for (const auto& line : tables.split('\n')) {
        if (!line.startsWith("course ")) continue;
        const auto fields = line.split(' ', Qt::SkipEmptyParts);
        if (fields.size() >= 4) aliases.insert(fields[2], fields[3]);
    }
    QSet<QString> placed;
    for (const auto& p : Place(settings, imported)) placed.insert(p.slug);
    QStringList pending;
    QByteArray pattern;
    for (auto& t : imported) {
        if (!placed.contains(t.slug)) continue;
        const QDir dir(QDir(tracks).filePath(t.slug));
        const QString output = QDir(mods).filePath("More track - " + t.slug + "/romfs/" + TrackMod::PicturePath(t.slug));
        const QString supplied = SuppliedPicture(QDir(dir.filePath("romfs/UI/cmn/menu")), t.folder, aliases.value(t.folder));
        // SyncMods already links exact matches. Never open that link for writing.
        if (!supplied.isEmpty() && QFileInfo(output).canonicalFilePath() == QFileInfo(supplied).canonicalFilePath()) {
            t.own_picture = true;
            continue;
        }
        QByteArray data;
        if (!supplied.isEmpty()) {
            QFile file(supplied);
            if (file.open(QIODevice::ReadOnly)) data = file.readAll();
        } else {
            QImage image;
            for (const auto& file : {"preview.png", "preview.jpg", "preview.jpeg", "preview.webp"})
                if (image.load(dir.filePath(file))) break;
            if (image.isNull()) {
                image.load(dir.filePath("intro.ppm")); // taken during the intro flyover (an older grid.ppm showed the kart)
                // Ignore an all-black fade or a blank frame from the transition.
                if (!image.isNull()) {
                    const QImage sample = image.scaled(32, 18).convertToFormat(QImage::Format_Grayscale8);
                    int low = 255, high = 0;
                    for (qsizetype i = 0; i < sample.sizeInBytes(); ++i) {
                        low = qMin(low, int(sample.constBits()[i]));
                        high = qMax(high, int(sample.constBits()[i]));
                    }
                    if (high - low < 24) image = {};
                }
                if (image.isNull()) pending << t.slug;
            }
            if (pattern.isEmpty()) {
                QFile file(QDir(mods).filePath("CTGP DX Cups/romfs/" + TrackMod::PicturePath("CT_00")));
                if (file.open(QIODevice::ReadOnly)) pattern = file.readAll();
            }
            data = EncodePicture(pattern, image);
        }
        t.own_picture = false;
        if (data.isEmpty() || !QDir().mkpath(QFileInfo(output).absolutePath())) continue;
        if (QFileInfo(output).isSymLink() && !QFile::remove(output)) continue;
        QSaveFile out(output);
        t.own_picture = out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
    }
    return pending;
}
} // namespace MoreCups
