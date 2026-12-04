// SPDX-License-Identifier: GPL-3.0-or-later
#include "update_logic.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVersionNumber>
#include <filesystem>
#include <system_error>

namespace UpdateLogic {

namespace {
struct Key {
    QVersionNumber version;
    int stage = 1; ///< 0 = beta / candidate, 1 = release
    int number = 0;
    bool valid = false;
};
Key Parse(const QString& raw) {
    static const QRegularExpression re(QStringLiteral("^(?:(BETA)[-_ ]?)?[vV]?(\\d+(?:\\.\\d+)*)([a-z])?(?:-(\\w+))?$"), QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(raw.trimmed());
    Key k;
    if (!m.hasMatch()) return k;
    k.valid = true;
    k.version = QVersionNumber::fromString(m.captured(2));
    // "v0.2.5b": a letter after the version is a revision of it (a = 1, b = 2), after v0.2.5 and before v0.2.6.
    if (!m.captured(3).isEmpty()) {
        QList<int> parts = k.version.segments();
        while (parts.size() < 4) parts.append(0);
        parts.append(m.captured(3).toLower().at(0).unicode() - u'a' + 1);
        k.version = QVersionNumber(parts);
    }
    const QString suffix = m.captured(4);
    bool numeric = false;
    const int n = suffix.toInt(&numeric);
    if (!m.captured(1).isEmpty()) { // BETA-0.2.5[-N]
        k.stage = 0;
        k.number = numeric ? n : 0;
    } else if (!suffix.isEmpty() && !numeric) { // v0.2.5-rc1
        k.stage = 0;
        k.number = 0;
    } else {
        k.stage = 1;
        k.number = numeric ? n : 0;
    }
    return k;
}
bool Less(const Key& a, const Key& b) {
    if (a.version != b.version) return a.version < b.version;
    if (a.stage != b.stage) return a.stage < b.stage;
    return a.number < b.number;
}
} // namespace

bool IsNewer(const QString& tag, const QString& current) {
    const Key t = Parse(tag), c = Parse(current);
    return t.valid && c.valid && Less(c, t);
}

bool IsPrerelease(const QString& tag) {
    const Key k = Parse(tag);
    return k.valid && k.stage == 0;
}

QString Newest(const QStringList& tags) {
    QString best;
    Key best_key;
    for (const QString& tag : tags) {
        const Key k = Parse(tag);
        if (k.valid && (!best_key.valid || Less(best_key, k))) {
            best = tag;
            best_key = k;
        }
    }
    return best;
}

QString AssetUrl(const QJsonArray& assets, const QString& name) {
    for (const auto& a : assets) {
        const QJsonObject o = a.toObject();
        if (o.value(QStringLiteral("name")).toString() == name) return o.value(QStringLiteral("browser_download_url")).toString();
    }
    return {};
}

QString ParseSha256(const QByteArray& text) {
    static const QRegularExpression hash(QStringLiteral("\\b([0-9a-fA-F]{64})\\b"));
    const auto m = hash.match(QString::fromUtf8(text));
    return m.hasMatch() ? m.captured(1).toLower() : QString{};
}

QString FileSha256(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f)) return {};
    return QString::fromLatin1(h.result().toHex());
}

QString ReplaceFile(const QString& fresh, const QString& target) {
    std::error_code ec;
    std::filesystem::rename(fresh.toStdString(), target.toStdString(), ec); // atomic overwrite on Linux; MoveFileEx replace on Windows
    return ec ? QString::fromStdString(ec.message()) : QString{};
}

} // namespace UpdateLogic
