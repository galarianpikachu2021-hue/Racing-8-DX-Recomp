// SPDX-License-Identifier: GPL-2.0-or-later
#include "course_photo.h"

#include <QHash>
#include <QStringList>

#include <cmath>
#include <cstring>
#include <optional>
#include <vector>

namespace CoursePhoto {
namespace {

// Where the camera goes, in course units (a lap path is about 1000 wide): measured on Thwomp Deep Mines, Sherbet Land, Great Block
// Ruins, Bob-omb Battlefield and DS Rainbow Road (2026-12-24). Closer to the line, the start banner fills the bottom of the picture;
// aiming further ahead, a bend turns the camera into a wall.
constexpr float kPastLine = 250.f; ///< in front of the line along the road (the karts wait behind it)
constexpr float kHeight = 120.f;   ///< above the line's point
constexpr float kStretch = 700.f;  ///< the road the camera looks along: this much of the lap path past the line
constexpr float kLookDistance = 2000.f;

/// Little-endian BYAML (Switch, version 1 with a path table) read in place: nodes are offsets into the file, so numbers can be written
/// back where they are.
class Byaml {
public:
    explicit Byaml(QByteArray& d) : d(d) {}

    struct Node {
        int type = 0;
        qsizetype at = -1; ///< node offset (containers) or value offset (scalars)
        explicit operator bool() const { return at >= 0; }
    };

    bool Open(QString* error) {
        if (d.size() < 20 || d[0] != 'Y' || d[1] != 'B') return Fail(error, QStringLiteral("not a little-endian BYAML file"));
        const quint32 keys = U32(4), root = U32(16), paths = U32(12);
        if (!ReadKeys(keys)) return Fail(error, QStringLiteral("unreadable key table"));
        // version 1 files have a path table before the root; files without one have the root in its place
        root_ = Container(root) ? root : paths;
        if (!Container(root_)) return Fail(error, QStringLiteral("no root node"));
        return true;
    }
    Node Root() const { return {d[root_] == char(0xc1) ? 0xc1 : 0xc0, root_}; }

    /// A dictionary's value by key.
    Node Get(Node dict, const char* key) const {
        if (!dict || dict.type != 0xc1) return {};
        const int k = keys.value(QByteArray(key), -1);
        if (k < 0) return {};
        const quint32 n = U32(dict.at) >> 8;
        for (quint32 i = 0; i < n; ++i) {
            const qsizetype e = dict.at + 4 + 8 * qsizetype(i);
            if (e + 8 > d.size()) return {};
            if ((U32(e) & 0xffffff) == quint32(k)) return Value(quint8(d[e + 3]), e + 4);
        }
        return {};
    }
    quint32 Size(Node array) const { return array && array.type == 0xc0 ? U32(array.at) >> 8 : 0; }
    Node At(Node array, quint32 i) const {
        const quint32 n = Size(array);
        if (i >= n) return {};
        const qsizetype types = array.at + 4, values = array.at + 4 + ((qsizetype(n) + 3) & ~qsizetype(3));
        if (values + 4 * qsizetype(n) > d.size()) return {};
        return Value(quint8(d[types + i]), values + 4 * qsizetype(i));
    }

    std::optional<float> Float(Node v) const {
        if (v.type == 0xd2) { float f; quint32 u = U32(v.at); std::memcpy(&f, &u, 4); return f; }
        if (v.type == 0xd1) return float(qint32(U32(v.at)));
        return std::nullopt;
    }
    std::optional<int> Int(Node v) const {
        if (v.type == 0xd1 || v.type == 0xd3) return int(qint32(U32(v.at)));
        if (v.type == 0xd2) return int(*Float(v));
        return std::nullopt;
    }
    /// Writes a number in place, keeping the value's own type (float or int).
    void Set(Node v, float x) {
        quint32 u;
        if (v.type == 0xd2) std::memcpy(&u, &x, 4);
        else if (v.type == 0xd1 || v.type == 0xd3) u = quint32(qint32(std::lround(x)));
        else return;
        for (int b = 0; b < 4; ++b) d[v.at + b] = char((u >> (8 * b)) & 0xff);
    }

private:
    static bool Fail(QString* error, const QString& why) {
        if (error) *error = why;
        return false;
    }
    quint32 U32(qsizetype at) const {
        if (at < 0 || at + 4 > d.size()) return 0;
        quint32 v;
        std::memcpy(&v, d.constData() + at, 4);
        return v;
    }
    bool Container(quint32 at) const { return at > 0 && at < quint32(d.size()) && (d[at] == char(0xc0) || d[at] == char(0xc1)); }
    bool ReadKeys(quint32 at) {
        if (at == 0 || at + 8 > quint32(d.size()) || d[at] != char(0xc2)) return false;
        const quint32 n = U32(at) >> 8;
        if (at + 8 + 4ull * n > quint32(d.size())) return false;
        for (quint32 i = 0; i < n; ++i) {
            const qsizetype s = at + U32(at + 4 + 4 * qsizetype(i));
            const qsizetype end = d.indexOf('\0', s);
            if (s >= d.size() || end < 0) return false;
            keys.insert(d.mid(s, end - s), int(i));
        }
        return true;
    }
    Node Value(quint8 type, qsizetype at) const {
        if (type == 0xc0 || type == 0xc1) {
            const quint32 off = U32(at);
            return Container(off) && quint8(d[off]) == type ? Node{type, off} : Node{};
        }
        return {type, at};
    }

    QByteArray& d;
    QHash<QByteArray, int> keys;
    quint32 root_ = 0;
};

struct Vec { float x = 0, y = 0, z = 0; };

std::optional<Vec> Position(const Byaml& b, Byaml::Node point) {
    const auto t = b.Get(point, "Translate");
    const auto x = b.Float(b.Get(t, "X")), y = b.Float(b.Get(t, "Y")), z = b.Float(b.Get(t, "Z"));
    if (!x || !y || !z) return std::nullopt;
    return Vec{*x, *y, *z};
}

} // namespace

QByteArray FinishLineCamera(const QByteArray& map, QString* error) {
    QByteArray d = map;
    Byaml b(d);
    if (!b.Open(error)) return {};
    const auto root = b.Root();
    const auto lap = b.Get(root, "LapPath");
    // the finish line: the lap path point with LapCheck 0
    std::optional<std::pair<quint32, quint32>> line;
    for (quint32 p = 0; p < b.Size(lap) && !line; ++p) {
        const auto points = b.Get(b.At(lap, p), "PathPt");
        for (quint32 q = 0; q < b.Size(points); ++q)
            if (b.Int(b.Get(b.At(points, q), "LapCheck")) == 0) { line = std::make_pair(p, q); break; }
    }
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return QByteArray();
    };
    if (!line) return fail(QStringLiteral("the track's map has no finish line"));
    auto point = [&](std::pair<quint32, quint32> at) { return b.At(b.Get(b.At(lap, at.first), "PathPt"), at.second); };
    auto next = [&](std::pair<quint32, quint32> at) -> std::optional<std::pair<quint32, quint32>> {
        const auto n = b.At(b.Get(point(at), "NextPt"), 0);
        const auto path = b.Int(b.Get(n, "PathId")), pt = b.Int(b.Get(n, "PtId"));
        if (!path || !pt || *path < 0 || *pt < 0) return std::nullopt;
        return std::make_pair(quint32(*path), quint32(*pt));
    };
    const auto start = Position(b, point(*line));
    if (!start) return fail(QStringLiteral("the finish line has no position"));
    // walk kStretch along the lap path: the camera looks along the straight line from the finish line to there
    Vec cur = *start, ahead = *start;
    auto at = *line;
    float walked = 0;
    for (int steps = 0; steps < 256; ++steps) {
        const auto n = next(at);
        const auto np = n ? Position(b, point(*n)) : std::nullopt;
        if (!np) break;
        const float seg = std::sqrt((np->x - cur.x) * (np->x - cur.x) + (np->y - cur.y) * (np->y - cur.y) + (np->z - cur.z) * (np->z - cur.z));
        if (seg > 0 && walked + seg >= kStretch) {
            const float f = (kStretch - walked) / seg;
            ahead = {cur.x + (np->x - cur.x) * f, cur.y + (np->y - cur.y) * f, cur.z + (np->z - cur.z) * f};
            break;
        }
        walked += seg;
        cur = ahead = *np;
        at = *n;
    }
    const float dx = ahead.x - start->x, dz = ahead.z - start->z, flat = std::hypot(dx, dz);
    if (flat < 1.f) return fail(QStringLiteral("the lap path does not lead away from the finish line"));
    const Vec aim{dx / flat, 0, dz / flat};
    const Vec eye{start->x + aim.x * kPastLine, start->y + kHeight, start->z + aim.z * kPastLine};
    const Vec look{start->x + aim.x * kLookDistance, start->y + (ahead.y - start->y) * kLookDistance / flat + kHeight * 0.35f,
                   start->z + aim.z * kLookDistance};

    const auto camera = b.At(b.Get(root, "IntroCamera"), 0);
    const auto from = b.Int(b.Get(camera, "Camera_Path")), to = b.Int(b.Get(camera, "Camera_AtPath"));
    const auto paths = b.Get(root, "Path");
    if (!camera || !from || !to || *from < 0 || *to < 0 || quint32(*from) >= b.Size(paths) || quint32(*to) >= b.Size(paths))
        return fail(QStringLiteral("the track has no intro camera"));
    // both of the camera's paths: every point at the same place, one unit apart along the road (never a path of length zero)
    auto place = [&](int path, const Vec& p) {
        const auto points = b.Get(b.At(paths, quint32(path)), "PathPt");
        for (quint32 i = 0; i < b.Size(points); ++i) {
            const Vec q{p.x + aim.x * float(i), p.y, p.z + aim.z * float(i)};
            const auto pt = b.At(points, i);
            const auto t = b.Get(pt, "Translate");
            b.Set(b.Get(t, "X"), q.x), b.Set(b.Get(t, "Y"), q.y), b.Set(b.Get(t, "Z"), q.z);
            const auto controls = b.Get(pt, "ControlPoints");
            for (quint32 c = 0; c < b.Size(controls); ++c) {
                const auto cp = b.At(controls, c);
                b.Set(b.Get(cp, "X"), q.x), b.Set(b.Get(cp, "Y"), q.y), b.Set(b.Get(cp, "Z"), q.z);
            }
        }
        return b.Size(points) > 0;
    };
    if (!place(*from, eye) || !place(*to, look)) return fail(QStringLiteral("the intro camera's paths are empty"));
    b.Set(b.Get(camera, "Fovy"), 55.f);
    b.Set(b.Get(camera, "Fovy2"), 55.f);
    // the picture is taken 75 frames after the loading screen: the camera must still be the first one then
    if (b.Int(b.Get(camera, "CameraTime")).value_or(0) < 300) b.Set(b.Get(camera, "CameraTime"), 300.f);
    return d;
}

QByteArray Script() {
    QByteArray out;
    for (int f = 300; f < 9000; f += 60)
        for (int k = 0; k < 4; ++k) out += QByteArray::number(f + k) + " KEY_A 0;0 0;0\n";
    return out;
}

QString PhotoMapPath(const QString& slot) { return QStringLiteral("Course/%1/photo/course_muunt.byaml").arg(slot); }

} // namespace CoursePhoto
