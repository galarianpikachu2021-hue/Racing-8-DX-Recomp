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
// gain = 1 + (peak / paper - 1) * lift(excess in stops). Nothing outside the 3D scene is touched: the HUD (found by
// comparing against the 3D image before the HUD was drawn), menus, fades and wipes drawn over the scene stay at paper white.
layout(set = 0, binding = 0) uniform sampler2D final_img; // the finished frame, HUD included
layout(set = 0, binding = 1) uniform sampler2D clean_img; // the 3D image before the HUD (mask_ok 1), or the HUD amount in .r (2)
layout(set = 0, binding = 2) uniform sampler2D lut_img;   // the tonemap's table coordinate (rgb) and table green (a)
layout(push_constant) uniform P {
    vec4 rect;        // destination rectangle in pixels: x, y, w, h
    float paper;      // nits of SDR white
    float peak;       // nits of the brightest highlight
    float mask_ok;    // 1: clean_img is this frame's HUD-less copy (1.25: in linear light); 2: clean_img.r is the HUD amount; 0: no mask
    float expand;     // 0..1, fades the highlights in and out over a few frames (loading screens, menus)
    float strength;   // how far highlights rise to the peak: 0 = none (the SDR picture in HDR10), 0.3 subtle, 0.6 natural, 1.2 strong
    float vivid;      // 1: deeper mid-tones and more saturation (the look before v0.2.6)
    float lut_ok;     // 1: lut_img is this frame's table coordinate
    float lut_offset; // the table coordinate of a black scene (half a texel of the table)
} p;
layout(location = 0) in vec2 uv;
layout(location = 1) flat in float fade; // a white fade over the whole picture (see hdr.vert)
layout(location = 0) out vec4 out_color;

const float kSceneColour = 0.3; // how much of the scene's own colour a fully lifted highlight gets back
const float kColourRoom = 1.12;  // one channel may pass the peak by this much before scaling back (at most 11% less light)
const float kWideColour = 0.5;   // 0 = Rec.709 colours, 1 = the same values read as Display P3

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
    // SDR screens show games at gamma 2.2; the exact sRGB curve lifts the darks and greys out their colours in HDR.
    vec3 lin = pow(c, vec3(2.2));
    if (p.vivid > 0.5) {
        lin = srgb_to_linear(c);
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
        // Counted in stops, as the eye sees brightness, so a lamp, its glow and the sun keep different brightnesses. (Rising straight
        // to the peak put nearly half of all highlights at the display's limit: flat white patches.)
        float r = max(p.peak / p.paper, 1.0);
        float stops = log2(max(h, 0.85) / 0.85) / log2((p.strength > 1.0 ? 8.0 : 20.0) / 0.85);
        float lift = pow(clamp(stops, 0.0, 1.0), 1.2) * (p.strength < 0.5 ? 0.6 : 1.0);
        gain = 1.0 + (r - 1.0) * lift;
        // Only where this pixel is still what the tonemap drew: not where the HUD, a wipe, a fade or a menu is drawn over it
        // (those must not light up with the scene's brightness behind them: the "white blobs" during transitions). The table's
        // output is linear; the picture is the same values sRGB-encoded (checked on dumps: median difference under 0.01).
        float drawn_over = smoothstep(0.05, 0.15, abs(c.g - linear_to_srgb(q.a)));
        float ui = 0.0;
        if (p.mask_ok > 1.5) {
            // A generated frame: its table coordinates moved with it (interp.comp); blending two frames bends the green twin a
            // little at moving edges, which must not switch the highlight off. The HUD amount says all there is to know.
            ui = texture(clean_img, t).r;
            drawn_over = 0.0;
        } else if (p.mask_ok > 0.5) {
            vec3 k = texture(clean_img, t).rgb;
            // The game's tonemap target holds linear light, the finished frame is sRGB-encoded: same encoding before comparing.
            // (Comparing them as they are took nearly the whole picture for HUD and kept many highlights dark.)
            if (p.mask_ok > 1.1) k = vec3(linear_to_srgb(k.r), linear_to_srgb(k.g), linear_to_srgb(k.b));
            vec3 d = abs(c - k);
            ui = smoothstep(0.02, 0.06, max(d.r, max(d.g, d.b)));
        }
        gain = mix(1.0, gain, p.expand * (1.0 - max(drawn_over, ui)) * (1.0 - smoothstep(0.03, 0.2, fade)));
        // The table bleaches bright colours (neon, flames, coloured lamps) to near white on its way to its end. Brightening that
        // white alone looks washed out, so a lifted pixel also gets part of the scene's own colour back, at the same luminance.
        const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
        vec3 scene = max(q.rgb - p.lut_offset, vec3(0.0));
        float ys = dot(scene, luma);
        if (ys > 1e-4 && r > 1.0) {
            float lifted = clamp((gain - 1.0) / (r - 1.0), 0.0, 1.0);
            // Colour costs brightness once one channel reaches the peak: only as much as keeps the channels near it.
            vec3 d = scene * (dot(lin, luma) / ys) - lin;
            vec3 room = max(vec3(kColourRoom * p.peak / (p.paper * gain)) - lin, vec3(0.0)) / max(d, vec3(1e-4));
            float fit = min(room.r, min(room.g, room.b));
            lin += d * min(kSceneColour * lifted, fit);
        }
    }
    vec3 nits = lin * p.paper * gain;
    // A strongly coloured highlight can pass the peak in one channel: scale it down as a whole, so its hue stays.
    float top = max(nits.r, max(nits.g, nits.b));
    if (top > p.peak) nits *= p.peak / top;
    const mat3 to2020 = mat3(0.627404, 0.069097, 0.016391,
                             0.329283, 0.919540, 0.088013,
                             0.043313, 0.011362, 0.895595);
    // Display P3 -> Rec.2020: reading the game's colours part of the way as P3 makes them a little richer (white and greys stay
    // the same, nothing clips). "Highlights: Off (SDR picture)" with the game's colours keeps the plain Rec.709 ones.
    const mat3 p3_to2020 = mat3(0.753833, 0.045744, -0.001210,
                                0.198597, 0.941777, 0.017602,
                                0.047570, 0.012479, 0.983609);
    float wide = (p.strength > 0.0 || p.vivid > 0.5) ? kWideColour : 0.0;
    out_color = vec4(pq(mix(to2020 * nits, p3_to2020 * nits, wide)), 1.0);
}
