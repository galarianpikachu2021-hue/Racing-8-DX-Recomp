// SPDX-License-Identifier: GPL-3.0-or-later
#include "stick_binding.h"

#include <QMap>

namespace StickBinding {
namespace {
const char* const kDirs[4] = {"up", "down", "left", "right"};

QString Escape(QString v) {
    return v.replace(QLatin1Char('$'), QStringLiteral("$2")).replace(QLatin1Char(','), QStringLiteral("$1")).replace(QLatin1Char(':'), QStringLiteral("$0"));
}
QString Unescape(QString v) {
    return v.replace(QStringLiteral("$0"), QStringLiteral(":")).replace(QStringLiteral("$1"), QStringLiteral(",")).replace(QStringLiteral("$2"), QStringLiteral("$"));
}
QMap<QString, QString> Params(const QString& binding) {
    QMap<QString, QString> out;
    for (const QString& part : binding.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const int c = part.indexOf(QLatin1Char(':'));
        if (c > 0) out.insert(part.left(c), part.mid(c + 1));
    }
    return out;
}
} // namespace

QString FromDirections(const QStringList& four, const QString& old) {
    if (four.size() != 4) return {};
    QString spec = QStringLiteral("engine:analog_from_button");
    for (int i = 0; i < 4; ++i) {
        if (four[i].isEmpty()) return {};
        spec += QStringLiteral(",%1:%2").arg(QLatin1String(kDirs[i]), Escape(four[i]));
    }
    const auto p = Params(old);
    if (p.contains(QStringLiteral("modifier"))) spec += QStringLiteral(",modifier:%1").arg(p.value(QStringLiteral("modifier")));
    spec += QStringLiteral(",modifier_scale:%1").arg(p.value(QStringLiteral("modifier_scale"), QStringLiteral("0.500000")));
    return spec;
}

QStringList Directions(const QString& binding) {
    const auto p = Params(binding);
    if (p.value(QStringLiteral("engine")) != QLatin1String("analog_from_button")) return {};
    QStringList out;
    for (const char* d : kDirs) out << Unescape(p.value(QString::fromLatin1(d)));
    return out;
}

QString MapDirections(const QString& binding, const std::function<QString(const QString&)>& fn) {
    QStringList four = Directions(binding);
    if (four.size() != 4) return binding;
    for (QString& d : four) d = fn(d);
    return FromDirections(four, binding);
}
} // namespace StickBinding
