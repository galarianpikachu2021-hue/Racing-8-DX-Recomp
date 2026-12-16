#version 450
// Also estimates a white fade over the whole picture (a race starting out of a loading screen, the end of a race fading out):
// the fragment shader must not lift highlights through it (they would show as blown patches). The game's finished colour is
// compared with what its tonemap table gave, on a grid of mid-tone points (once per vertex, not per pixel); when most of them are
// lighter than the table says, the common amount is the fade.
layout(set = 0, binding = 0) uniform sampler2D final_img;
layout(set = 0, binding = 2) uniform sampler2D lut_img;
layout(push_constant) uniform P {
    vec4 rect;
    float paper;
    float peak;
    float mask_ok;
    float expand;
    float strength;
    float vivid;
    float lut_ok;
    float lut_offset;
} p;
layout(location = 0) out vec2 uv;
layout(location = 1) flat out float fade;
float linear_to_srgb(float v) {
    v = clamp(v, 0.0, 1.0);
    return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
}
void main() {
    vec2 q0 = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    uv = q0;
    gl_Position = vec4(q0 * 2.0 - 1.0, 0.0, 1.0);
    float sum = 0.0, over = 0.0, valid = 0.0;
    if (p.lut_ok > 0.5 && p.strength > 0.0) {
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 14; ++x) {
                vec2 t = vec2((float(x) + 0.5) / 14.0, (float(y) + 0.5) / 8.0);
                vec4 q = textureLod(lut_img, t, 0.0);
                float m = max(q.r, max(q.g, q.b));
                if (q.a < 0.03 || q.a > 0.6 || m > 0.8) continue; // mid-tones only: no black, no clipped table
                float e = linear_to_srgb(q.a);
                float a = (textureLod(final_img, t, 0.0).g - e) / (1.0 - e);
                valid += 1.0;
                if (a > 0.04) { over += 1.0; sum += a; }
            }
        }
    }
    fade = valid >= 20.0 && over > 0.6 * valid ? sum / over : 0.0;
}
