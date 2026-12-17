#ifndef MIDP_M3G_INTERNAL_H
#define MIDP_M3G_INTERNAL_H

#include "midp_m3g_imports.h"
#include "m3g_compat.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace m3g {

constexpr int32_t Q16_ONE = 1 << 16;
constexpr int32_t RCP_LUT_SIZE = 512;
constexpr int32_t VCACHE_SIZE = 4096;

extern uint32_t g_rcp_q20[RCP_LUT_SIZE];
extern uint16_t g_inv_q15[256];

struct Vec4 {
    int64_t x, y, z, w;
};

struct ClipVert {
    Vec4 c;
    int32_t u_q16;
    int32_t v_q16;
    uint8_t r, g, b;
};

struct ScreenVert {
    int64_t w;            /* positive clip-space W (>= w_near) */
    int64_t uq, vq;       /* perspective-weighted U*q>>8, V*q>>8 (filled per triangle) */
    int32_t q24;          /* normalized 1/W in Q24 (256..16777216) */
    int32_t sx_q4, sy_q4; /* Q28.4 subpixel screen coords (16 units = 1 px) */
    int32_t z16;          /* clamped 16..65519 depth */
    int32_t u_q16;
    int32_t v_q16;
    uint8_t r, g, b;
    uint8_t clipped;
    uint8_t outcode;
};

struct EdgeDDA {
    int64_t uq, duq;
    int64_t vq, dvq;
    int32_t q24, dq24;
    int64_t x, dx;        /* Q47.16 */
    int32_t z, dz;        /* Q16.8 */
    int32_t u, du;        /* Q16.16 */
    int32_t v, dv;        /* Q16.16 */
    int32_t r, dr;        /* Q8.16 */
    int32_t g, dg;        /* Q8.16 */
    int32_t b, db;        /* Q8.16 */
};

struct TriGrads {
    int64_t duq, dvq;
    int32_t dz;
    int32_t du, dv;
    int32_t dq24;
    int32_t dr, dg, db;
    bool flat_rgb;
    bool gray_rgb;
    bool valid;
};

struct ChunkUVZ {
    int32_t count;
    int32_t z, dz;
    int32_t u, du;
    int32_t v, dv;
};

struct ChunkRGB {
    int32_t r, dr;
    int32_t g, dg;
    int32_t b, db;
    bool flat_rgb;
    bool gray_rgb;
};

struct RasterParams;
using ChunkFn = void (*)(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);

struct RasterParams {
    MidpImage *dst;
    uint16_t *zbuf;
    int32_t zbuf_w;
    int32_t zbuf_h;
    int32_t cx0;
    int32_t cx1;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    const MidpTexMip *mip;
    ChunkFn chunk_fn;
    int32_t tex_w;
    int32_t tex_h;
    uint32_t w_mask;
    uint32_t h_mask;
    int32_t w_shift;
    int32_t blend_mode;
    bool has_tex;
    bool tex_pot;
    bool need_rgb;
    bool z_test;
    bool z_write;
    bool clamp_s;
    bool clamp_t;
    bool use_colorkey;
    uint8_t mip_max;
    int32_t fast_path; /* 0=general, 1..7=PoT repeat, 8..9=PoT clamp ZRW, 10=PoT ADD, 11=PoT clamp alpha ZRO */
    int32_t prof_fp0_idx;
};

struct Prof3DFp0Sig {
    int32_t tex_w;
    int32_t tex_h;
    int32_t blend;
    uint8_t amode;
    uint8_t clamp;
    uint8_t need_rgb;
    uint8_t z_test;
    uint8_t z_write;
    uint8_t vcol;
    uint8_t lgt;
    uint32_t calls;
    uint32_t tris;
    uint32_t px;
};

struct Prof3D {
    uint32_t win_start_ms;
    uint32_t binds;
    uint32_t clear_ms;
    uint32_t bg_ms;
    uint32_t fp_ms[12];
    uint32_t fp_calls[12];
    uint32_t fp_tris[12];
    uint32_t fp_vis_tris[12];
    uint32_t fp_px[12];
    uint32_t spans;
    uint32_t chunks;
    uint32_t persp_chunks;
    uint32_t affine_chunks;
    uint32_t vcol_draws;
    uint32_t white_vcol_draws;
    uint32_t mip_hits[4];
    uint32_t z_pass_px;
    uint32_t z_fail_px;
    uint32_t chunks_all_zfail;
    uint32_t z_chunks_checked;
    Prof3DFp0Sig fp0_sigs[8];
    int32_t fp0_sig_count;
};

extern int32_t g_prof3d_mode;
extern Prof3D g_prof3d;

void prof3d_init();
void prof3d_maybe_flush();
int32_t prof3d_record_fp0(const RasterParams &rp, uint8_t amode, bool has_vcol, bool has_light, uint32_t tris);

struct Context3D {
    int32_t target_handle = 0;
    int32_t vp_x = 0, vp_y = 0, vp_w = 240, vp_h = 320;
    int32_t proj[16] = {};
    int32_t view[16] = {};
    uint32_t ambient_rgb = 0x404040u;
    uint32_t dir_rgb = 0xFFFFFFu;
    int32_t light_dx = 0, light_dy = Q16_ONE, light_dz = 0;
    bool lighting_enabled = false;
    uint16_t *zbuf = nullptr;
    int32_t zbuf_w = 0, zbuf_h = 0;
};

extern Context3D g_ctx;

/* Fixed-point & division-free reciprocal helpers */
static inline int64_t div_step64_q20(int64_t diff, int32_t denom, uint32_t inv20) {
    if (denom < RCP_LUT_SIZE) {
        if (diff > (1LL << 41) || diff < -(1LL << 41)) {
            return ((diff >> 10) * static_cast<int64_t>(inv20)) >> 10;
        }
        return (diff * static_cast<int64_t>(inv20)) >> 20;
    }
    return diff / denom;
}

/* Division-free perspective UV recovery from interpolated (uq, vq, q24) via CLZ + 1 NR step */
static inline void eval_persp_uv(int64_t uq, int64_t vq, int32_t q24, int32_t &out_u, int32_t &out_v) {
    uint32_t q32 = (q24 > 1) ? static_cast<uint32_t>(q24) : 1u;
    int lz = __builtin_clz(q32);
    uint32_t qn = (lz >= 16) ? (q32 << (lz - 16)) : (q32 >> (16 - lz));
    uint32_t x0 = g_inv_q15[(qn - 32768u) >> 7];
    uint32_t two_m = (1u << 31) - qn * x0;
    int64_t inv_qn = static_cast<int64_t>((static_cast<uint64_t>(x0) * two_m) >> 30);
    int rsh = 30 - lz;
    if (rsh >= 0) {
        out_u = static_cast<int32_t>((uq * inv_qn) >> rsh);
        out_v = static_cast<int32_t>((vq * inv_qn) >> rsh);
    } else {
        out_u = static_cast<int32_t>((uq * inv_qn) << (-rsh));
        out_v = static_cast<int32_t>((vq * inv_qn) << (-rsh));
    }
}

static inline int32_t mul_rcp20(int64_t diff, uint32_t inv20) {
    return static_cast<int32_t>((diff * static_cast<int64_t>(inv20)) >> 20);
}

/* Returns floor(2^(61 - lz) / d) (~30-bit accuracy via CLZ + LUT + 2 NR steps, zero division) */
static inline uint32_t rcp_q30(uint32_t d, int &out_lz) {
    int lz = __builtin_clz(d);
    out_lz = lz;
    uint32_t dn31 = d << lz;
    uint64_t x = static_cast<uint64_t>(g_inv_q15[(dn31 >> 23) - 256u]) << 15;
    uint64_t two_m = (2ULL << 30) - ((static_cast<uint64_t>(dn31) * x) >> 31);
    x = (x * two_m) >> 30;
    two_m = (2ULL << 30) - ((static_cast<uint64_t>(dn31) * x) >> 31);
    x = (x * two_m) >> 30;
    return static_cast<uint32_t>(x);
}

/* Computes (num << extra_sh) / d using inv_q30 = rcp_q30(d, lz) with zero 64-bit divisions. */
static inline int64_t mul_rcp_q30_sh_s64(int64_t num, int extra_sh, uint32_t inv_q30, int lz) {
    bool neg = (num < 0);
    uint64_t u = neg ? static_cast<uint64_t>(-num) : static_cast<uint64_t>(num);
    int rsh = 61 - lz - extra_sh;
    uint64_t q;
    if (u < (1ULL << 33)) {
        q = (u * inv_q30) >> rsh;
    } else {
        uint64_t hi = u >> 32;
        uint64_t lo = u & 0xFFFFFFFFULL;
        uint64_t inv = inv_q30;
        int rsh_hi = rsh - 32;
        uint64_t term_hi = (rsh_hi >= 0) ? ((hi * inv) >> rsh_hi) : ((hi * inv) << (-rsh_hi));
        q = term_hi + ((lo * inv) >> rsh);
    }
    return neg ? -static_cast<int64_t>(q) : static_cast<int64_t>(q);
}

static inline void mat4_mul(const int32_t *a, const int32_t *b, int32_t *out) {
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            int64_t acc = 0;
            for (int k = 0; k < 4; k++) {
                acc += static_cast<int64_t>(a[k * 4 + r]) * b[c * 4 + k];
            }
            out[c * 4 + r] = static_cast<int32_t>(acc >> 16);
        }
    }
}

static inline Vec4 mat4_xform(const int32_t *m, int32_t x, int32_t y, int32_t z) {
    Vec4 v;
    v.x = ((static_cast<int64_t>(m[0]) * x + static_cast<int64_t>(m[4]) * y + static_cast<int64_t>(m[8]) * z) >> 16) + static_cast<int64_t>(m[12]);
    v.y = ((static_cast<int64_t>(m[1]) * x + static_cast<int64_t>(m[5]) * y + static_cast<int64_t>(m[9]) * z) >> 16) + static_cast<int64_t>(m[13]);
    v.z = ((static_cast<int64_t>(m[2]) * x + static_cast<int64_t>(m[6]) * y + static_cast<int64_t>(m[10]) * z) >> 16) + static_cast<int64_t>(m[14]);
    v.w = ((static_cast<int64_t>(m[3]) * x + static_cast<int64_t>(m[7]) * y + static_cast<int64_t>(m[11]) * z) >> 16) + static_cast<int64_t>(m[15]);
    return v;
}

/* Pixel & texel helpers */
static inline uint16_t pack_565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

static inline uint16_t blend_rgb565_a8(uint16_t fg, uint16_t bg, uint8_t a) {
    return midp_blend_rgb565_a8(fg, bg, a);
}

static inline uint16_t scale_rgb565_a8(uint16_t c, uint8_t a) {
    uint32_t a5 = (static_cast<uint32_t>(a) + 4u) >> 3;
    if (a5 == 0u) return 0u;
    if (a5 >= 32u) return c;
    uint32_t grb = (static_cast<uint32_t>(c) | (static_cast<uint32_t>(c) << 16)) & 0x07E0F81Fu;
    uint32_t res = ((grb * a5) >> 5) & 0x07E0F81Fu;
    return static_cast<uint16_t>(res | (res >> 16));
}

static inline uint16_t add_sat_565(uint16_t bg, uint16_t fg) {
    uint32_t r = (bg & 0xF800u) + (fg & 0xF800u);
    if (r > 0xF800u) r = 0xF800u;
    uint32_t g = (bg & 0x07E0u) + (fg & 0x07E0u);
    if (g > 0x07E0u) g = 0x07E0u;
    uint32_t b = (bg & 0x001Fu) + (fg & 0x001Fu);
    if (b > 0x001Fu) b = 0x001Fu;
    return static_cast<uint16_t>(r | g | b);
}

static inline uint16_t swar_modulate_565(uint16_t tc, uint32_t scale5) {
    uint32_t grb = (static_cast<uint32_t>(tc) | (static_cast<uint32_t>(tc) << 16)) & 0x07E0F81Fu;
    uint32_t res = ((grb * scale5) >> 5) & 0x07E0F81Fu;
    return static_cast<uint16_t>(res | (res >> 16));
}

static inline void fill_span_565(uint16_t *dst, int32_t count, uint16_t c565) {
    midp_fill_span_565(dst, count, c565);
}

static inline uint32_t clamp_q8_u8(int32_t v) {
    uint32_t c = static_cast<uint32_t>(v >> 8);
    if (c > 255u) c = (v < 0) ? 0u : 255u;
    return c;
}

static inline uint16_t modulate_rgb565_rgb8(uint16_t tc, uint32_t cr, uint32_t cg, uint32_t cb) {
    uint32_t r = (((tc >> 11) & 0x1Fu) * cr) >> 8;
    uint32_t g = (((tc >> 5) & 0x3Fu) * cg) >> 8;
    uint32_t b = ((tc & 0x1Fu) * cb) >> 8;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

static inline uint32_t pot_texel_idx_repeat(
    int32_t u, int32_t v, uint32_t w_mask, uint32_t v_rshift, uint32_t h_mask_sh) {
    return ((static_cast<uint32_t>(v) >> v_rshift) & h_mask_sh) |
           (static_cast<uint32_t>(u >> 16) & w_mask);
}

static inline uint32_t pot_texel_idx_clamped(
    int32_t u, int32_t v, uint32_t w_mask, uint32_t h_mask, int32_t w_shift,
    bool clamp_s, bool clamp_t) {
    int32_t tx = u >> 16;
    int32_t ty = v >> 16;
    if (clamp_s) {
        if (static_cast<uint32_t>(tx) > w_mask) tx = (tx < 0) ? 0 : static_cast<int32_t>(w_mask);
    } else {
        tx = static_cast<int32_t>(static_cast<uint32_t>(tx) & w_mask);
    }
    if (clamp_t) {
        if (static_cast<uint32_t>(ty) > h_mask) ty = (ty < 0) ? 0 : static_cast<int32_t>(h_mask);
    } else {
        ty = static_cast<int32_t>(static_cast<uint32_t>(ty) & h_mask);
    }
    return (static_cast<uint32_t>(ty) << w_shift) | static_cast<uint32_t>(tx);
}

static inline bool chunk_uv_in_bounds(
    int32_t u, int32_t du, int32_t v, int32_t dv, int32_t count,
    uint32_t w_mask, uint32_t h_mask) {
    int32_t u0 = u >> 16, u1 = (u + du * (count - 1)) >> 16;
    int32_t v0 = v >> 16, v1 = (v + dv * (count - 1)) >> 16;
    return static_cast<uint32_t>(u0) <= w_mask && static_cast<uint32_t>(u1) <= w_mask &&
           static_cast<uint32_t>(v0) <= h_mask && static_cast<uint32_t>(v1) <= h_mask;
}

static inline void resolve_mip(
    const RasterParams &rp,
    int32_t &u, int32_t &du, int32_t &v, int32_t &dv,
    const uint16_t *&tex_px, const uint8_t *&tex_alpha,
    uint32_t &w_mask, uint32_t &h_mask, int32_t &w_shift) {
    tex_px = rp.tex_px;
    tex_alpha = rp.tex_alpha;
    w_mask = rp.w_mask;
    h_mask = rp.h_mask;
    w_shift = rp.w_shift;
    int lvl = 0;
    if (rp.mip_max > 0u && rp.mip != nullptr) {
        int32_t adu = (du >= 0) ? du : -du;
        int32_t adv = (dv >= 0) ? dv : -dv;
        uint32_t step_i = static_cast<uint32_t>(adu > adv ? adu : adv) >> 16;
        lvl = (step_i >= 6u) ? 3 : ((step_i >= 3u) ? 2 : ((step_i >= 2u) ? 1 : 0));
        if (lvl > static_cast<int>(rp.mip_max)) lvl = static_cast<int>(rp.mip_max);
        if (lvl > 0) {
            const MidpTexMip *m = rp.mip;
            if (m->rgb565[lvl - 1] != nullptr &&
                (!tex_alpha || (rp.use_colorkey && !rp.need_rgb) || m->alpha[lvl - 1] != nullptr)) {
                tex_px = m->rgb565[lvl - 1];
                tex_alpha = m->alpha[lvl - 1];
                w_mask = static_cast<uint32_t>(m->w[lvl - 1] - 1);
                h_mask = static_cast<uint32_t>(m->h[lvl - 1] - 1);
                w_shift -= lvl;
                u >>= lvl; du >>= lvl;
                v >>= lvl; dv >>= lvl;
            } else {
                lvl = 0;
            }
        }
    }
    if (__builtin_expect(g_prof3d_mode != 0, 0)) {
        g_prof3d.mip_hits[lvl]++;
    }
}

/* Cross-TU functions */
void ensure_rcp_lut();
void ensure_zbuf(int32_t w, int32_t h);
void ensure_tex_mip(MidpImage *tex);
void compute_mvp_and_w_near(const void *model_q16, int32_t *out_mvp, int64_t &out_w_near);

void chunk_fp1_opaque_zrw(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp2_cutout_zrw(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp3_opaque_noz(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp4_opaque_zro(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp5_alpha_zro(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp6_alpha_zrw(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp8_clamp_opaque(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp10_add(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void chunk_fp11_clamp_alpha_zro(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st);
void draw_affine_chunk_rgb(const RasterParams &rp, uint16_t *fb_row, uint16_t *zb_row,
                           int32_t x_start, const ChunkUVZ &st, const ChunkRGB &rgb);

void raster_triangle(const RasterParams &rp, int32_t cy0, int32_t cy1,
                     ScreenVert v0, ScreenVert v1, ScreenVert v2);

} // namespace m3g

#endif /* MIDP_M3G_INTERNAL_H */
