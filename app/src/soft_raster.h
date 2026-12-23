// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher's small software rasterizer (no GPU): perspective triangles into a float target with a depth buffer. What a pixel
// looks like is up to the caller's shading function, so the Mii preview and the kart pictures share the triangle code but not the look.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <QImage>
#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

namespace SoftRaster {

struct Mesh {
    std::vector<std::array<float, 3>> pos, normal;
    std::vector<std::array<float, 2>> uv, uv1, uv2; ///< uv1, uv2: more texture coordinates (baked shadows, emblem), may be empty
    std::vector<std::array<float, 4>> tangent;      ///< xyz + handedness, may be empty
    std::vector<std::array<float, 3>> bitangent;    ///< may be empty (then from the normal, tangent and handedness)
    std::vector<uint32_t> index;                 ///< triangles
    bool Empty() const { return index.empty(); }
};

struct Target {
    int w, h;
    std::vector<float> depth;
    std::vector<float> rgba; ///< straight alpha, 0..1
    Target(int width, int height)
        : w(width), h(height), depth(static_cast<size_t>(width) * height, 1e30f), rgba(static_cast<size_t>(width) * height * 4, 0.0f) {}
    /// RGBA8888 picture of the target (straight alpha).
    QImage Image() const {
        QImage out(w, h, QImage::Format_RGBA8888);
        for (int y = 0; y < h; ++y) {
            uchar* d = out.scanLine(y);
            const float* s = &rgba[static_cast<size_t>(y) * w * 4];
            for (int i = 0; i < w * 4; ++i) d[i] = static_cast<uchar>(std::clamp(s[i], 0.0f, 1.0f) * 255.0f + 0.5f);
        }
        return out;
    }
};

/// What the shading function gets for one pixel. Directions are in world space (after `model`), normalised.
struct Fragment {
    QVector3D normal, tangent, bitangent, world;
    float u = 0, v = 0, u1 = 0, v1 = 0, u2 = 0, v2 = 0;
};

/// How a draw writes: `blend` puts the colour over what is there without writing depth.
struct Pass {
    bool blend = false;
    bool two_sided = true; ///< back faces get their normal turned towards the viewer
    float depth_bias = 0.0f;
};

/// Draws `mesh` (moved by `model`) with `view_proj`. `shade(const Fragment&, float rgba[4]) -> bool` gives a pixel's straight-alpha
/// colour; false skips the pixel (cut-out).
template <class Shade>
void Draw(Target& t, const Mesh& mesh, const QMatrix4x4& model, const QMatrix4x4& view_proj, const Pass& pass, Shade&& shade) {
    if (mesh.Empty()) return;
    struct V {
        float x, y, z, iw;
        QVector3D n, tg, bt, wp;
        float hand, u, v, u1, v1, u2, v2;
    };
    const QMatrix4x4 mvp = view_proj * model;
    const QMatrix3x3 nm = model.normalMatrix();
    const float* d = nm.constData(); // column-major
    const auto normal = [d](const float* n) {
        return QVector3D(d[0] * n[0] + d[3] * n[1] + d[6] * n[2], d[1] * n[0] + d[4] * n[1] + d[7] * n[2], d[2] * n[0] + d[5] * n[1] + d[8] * n[2]);
    };
    std::vector<V> vs(mesh.pos.size());
    for (size_t i = 0; i < mesh.pos.size(); ++i) {
        const QVector4D p = mvp * QVector4D(mesh.pos[i][0], mesh.pos[i][1], mesh.pos[i][2], 1.0f);
        const float iw = p.w() > 1e-6f ? 1.0f / p.w() : 0.0f;
        V& v = vs[i];
        v.x = (p.x() * iw * 0.5f + 0.5f) * static_cast<float>(t.w);
        v.y = (0.5f - p.y() * iw * 0.5f) * static_cast<float>(t.h);
        v.z = p.z() * iw, v.iw = iw;
        v.wp = model.map(QVector3D(mesh.pos[i][0], mesh.pos[i][1], mesh.pos[i][2]));
        v.n = i < mesh.normal.size() ? normal(mesh.normal[i].data()) : QVector3D(0, 0, 1);
        if (i < mesh.tangent.size()) {
            const float* tg = mesh.tangent[i].data();
            v.tg = model.mapVector(QVector3D(tg[0], tg[1], tg[2]));
            v.hand = tg[3] < 0 ? -1.0f : 1.0f;
        } else v.tg = QVector3D(), v.hand = 1.0f;
        v.bt = i < mesh.bitangent.size() ? model.mapVector(QVector3D(mesh.bitangent[i][0], mesh.bitangent[i][1], mesh.bitangent[i][2])) : QVector3D();
        v.u = i < mesh.uv.size() ? mesh.uv[i][0] : 0.0f, v.v = i < mesh.uv.size() ? mesh.uv[i][1] : 0.0f;
        v.u1 = i < mesh.uv1.size() ? mesh.uv1[i][0] : 0.0f, v.v1 = i < mesh.uv1.size() ? mesh.uv1[i][1] : 0.0f;
        v.u2 = i < mesh.uv2.size() ? mesh.uv2[i][0] : 0.0f, v.v2 = i < mesh.uv2.size() ? mesh.uv2[i][1] : 0.0f;
    }
    Fragment f;
    for (size_t i = 0; i + 2 < mesh.index.size(); i += 3) {
        if (mesh.index[i] >= vs.size() || mesh.index[i + 1] >= vs.size() || mesh.index[i + 2] >= vs.size()) continue;
        const V& a = vs[mesh.index[i]];
        const V& b = vs[mesh.index[i + 1]];
        const V& c = vs[mesh.index[i + 2]];
        if (a.iw == 0 || b.iw == 0 || c.iw == 0) continue;
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(area) < 1e-6f) continue;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(t.w - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(t.h - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
                const float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const float z = w0 * a.z + w1 * b.z + w2 * c.z - pass.depth_bias;
                const size_t at = static_cast<size_t>(y) * t.w + x;
                if (z >= t.depth[at]) continue;
                const float p0 = w0 * a.iw, p1 = w1 * b.iw, p2 = w2 * c.iw, ps = 1.0f / (p0 + p1 + p2);
                f.normal = ((a.n * p0 + b.n * p1 + c.n * p2) * ps).normalized();
                bool flip = false;
                if (pass.two_sided && f.normal.z() < 0) f.normal = -f.normal, flip = true;
                f.tangent = ((a.tg * p0 + b.tg * p1 + c.tg * p2) * ps);
                if (!f.tangent.isNull()) {
                    f.tangent = (f.tangent - f.normal * QVector3D::dotProduct(f.normal, f.tangent)).normalized();
                    const QVector3D bt = (a.bt * p0 + b.bt * p1 + c.bt * p2) * ps;
                    f.bitangent = !bt.isNull() ? (bt - f.normal * QVector3D::dotProduct(f.normal, bt)).normalized() * (flip ? -1.0f : 1.0f)
                                               : QVector3D::crossProduct(f.normal, f.tangent) * (a.hand * (flip ? -1.0f : 1.0f));
                } else f.bitangent = QVector3D();
                f.world = (a.wp * p0 + b.wp * p1 + c.wp * p2) * ps;
                f.u = (a.u * p0 + b.u * p1 + c.u * p2) * ps, f.v = (a.v * p0 + b.v * p1 + c.v * p2) * ps;
                f.u1 = (a.u1 * p0 + b.u1 * p1 + c.u1 * p2) * ps, f.v1 = (a.v1 * p0 + b.v1 * p1 + c.v1 * p2) * ps;
                f.u2 = (a.u2 * p0 + b.u2 * p1 + c.u2 * p2) * ps, f.v2 = (a.v2 * p0 + b.v2 * p1 + c.v2 * p2) * ps;
                float s[4] = {1, 1, 1, 1};
                if (!shade(static_cast<const Fragment&>(f), s)) continue;
                float* o = &t.rgba[at * 4];
                if (pass.blend) {
                    const float alpha = s[3], da = o[3], oa = alpha + da * (1 - alpha);
                    if (oa <= 0) continue;
                    for (int k = 0; k < 3; ++k) o[k] = (s[k] * alpha + o[k] * da * (1 - alpha)) / oa;
                    o[3] = oa;
                } else {
                    o[0] = s[0], o[1] = s[1], o[2] = s[2], o[3] = 1.0f;
                    t.depth[at] = z;
                }
            }
        }
    }
}

/// Bilinear texture read (RGBA8888, straight alpha), coordinates repeat. Out: 0..1 RGBA (colour weighted by alpha, then divided).
inline void Sample(const QImage& tex, float u, float v, float out[4]) {
    const int tw = tex.width(), th = tex.height();
    if (tw <= 0 || th <= 0) {
        out[0] = out[1] = out[2] = out[3] = 1.0f;
        return;
    }
    u -= std::floor(u), v -= std::floor(v);
    const float fx = u * static_cast<float>(tw) - 0.5f, fy = v * static_cast<float>(th) - 0.5f;
    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    const float ax = fx - static_cast<float>(ix), ay = fy - static_cast<float>(iy);
    const uchar* bits = tex.constBits();
    const qsizetype stride = tex.bytesPerLine();
    float acc[4] = {0, 0, 0, 0};
    const auto add = [&](int sx, int sy, float w) {
        sx = (sx % tw + tw) % tw, sy = (sy % th + th) % th;
        const uchar* s = bits + sy * stride + sx * 4;
        const float sa = s[3] / 255.0f * w;
        acc[0] += s[0] / 255.0f * sa, acc[1] += s[1] / 255.0f * sa, acc[2] += s[2] / 255.0f * sa, acc[3] += sa;
    };
    add(ix, iy, (1 - ax) * (1 - ay)), add(ix + 1, iy, ax * (1 - ay)), add(ix, iy + 1, (1 - ax) * ay), add(ix + 1, iy + 1, ax * ay);
    out[3] = acc[3];
    if (acc[3] > 1e-6f)
        for (int k = 0; k < 3; ++k) out[k] = acc[k] / acc[3];
    else out[0] = out[1] = out[2] = 0;
}

} // namespace SoftRaster
