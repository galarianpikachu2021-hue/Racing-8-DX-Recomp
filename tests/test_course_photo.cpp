// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>

#include <cstring>
#include <map>
#include <memory>
#include <vector>

#include "course_photo.h"

namespace {
// A tiny BYAML writer (little-endian, version 1 layout: keys, strings, paths, root) for made-up course maps: the real ones are game files.
struct V {
    enum Kind { Dict, Array, Int, Float } kind = Int;
    std::vector<std::pair<std::string, V>> dict;
    std::vector<V> array;
    double number = 0;
    static V I(int v) { V x; x.kind = Int; x.number = v; return x; }
    static V F(double v) { V x; x.kind = Float; x.number = v; return x; }
    static V A(std::vector<V> items) { V x; x.kind = Array; x.array = std::move(items); return x; }
    static V D(std::vector<std::pair<std::string, V>> items) { V x; x.kind = Dict; x.dict = std::move(items); return x; }
};
V Xyz(double x, double y, double z) { return V::D({{"X", V::F(x)}, {"Y", V::F(y)}, {"Z", V::F(z)}}); }

class Writer {
public:
    QByteArray Write(const V& root) {
        Keys(root);
        out = QByteArray(20, '\0');
        out[0] = 'Y', out[1] = 'B', out[2] = 1;
        const quint32 keys_at = Here();
        int index = 0;
        for (auto& [k, i] : keys) i = index++;
        Put(0xc2 | (quint32(keys.size()) << 8));
        quint32 off = 4 + 4 * quint32(keys.size() + 1);
        std::vector<std::string> names;
        for (auto& [k, i] : keys) names.push_back(k);
        for (const auto& k : names) Put(off), off += quint32(k.size() + 1);
        Put(off);
        for (const auto& k : names) out += QByteArray(k.c_str(), qsizetype(k.size() + 1));
        Align();
        const quint32 root_at = Node(root);
        Set(4, keys_at), Set(16, root_at);
        return out;
    }

private:
    void Keys(const V& v) {
        for (const auto& [k, c] : v.dict) keys[k] = 0, Keys(c);
        for (const auto& c : v.array) Keys(c);
    }
    quint32 Here() const { return quint32(out.size()); }
    void Align() { while (out.size() % 4) out += '\0'; }
    void Put(quint32 v) { out += QByteArray(reinterpret_cast<const char*>(&v), 4); }
    void Set(qsizetype at, quint32 v) { std::memcpy(out.data() + at, &v, 4); }
    static quint8 Type(const V& v) { return v.kind == V::Dict ? 0xc1 : v.kind == V::Array ? 0xc0 : v.kind == V::Int ? 0xd1 : 0xd2; }
    quint32 Scalar(const V& v) {
        if (v.kind == V::Int) return quint32(qint32(v.number));
        const float f = float(v.number);
        quint32 u;
        std::memcpy(&u, &f, 4);
        return u;
    }
    quint32 Node(const V& v) {
        // children first, so the parent knows their offsets
        std::vector<quint32> child;
        if (v.kind == V::Dict) for (const auto& [k, c] : v.dict) child.push_back(c.kind <= V::Array ? Node(c) : Scalar(c));
        else for (const auto& c : v.array) child.push_back(c.kind <= V::Array ? Node(c) : Scalar(c));
        Align();
        const quint32 at = Here();
        if (v.kind == V::Dict) {
            Put(0xc1 | (quint32(v.dict.size()) << 8));
            for (size_t i = 0; i < v.dict.size(); ++i) Put(quint32(keys[v.dict[i].first]) | (quint32(Type(v.dict[i].second)) << 24)), Put(child[i]);
        } else {
            Put(0xc0 | (quint32(v.array.size()) << 8));
            for (const auto& c : v.array) out += char(Type(c));
            Align();
            for (quint32 c : child) Put(c);
        }
        return at;
    }
    QByteArray out;
    std::map<std::string, int> keys;
};

V LapPoint(int check, double x, double z, int next) {
    return V::D({{"LapCheck", V::I(check)}, {"Translate", Xyz(x, 100, z)}, {"NextPt", V::A({V::D({{"PathId", V::I(0)}, {"PtId", V::I(next)}})})}});
}
V CameraPath(double x, double y, double z) {
    auto pt = [&](double dz) { return V::D({{"Translate", Xyz(x, y, z + dz)}, {"ControlPoints", V::A({Xyz(x, y, z + dz), Xyz(x, y, z + dz)})}}); };
    return V::D({{"PathPt", V::A({pt(0), pt(50)})}});
}
/// A course whose road runs from the finish line at (0,100,0) straight along -z for 600 units, then turns along +x.
V Course(bool with_line = true) {
    return V::D({
        {"IntroCamera", V::A({V::D({{"CameraTime", V::I(120)}, {"Camera_AtPath", V::I(1)}, {"Camera_Path", V::I(0)}, {"Fovy", V::I(40)}, {"Fovy2", V::I(70)}}),
                              V::D({{"CameraTime", V::I(200)}, {"Camera_AtPath", V::I(3)}, {"Camera_Path", V::I(2)}, {"Fovy", V::I(50)}, {"Fovy2", V::I(50)}})})},
        {"LapPath", V::A({V::D({{"PathPt", V::A({LapPoint(with_line ? 0 : -1, 0, 0, 1), LapPoint(-1, 0, -300, 2), LapPoint(-1, 0, -600, 3),
                                                  LapPoint(-1, 500, -600, 4), LapPoint(-1, 1000, -600, 0)})}})})},
        {"Path", V::A({CameraPath(900, 300, 900), CameraPath(800, 300, 800), CameraPath(1, 2, 3), CameraPath(4, 5, 6)})},
    });
}

// Reads back a float by walking the same made-up layout through the patcher's own output: simplest is to search for the value's bytes.
bool HasFloat(const QByteArray& d, float f) {
    return d.contains(QByteArray(reinterpret_cast<const char*>(&f), 4));
}
} // namespace

class TestCoursePhoto : public QObject {
    Q_OBJECT
private slots:
    void cameraAtTheFinishLine() {
        const QByteArray map = Writer().Write(Course());
        QString error;
        const QByteArray out = CoursePhoto::FinishLineCamera(map, &error);
        QVERIFY2(!out.isEmpty(), qPrintable(error));
        QCOMPARE(out.size(), map.size()); // numbers change in place
        // eye: 250 past the line along -z, 120 up; target 2000 along the first 700 units' straight line (600 along -z, then 100 along +x)
        const double flat = std::hypot(100.0, 600.0); // the line -> (100, -600)
        const float ex = float(100.0 / flat * 250), ez = float(-600.0 / flat * 250);
        QVERIFY(HasFloat(out, ex));
        QVERIFY(HasFloat(out, ez));
        QVERIFY(HasFloat(out, 220.f)); // 100 + 120
        QVERIFY(HasFloat(out, float(100.0 / flat * 2000)));
        // the old camera spots are gone from the first camera's paths, the second camera's are kept
        QVERIFY(!HasFloat(out, 900.f));
        QVERIFY(!HasFloat(out, 800.f));
        QVERIFY(HasFloat(out, 4.f) && HasFloat(out, 6.f));
        // patching the patched file again gives the same file: the camera depends only on the lap path
        QCOMPARE(CoursePhoto::FinishLineCamera(out, &error), out);
    }
    void noFinishLine() {
        QString error;
        QVERIFY(CoursePhoto::FinishLineCamera(Writer().Write(Course(false)), &error).isEmpty());
        QVERIFY(error.contains("finish line"));
        QVERIFY(CoursePhoto::FinishLineCamera(QByteArray("not a map"), &error).isEmpty());
        QVERIFY(CoursePhoto::FinishLineCamera(QByteArray(), &error).isEmpty());
        // a cut-off file must not crash the reader
        const QByteArray map = Writer().Write(Course());
        for (qsizetype n = 0; n < map.size(); n += 7) CoursePhoto::FinishLineCamera(map.left(n), &error);
    }
    void script() {
        const QByteArray s = CoursePhoto::Script();
        QVERIFY(s.startsWith("300 KEY_A 0;0 0;0\n"));
        QVERIFY(s.contains("\n8940 KEY_A"));
        QCOMPARE(CoursePhoto::PhotoMapPath("MT_08"), QString("Course/MT_08/photo/course_muunt.byaml"));
    }
};

QTEST_GUILESS_MAIN(TestCoursePhoto)
#include "test_course_photo.moc"
