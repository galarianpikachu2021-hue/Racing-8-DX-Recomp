// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <zlib.h>

#include "achievements.h"

using namespace Achievements;

namespace {
QByteArray MakeSave() {
    QByteArray a(kSaveSize, '\0');
    a.replace(0, 4, "SUTC");
    return a;
}
void FixCrc(QByteArray& a) {
    const quint32 c = static_cast<quint32>(crc32(0, reinterpret_cast<const unsigned char*>(a.constData()) + 0x48, static_cast<uInt>(a.size() - 0x48)));
    for (int i = 0; i < 4; ++i) a[0x38 + i] = static_cast<char>((c >> (8 * i)) & 0xff);
}
void Set(QByteArray& a, int block, int cup, char v) { a[kTrophyBase + kBlockSize * block + cup] = v; }
} // namespace

class TestAchievements : public QObject {
    Q_OBJECT
private slots:
    void readsAndChecks() {
        QByteArray a = MakeSave();
        FixCrc(a);
        QVERIFY(ReadSave(a).valid);
        QVERIFY(!ReadSave(a.left(100)).valid);
        QByteArray bad = a;
        bad[0x700] = 3; // changed without fixing the CRC
        QVERIFY(!ReadSave(bad).valid);
        QByteArray nomagic = a;
        nomagic[0] = 'X';
        QVERIFY(!ReadSave(nomagic).valid);
    }
    void cupsAndClasses() {
        QByteArray a = MakeSave();
        Set(a, 1, 3, 3);  // Special Cup gold at 150cc
        Set(a, 1, 0, 2);  // Mushroom silver at 150cc: no achievement
        for (int c = 0; c < kBaseCups; ++c) Set(a, 0, c, 3); // all base cups gold at 50/100
        for (int c = kBaseCups; c < kBaseCups + 6; ++c) Set(a, 0, c, 3); // six Booster cups only
        FixCrc(a);
        const QSet<QString> got = Evaluate(ReadSave(a));
        QVERIFY(got.contains("cup.3"));
        QVERIFY(got.contains("cup.12"));
        QVERIFY(!got.contains("cup.18"));
        QVERIFY(got.contains("class.50.base"));
        QVERIFY(got.contains("class.100.base"));
        QVERIFY(!got.contains("class.50.dlc"));
        QVERIFY(!got.contains("class.150.base"));
        QVERIFY(!got.contains("class.200.base"));
        QCOMPARE(CupNames().size(), kCups);
        // ids are unique and the ones Evaluate returns all exist
        QSet<QString> ids;
        for (const auto& d : Definitions()) {
            QVERIFY(!ids.contains(d.id));
            ids.insert(d.id);
        }
        for (const QString& g : got) QVERIFY(ids.contains(g));
    }
    void storeRemembersFirstSeen() {
        QTemporaryDir d;
        const QString p = d.filePath("sub/achievements.json");
        QSet<QString> one{"cup.0"};
        {
            Store s(p);
            QCOMPARE(s.update(one, 100), QStringList{"cup.0"});
            QCOMPARE(s.update(one, 200), QStringList{}); // not new again
        }
        Store s2(p);
        QVERIFY(s2.has("cup.0"));
        QCOMPARE(s2.when("cup.0"), qint64(100));
        QCOMPARE(s2.update(QSet<QString>{"cup.0", "cup.1"}, 300), QStringList{"cup.1"});
    }
};

QTEST_MAIN(TestAchievements)
#include "test_achievements.moc"
