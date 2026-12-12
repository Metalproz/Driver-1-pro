#version 450
/* Textured fragment: sample raw 1555 VRAM (integer), CLUT-decode per depth,
 * texture window, optional bilinear, texel-0 cutout discard, STP-split discard,
 * PS1 *2-around-0x80 colour modulation. Output alpha = bit15 of the written
 * pixel. Ported verbatim from the GL backend's TEX_FS (usampler2D u_vram = the
 * native R16_UINT raw VRAM mirror). */
layout(location = 0) noperspective in vec2  v_uv;
layout(location = 1) noperspective in vec4  v_col;
layout(location = 2) flat in ivec2 v_tpage;   /* texture page base, VRAM px */
layout(location = 3) flat in ivec2 v_clut;    /* CLUT base, VRAM px */
layout(location = 4) flat in int   v_depth;   /* 0=4bit 1=8bit 2=15bit */
layout(location = 5) flat in int   v_raw;     /* 1 = no colour modulation */
layout(location = 6) flat in ivec4 v_limits;  /* prim uv bounds (inclusive) */
layout(location = 7) smooth in vec2 v_uv_p;   /* perspective-correct UV */
layout(location = 8) flat   in int  v_persp;  /* 1 = use v_uv_p, else affine */
layout(location = 9) flat   in int  v_foot;   /* driver_personal C831 (#347): 1 = texel-footprint filter, 2 = + debug tint */

layout(set = 0, binding = 0) uniform usampler2D u_vram;
/* C334 (driver_personal #106): full-size texture indices (gpu_hires.c), 4 x 4 sub-texels per VRAM texel of the
 * texture area x 512..1023 (4-bit texel x 2048..4095); 255 = none. A 1x1 image = feature off: the VRAM nibble is
 * used exactly as before. Nearest filtering only. */
layout(set = 0, binding = 1) uniform usampler2D u_hires;
const int HR_S = 4;
int g_hsu = -1, g_hsv = 0;   /* sub-texel of the current sample, -1 = no full-size lookup */

layout(push_constant) uniform PC {
    float u_shift;
    float u_xoff;
    float u_xhalf;
    int   u_semipass;   /* 0=all texels, 1=STP=0 only, 2=STP=1 only */
    int   u_maskset;    /* GP0(E6h) set-mask: OR bit15 into output */
    int   u_filter;     /* 1 = bilinear */
    ivec4 u_twin;       /* texture window: mask_x, mask_y, off_x, off_y */
} pc;

layout(location = 0) out vec4 frag;

int vram_at(int x, int y) {
    return int(texelFetch(u_vram, ivec2(x & 1023, y & 511), 0).r);
}
int fetch_texel(int u, int v) {
    u &= 255; v &= 255;
    if ((pc.u_twin.x | pc.u_twin.y) != 0) {
        u = (u & ~(pc.u_twin.x * 8)) | ((pc.u_twin.z & pc.u_twin.x) * 8);
        v = (v & ~(pc.u_twin.y * 8)) | ((pc.u_twin.w & pc.u_twin.y) * 8);
    } else {
        u = clamp(u, v_limits.x, v_limits.z);
        v = clamp(v, v_limits.y, v_limits.w);
    }
    if (v_depth == 0) {
        int px = vram_at(v_tpage.x + (u >> 2), v_tpage.y + v);
        int ix = (px >> ((u & 3) * 4)) & 0xF;
        if (g_hsu >= 0) {
            int x4 = (((v_tpage.x + (u >> 2)) & 1023) << 2) | (u & 3);
            if (x4 >= 2048) {
                int hv = int(texelFetch(u_hires, ivec2((x4 - 2048) * HR_S + g_hsu, ((v_tpage.y + v) & 511) * HR_S + g_hsv), 0).r);
                if (hv != 255) ix = hv;
            }
        }
        return vram_at(v_clut.x + ix, v_clut.y);
    } else if (v_depth == 1) {
        int px = vram_at(v_tpage.x + (u >> 1), v_tpage.y + v);
        return vram_at(v_clut.x + ((px >> ((u & 1) * 8)) & 0xFF), v_clut.y);
    }
    return vram_at(v_tpage.x + u, v_tpage.y + v);
}
vec3 col5(int raw) {
    return vec3(float(raw & 31), float((raw >> 5) & 31), float((raw >> 10) & 31)) / 31.0;
}
void main() {
    int stp; vec3 rgb;
    /* v_persp is 0 for every prim unless [video] perspective_texturing is on
     * AND this prim's packet carried full GTE projection provenance, so the
     * default is the PS1's affine (noperspective) mapping. */
    vec2 uv = (v_persp != 0) ? v_uv_p : v_uv;
    vec2 fdx = dFdx(uv), fdy = dFdy(uv);   /* C831: footprint, taken in uniform control flow (before any discard) */
    if (pc.u_filter == 0) {
        if (v_depth == 0 && textureSize(u_hires, 0).x > 1) {
            g_hsu = clamp(int(fract(uv.x) * float(HR_S)), 0, HR_S - 1);
            g_hsv = clamp(int(fract(uv.y) * float(HR_S)), 0, HR_S - 1);
        }
        int raw = fetch_texel(int(floor(uv.x)), int(floor(uv.y)));
        if (raw == 0) discard;
        rgb = col5(raw);
        stp = (raw >> 15) & 1;
        /* driver_personal C831 (#347): texel-footprint filter (Mods 'Max Quality (PC only)' + PSX_C831_TEXFOOT). Minified
         * pixel (footprint L > 1 VRAM texel; C334 full-size textures use the same VRAM-texel measure, so near cars stay as
         * they are): average 4 nearest samples spread over the pixel's footprint (+-k dFdx +-k dFdy, k ramps 0 -> 1/4 over
         * L 1 -> 1.5; C334 sub-texels per sample). CLUT-exact
         * (colours after the palette lookup); the centre texel above keeps cut-out + STP authority; only texels with the centre's
         * STP bit are averaged, transparent ones skipped (no halos). L <= 1 (magnified / 1:1) = the nearest texel unchanged. */
        if (v_foot != 0) {
            float L = max(length(fdx), length(fdy));
            float k = clamp((L - 1.0) * 2.0, 0.0, 1.0) * 0.25;
            if (k > 0.0) {
                vec3 acc = vec3(0.0); float n = 0.0;
                for (int i = 0; i < 4; i++) {
                    vec2 us = uv + ((i & 1) != 0 ? fdx : -fdx) * k + ((i & 2) != 0 ? fdy : -fdy) * k;
                    if (g_hsu >= 0) {
                        g_hsu = clamp(int(fract(us.x) * float(HR_S)), 0, HR_S - 1);
                        g_hsv = clamp(int(fract(us.y) * float(HR_S)), 0, HR_S - 1);
                    }
                    int c = fetch_texel(int(floor(us.x)), int(floor(us.y)));
                    if (c != 0 && ((c >> 15) & 1) == stp) { acc += col5(c); n += 1.0; }
                }
                if (n > 0.0) rgb = acc / n;
                if (v_foot == 2) rgb = mix(rgb, vec3(1.0, 0.0, 1.0), 2.0 * k);
            }
        }
    } else {
        /* Bilinear, Beetle-PSX formulation: the NEAREST texel is the base
         * (cutout + STP authority), the neighbours lie toward the sub-texel
         * offset and clamp to v_limits. Transparent neighbours are ignored and
         * the colour is renormalised, but a transparent base stays cut out.
         * v_uv is aligned for PS1 top-left point sampling; recenter the
         * bilinear footprint so 1x rect tiles sample their own texels. */
        uv += vec2(pc.u_shift);
        int iu = int(floor(uv.x)), iv = int(floor(uv.y));
        float fx = uv.x - float(iu) - 0.5, fy = uv.y - float(iv) - 0.5;
        int sx = fx < 0.0 ? -1 : 1, sy = fy < 0.0 ? -1 : 1;
        fx = abs(fx); fy = abs(fy);
        int c00 = fetch_texel(iu, iv);
        if (c00 == 0) discard;
        int c10 = fetch_texel(iu + sx, iv);
        int c01 = fetch_texel(iu, iv + sy);
        int c11 = fetch_texel(iu + sx, iv + sy);
        float w00 = (c00 == 0 ? 0.0 : 1.0) * (1.0 - fx) * (1.0 - fy);
        float w10 = (c10 == 0 ? 0.0 : 1.0) * fx * (1.0 - fy);
        float w01 = (c01 == 0 ? 0.0 : 1.0) * (1.0 - fx) * fy;
        float w11 = (c11 == 0 ? 0.0 : 1.0) * fx * fy;
        float opac = w00 + w10 + w01 + w11;
        rgb = (col5(c00) * w00 + col5(c10) * w10 + col5(c01) * w01 + col5(c11) * w11) / opac;
        float stpf = (float((c00 >> 15) & 1) * w00 + float((c10 >> 15) & 1) * w10
                    + float((c01 >> 15) & 1) * w01 + float((c11 >> 15) & 1) * w11) / opac;
        stp = stpf >= 0.5 ? 1 : 0;
    }
    if (pc.u_semipass == 1 && stp == 1) discard;
    if (pc.u_semipass == 2 && stp == 0) discard;
    if (v_raw == 0) rgb = clamp(rgb * v_col.rgb * 2.0, 0.0, 1.0);
    frag = vec4(rgb, (stp == 1 || pc.u_maskset == 1) ? 1.0 : 0.0);
}
