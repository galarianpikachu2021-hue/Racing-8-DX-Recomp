#version 450
// HDR10 (PQ, Rec.2020) present pass.
//
// The game grades its picture with a 3D colour table (LUT) at the end of its tonemap: out = LUT(scene * scale + offset). The
// table clamps at its edge, so every part of the scene brighter than the table's range (the sun, sparks, boost flames, chrome
// glints) comes out as the same SDR white: those are the "crushed highlights" of SDR in HDR. The engine draws the tonemap a
// second time with a twin of its shader that writes the table coordinate instead of the table's colour (lut_img: rgb = the
// coordinate, unclamped, above 1 = past the table's end; a = the table's green (linear), to see whether something was drawn over).
//
// Here the game's own SDR colour is kept as it is (its grading, hues and mid-tones), shown with SDR white at paper white,
// and only the parts of the scene past the end of the table are made brighter, smoothly, up to the display's peak:
// gain = 1 + (peak / paper - 1) * (1 - exp(-strength * f(excess))). Nothing outside the 3D scene is touched: the HUD (found by
// comparing against the 3D image before the HUD was drawn), menus, fades and wipes drawn over the scene stay at paper white.
layout(set = 0, binding = 0) uniform sampler2D final_img; // the finished frame, HUD included
layout(set = 0, binding = 1) uniform sampler2D clean_img; // the 3D image before the HUD (mask_ok 1), or the HUD amount in .r (2)
layout(set = 0, binding = 2) uniform sampler2D lut_img;   // the tonemap's table coordinate (rgb) and table green (a)
layout(push_constant) uniform P {
    vec4 rect;        // destination rectangle in pixels: x, y, w, h
    float paper;      // nits of SDR white
    float peak;       // nits of the brightest highlight
    float mask_ok;    // 1: clean_img is this frame's HUD-less copy; 2: clean_img.r is the HUD amount; 0: no mask
    float expand;     // 0..1, fades the highlights in and out over a few frames (loading screens, menus)
    float strength;   // how fast highlights rise to the peak: 0 = none (the SDR picture in HDR10)
    float vivid;      // 1: deeper mid-tones and more saturation (the look before v0.2.6)
    float lut_ok;     // 1: lut_img is this frame's table coordinate
    float lut_offset; // the table coordinate of a black scene (half a texel of the table)
} p;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_color;

vec3 srgb_to_linear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}
float linear_to_srgb(float v) {
    v = clamp(v, 0.0, 1.0);
    return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
}
vec3 pq(vec3 nits) {
    vec3 y = pow(clamp(nits / 10000.0, 0.0, 1.0), vec3(0.1593017578125));
    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375));
}
void main() {
    vec2 px = gl_FragCoord.xy;
    vec2 t = (px - p.rect.xy) / p.rect.zw;
    if (t.x < 0.0 || t.y < 0.0 || t.x >= 1.0 || t.y >= 1.0) {
        out_color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3 c = texture(final_img, t).rgb;
    vec3 lin = srgb_to_linear(c);
    if (p.vivid > 0.5) {
        lin = pow(max(lin, vec3(0.0)), vec3(1.25));
        float yl = dot(lin, vec3(0.2126, 0.7152, 0.0722));
        lin = max(mix(vec3(yl), lin, 1.12), vec3(0.0));
    }
    float gain = 1.0;
    if (p.lut_ok > 0.5 && p.strength > 0.0 && p.expand > 0.0) {
        vec4 q = texture(lut_img, t);
        // How far past the table's end the brightest channel is, relative to the table's range (1 = at the end). Highlights
        // start a little before the end, where the game's own curve already flattens them.
        float m = max(q.r, max(q.g, q.b));
        float h = (m - p.lut_offset) / max(1.0 - p.lut_offset, 1e-3);
        float e = max(h - 0.85, 0.0);
        float f = e * e / (e + 0.25); // starts flat (no visible edge where the expansion begins), then grows linearly
        float r = max(p.peak / p.paper, 1.0);
        gain = 1.0 + (r - 1.0) * (1.0 - exp(-p.strength * f));
        // Only where this pixel is still what the tonemap drew: not where the HUD, a wipe, a fade or a menu is drawn over it
        // (those must not light up with the scene's brightness behind them: the "white blobs" during transitions). The table's
        // output is linear; the picture is the same values sRGB-encoded (checked on dumps: median difference under 0.01).
        float drawn_over = smoothstep(0.05, 0.15, abs(c.g - linear_to_srgb(q.a)));
        float ui = 0.0;
        if (p.mask_ok > 1.5) {
            ui = texture(clean_img, t).r;
        } else if (p.mask_ok > 0.5) {
            vec3 d = abs(c - texture(clean_img, t).rgb);
            ui = smoothstep(0.004, 0.02, max(d.r, max(d.g, d.b)));
        }
        gain = mix(1.0, gain, p.expand * (1.0 - max(drawn_over, ui)));
    }
    vec3 nits = lin * p.paper * gain;
    const mat3 to2020 = mat3(0.627404, 0.069097, 0.016391,
                             0.329283, 0.919540, 0.088013,
                             0.043313, 0.011362, 0.895595);
    out_color = vec4(pq(to2020 * nits), 1.0);
}
