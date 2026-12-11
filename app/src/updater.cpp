// SPDX-License-Identifier: GPL-3.0-or-later
#include "updater.h"

#include "update_logic.h"

#include <QAbstractButton>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSettings>
#include <QUrl>
#include <QVersionNumber>
#include <QWidget>

namespace {
// The AppImage's release asset. 0.2.3 renamed it to match the application's name (AppImage catalog); older releases used
// the old name, which is still accepted.
constexpr char kLauncherAsset[] = "Racing_8_DX_Recomp-x86_64.AppImage";
constexpr char kOldLauncherAsset[] = "KartRecomp-Launcher-x86_64.AppImage";

QNetworkRequest Request(const QUrl& url) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KartRecomp-Launcher/%1").arg(QCoreApplication::applicationVersion()));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return req;
}

/// The source checkout this launcher was built from (<repo>/build/app/kartrecomp), if any.
QString CheckoutRoot() {
    const QDir dir(QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("../..")));
    return QFileInfo::exists(dir.filePath(QStringLiteral(".git"))) && QFileInfo::exists(dir.filePath(QStringLiteral("CMakeLists.txt")))
               ? dir.absolutePath()
               : QString{};
}
} // namespace

QString Updater::channel() { return QSettings().value(QStringLiteral("update_channel"), QStringLiteral("release")).toString() == QLatin1String("beta") ? QStringLiteral("beta") : QStringLiteral("release"); }
void Updater::setChannel(const QString& channel) {
    QSettings s;
    s.setValue(QStringLiteral("update_channel"), channel == QLatin1String("beta") ? QStringLiteral("beta") : QStringLiteral("release"));
    s.remove(QStringLiteral("update_checked")); // the next start-up check looks again
}
QString Updater::currentTag() {
#ifdef PROJECT_RELEASE_TAG
    return QStringLiteral(PROJECT_RELEASE_TAG);
#else
    return QCoreApplication::applicationVersion();
#endif
}

Updater::Updater(QWidget* parent) : QObject(parent), parent_widget(parent), net(new QNetworkAccessManager(this)) {}

void Updater::check(bool quiet) {
    QSettings settings;
    if (quiet) {
        const auto last = settings.value(QStringLiteral("update_checked")).toDateTime();
        if (last.isValid() && last.secsTo(QDateTime::currentDateTimeUtc()) < 24 * 3600) return;
    }
    // Release channel: the newest full release. Beta channel: the newest of everything published (betas and releases), by version order.
    const bool beta = channel() == QLatin1String("beta");
    const QUrl url(beta ? QStringLiteral("https://api.github.com/repos/%1/releases?per_page=30").arg(QLatin1String(kRepo))
                        : QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(QLatin1String(kRepo)));
    auto* reply = net->get(Request(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, quiet, beta] {
        reply->deleteLater();
        // A failed check (no network) is tried again at the next start; only an answer counts as "checked today".
        if (reply->error() == QNetworkReply::NoError) QSettings().setValue(QStringLiteral("update_checked"), QDateTime::currentDateTimeUtc());
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        QJsonObject json;
        if (beta) {
            QStringList tags;
            for (const auto& r : doc.array())
                if (!r.toObject().value(QStringLiteral("draft")).toBool()) tags << r.toObject().value(QStringLiteral("tag_name")).toString();
            const QString best = UpdateLogic::Newest(tags);
            for (const auto& r : doc.array())
                if (r.toObject().value(QStringLiteral("tag_name")).toString() == best) json = r.toObject();
        } else {
            json = doc.object();
        }
        const QString tag = json.value(QStringLiteral("tag_name")).toString();
        if (reply->error() != QNetworkReply::NoError || tag.isEmpty()) {
            if (!quiet) QMessageBox::information(parent_widget, tr("Updates"), tr("Could not check for updates: %1").arg(reply->errorString()));
            return;
        }
        const QString current = currentTag();
        if (!UpdateLogic::IsNewer(tag, current)) {
            if (!quiet) QMessageBox::information(parent_widget, tr("Updates"), tr("You have the latest version (%1).").arg(current));
            return;
        }
        const QJsonArray assets = json.value(QStringLiteral("assets")).toArray();
        QString asset = UpdateLogic::AssetUrl(assets, QLatin1String(kLauncherAsset));
        if (asset.isEmpty()) asset = UpdateLogic::AssetUrl(assets, QLatin1String(kOldLauncherAsset));
        sha_url = UpdateLogic::AssetUrl(assets, asset.endsWith(QLatin1String(kOldLauncherAsset)) ? QLatin1String(kOldLauncherAsset) + QStringLiteral(".sha256")
                                                                                                  : QLatin1String(kLauncherAsset) + QStringLiteral(".sha256"));
        offer(tag, json.value(QStringLiteral("body")).toString(), json.value(QStringLiteral("html_url")).toString(), asset);
    });
}

void Updater::offer(const QString& tag, const QString& notes, const QString& page, const QString& asset_url) {
    const QString root = CheckoutRoot();
    const QString appimage = qEnvironmentVariable("APPIMAGE");
    QString how;
    if (!root.isEmpty()) how = tr("Update pulls the new source and rebuilds the launcher.");
    else if (!appimage.isEmpty() && !asset_url.isEmpty()) how = tr("Update downloads the new launcher and replaces this one.");
    else how = tr("Update opens the release page.");
    QMessageBox box(parent_widget);
    box.setWindowTitle(tr("Update available"));
    box.setText(tr("Racing 8 DX Recomp %1 is available%2 (you have %3).")
                    .arg(tag, UpdateLogic::IsPrerelease(tag) ? tr(" (a beta)") : QString{}, currentTag()));
    box.setInformativeText(how + QLatin1Char('\n') +
                           tr("Changes to the game itself take effect after you press \"Build game\" on the Setup page again."));
    box.setDetailedText(notes);
    box.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
    QAbstractButton* const update = box.button(QMessageBox::Ok);
    update->setText(tr("Update"));
    box.button(QMessageBox::Cancel)->setText(tr("Later"));
    box.exec();
    if (box.clickedButton() != update) return; // (by button: with Qt 6.12 a renamed standard button no longer reports as Ok)
    if (!root.isEmpty()) updateCheckout(root);
    else if (!appimage.isEmpty() && !asset_url.isEmpty()) updateAppImage(asset_url);
    else QDesktopServices::openUrl(QUrl(page));
}

void Updater::updateCheckout(const QString& root) {
    // git pull --ff-only (never touches local changes it can't fast-forward over), then rebuild the launcher in its build folder.
    auto* pull = new QProcess(this);
    pull->setWorkingDirectory(root);
    pull->setProcessChannelMode(QProcess::MergedChannels);
    connect(pull, &QProcess::readyRead, this, [this, pull] { emit log(QString::fromUtf8(pull->readAll()).trimmed()); });
    connect(pull, &QProcess::finished, this, [this, pull, root](int code) {
        pull->deleteLater();
        if (code != 0) {
            QMessageBox::warning(parent_widget, tr("Update"), tr("git pull failed (see the output). Local changes in %1?").arg(root));
            return;
        }
        auto* build = new QProcess(this);
        build->setWorkingDirectory(root);
        build->setProcessChannelMode(QProcess::MergedChannels);
        connect(build, &QProcess::readyRead, this, [this, build] { emit log(QString::fromUtf8(build->readAll()).trimmed()); });
        connect(build, &QProcess::finished, this, [this, build](int c) {
            build->deleteLater();
            if (c != 0) {
                QMessageBox::warning(parent_widget, tr("Update"), tr("The launcher did not build (see the output)."));
                return;
            }
            if (QMessageBox::question(parent_widget, tr("Update"), tr("Updated. Restart the launcher now?")) == QMessageBox::Yes) {
                QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
                QCoreApplication::quit();
            }
        });
        emit log(tr("Rebuilding the launcher…"));
        build->start(QStringLiteral("cmake"), {QStringLiteral("--build"), QStringLiteral("build"), QStringLiteral("--target"), QStringLiteral("kartrecomp")});
    });
    emit log(tr("Pulling the new version…"));
    pull->start(QStringLiteral("git"), {QStringLiteral("pull"), QStringLiteral("--ff-only")});
}

void Updater::updateAppImage(const QString& url) {
    const QString target = qEnvironmentVariable("APPIMAGE");
    const QString fresh = target + QStringLiteral(".new");
    // The published checksum first: no checksum file, no automatic replacement (the release page is opened instead).
    if (sha_url.isEmpty()) {
        QMessageBox::warning(parent_widget, tr("Update"), tr("This release has no checksum file, so the launcher will not replace itself. Opening the release page."));
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/%1/releases/latest").arg(QLatin1String(kRepo))));
        return;
    }
    emit log(tr("Downloading the new launcher…"));
    auto* sha_reply = net->get(Request(QUrl(sha_url)));
    connect(sha_reply, &QNetworkReply::finished, this, [this, sha_reply, url, target, fresh] {
        sha_reply->deleteLater();
        const QString wanted = UpdateLogic::ParseSha256(sha_reply->readAll());
        if (sha_reply->error() != QNetworkReply::NoError || wanted.isEmpty()) {
            QMessageBox::warning(parent_widget, tr("Update"), tr("The checksum could not be read: %1").arg(sha_reply->errorString()));
            return;
        }
        // Streamed to a file next to the launcher (it is ~200 MB), with the progress in the log.
        auto* out = new QFile(fresh, this);
        if (!out->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QMessageBox::warning(parent_widget, tr("Update"), tr("Could not write %1 (is the folder writable?).").arg(fresh));
            out->deleteLater();
            return;
        }
        auto* reply = net->get(Request(QUrl(url)));
        auto* last_percent = new int(-10);
        connect(reply, &QNetworkReply::readyRead, this, [reply, out] { out->write(reply->readAll()); });
        connect(reply, &QNetworkReply::downloadProgress, this, [this, last_percent](qint64 got, qint64 total) {
            const int percent = total > 0 ? static_cast<int>(got * 100 / total) : 0;
            if (percent >= *last_percent + 10) {
                *last_percent = percent;
                emit log(tr("Downloading the new launcher… %1%").arg(percent));
            }
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, out, last_percent, wanted, target, fresh] {
            reply->deleteLater();
            delete last_percent;
            out->write(reply->readAll());
            out->close();
            out->deleteLater();
            const auto fail = [&](const QString& why) {
                QFile::remove(fresh);
                QMessageBox::warning(parent_widget, tr("Update"), why);
            };
            if (reply->error() != QNetworkReply::NoError) return fail(tr("The download failed: %1").arg(reply->errorString()));
            if (UpdateLogic::FileSha256(fresh) != wanted) return fail(tr("The download does not match its published checksum, so it was discarded. Try again later."));
            QFile::setPermissions(fresh, QFile::permissions(fresh) | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
            // One rename over the old file: if it fails, the current launcher is still there.
            if (const QString err = UpdateLogic::ReplaceFile(fresh, target); !err.isEmpty()) return fail(tr("Could not replace %1: %2").arg(target, err));
            if (QMessageBox::question(parent_widget, tr("Update"), tr("Updated. Restart the launcher now?")) == QMessageBox::Yes) {
                QProcess::startDetached(target, {});
                QCoreApplication::quit();
            }
        });
    });
}
