#include "midp_m3g_internal.h"

namespace m3g {

static inline int32_t ceil_pixel_center_q4(int32_t v_q4) {
    int32_t s = v_q4 + 7;
    return (s >= 0) ? (s >> 4) : -(((-s) + 15) >> 4);
}

static inline int32_t ceil_pixel_center_q16(int64_t x_q16) {
    int64_t s = x_q16 + 32767LL;
    return static_cast<int32_t>((s >= 0) ? (s >> 16) : -(((-s) + 65535LL) >> 16));
}

static inline void edge_init(EdgeDDA &e, const ScreenVert &a, const ScreenVert &b,
                             int32_t dy_q4, int32_t y_first, bool has_tex, bool persp, bool need_rgb) {
    uint32_t inv = 0u;
    uint32_t inv_q30 = 0u;
    int inv_lz = 0;
    const bool small = (dy_q4 < RCP_LUT_SIZE);
    if (small) {
        inv = g_rcp_q20[dy_q4];
        e.dx = (static_cast<int64_t>(b.sx_q4 - a.sx_q4) * static_cast<int64_t>(inv)) >> 4;
        e.dz = static_cast<int32_t>((static_cast<int64_t>(b.z16 - a.z16) * static_cast<int64_t>(inv)) >> 8);
    } else {
        inv_q30 = rcp_q30(static_cast<uint32_t>(dy_q4), inv_lz);
        e.dx = mul_rcp_q30_sh_s64(static_cast<int64_t>(b.sx_q4 - a.sx_q4), 16, inv_q30, inv_lz);
        e.dz = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(b.z16 - a.z16), 12, inv_q30, inv_lz));
    }
    int64_t pre_q4 = (static_cast<int64_t>(y_first) << 4) + 8LL - static_cast<int64_t>(a.sy_q4);
    e.x = (static_cast<int64_t>(a.sx_q4) << 12) + ((e.dx * pre_q4) >> 4);
    e.z = (a.z16 << 8) + static_cast<int32_t>((static_cast<int64_t>(e.dz) * pre_q4) >> 4);
    if (persp) {
        if (small) {
            e.duq = div_step64_q20((b.uq - a.uq) << 4, dy_q4, inv);
            e.dvq = div_step64_q20((b.vq - a.vq) << 4, dy_q4, inv);
            e.dq24 = mul_rcp20((static_cast<int64_t>(b.q24) - static_cast<int64_t>(a.q24)) << 4, inv);
        } else {
            e.duq = mul_rcp_q30_sh_s64(b.uq - a.uq, 4, inv_q30, inv_lz);
            e.dvq = mul_rcp_q30_sh_s64(b.vq - a.vq, 4, inv_q30, inv_lz);
            e.dq24 = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(b.q24) - static_cast<int64_t>(a.q24), 4, inv_q30, inv_lz));
        }
        e.uq = a.uq + ((e.duq * pre_q4) >> 4);
        e.vq = a.vq + ((e.dvq * pre_q4) >> 4);
        e.q24 = a.q24 + static_cast<int32_t>((static_cast<int64_t>(e.dq24) * pre_q4) >> 4);
        e.u = e.v = e.du = e.dv = 0;
    } else if (has_tex) {
        if (small) {
            e.du = mul_rcp20((static_cast<int64_t>(b.u_q16) - static_cast<int64_t>(a.u_q16)) << 4, inv);
            e.dv = mul_rcp20((static_cast<int64_t>(b.v_q16) - static_cast<int64_t>(a.v_q16)) << 4, inv);
        } else {
            e.du = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(b.u_q16) - static_cast<int64_t>(a.u_q16), 4, inv_q30, inv_lz));
            e.dv = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(b.v_q16) - static_cast<int64_t>(a.v_q16), 4, inv_q30, inv_lz));
        }
        e.u = a.u_q16 + static_cast<int32_t>((static_cast<int64_t>(e.du) * pre_q4) >> 4);
        e.v = a.v_q16 + static_cast<int32_t>((static_cast<int64_t>(e.dv) * pre_q4) >> 4);
        e.uq = e.vq = e.duq = e.dvq = 0;
        e.q24 = e.dq24 = 0;
    } else {
        e.u = e.v = e.du = e.dv = 0;
        e.uq = e.vq = e.duq = e.dvq = 0;
        e.q24 = e.dq24 = 0;
    }
    if (need_rgb) {
        if (small) {
            e.dr = static_cast<int32_t>(static_cast<int64_t>(static_cast<int32_t>(b.r) - a.r) * static_cast<int64_t>(inv));
            e.dg = static_cast<int32_t>(static_cast<int64_t>(static_cast<int32_t>(b.g) - a.g) * static_cast<int64_t>(inv));
            e.db = static_cast<int32_t>(static_cast<int64_t>(static_cast<int32_t>(b.b) - a.b) * static_cast<int64_t>(inv));
        } else {
            e.dr = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(static_cast<int32_t>(b.r) - a.r), 20, inv_q30, inv_lz));
            e.dg = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(static_cast<int32_t>(b.g) - a.g), 20, inv_q30, inv_lz));
            e.db = static_cast<int32_t>(mul_rcp_q30_sh_s64(static_cast<int64_t>(static_cast<int32_t>(b.b) - a.b), 20, inv_q30, inv_lz));
        }
        e.r = (static_cast<int32_t>(a.r) << 16) + static_cast<int32_t>((static_cast<int64_t>(e.dr) * pre_q4) >> 4);
        e.g = (static_cast<int32_t>(a.g) << 16) + static_cast<int32_t>((static_cast<int64_t>(e.dg) * pre_q4) >> 4);
        e.b = (static_cast<int32_t>(a.b) << 16) + static_cast<int32_t>((static_cast<int64_t>(e.db) * pre_q4) >> 4);
    } else {
        e.r = e.g = e.b = 255 << 16;
        e.dr = e.dg = e.db = 0;
    }
}

static inline void edge_advance(EdgeDDA &e, int32_t steps, bool has_tex, bool persp, bool need_rgb) {
    if (steps <= 0) return;
    e.x += e.dx * steps;
    e.z += e.dz * steps;
    if (persp) {
        e.uq += e.duq * steps;
        e.vq += e.dvq * steps;
        e.q24 += e.dq24 * steps;
    } else if (has_tex) {
        e.u += e.du * steps;
        e.v += e.dv * steps;
    }
    if (need_rgb) {
        e.r += e.dr * steps;
        e.g += e.dg * steps;
        e.b += e.db * steps;
    }
}

static inline void edge_step(EdgeDDA &e, bool has_tex, bool persp, bool need_rgb) {
    e.x += e.dx;
    e.z += e.dz;
    if (persp) {
        e.uq += e.duq;
        e.vq += e.dvq;
        e.q24 += e.dq24;
    } else if (has_tex) {
        e.u += e.du;
        e.v += e.dv;
    }
    if (need_rgb) {
        e.r += e.dr;
        e.g += e.dg;
        e.b += e.db;
    }
}

static inline void emit_chunk(const RasterParams &rp, uint16_t *fb_row, uint16_t *zb_row,
                              int32_t x, const ChunkUVZ &st, const ChunkRGB &rgb, bool is_persp) {
    if (__builtin_expect(g_prof3d_mode != 0, 0)) {
        g_prof3d.chunks++;
        if (is_persp) g_prof3d.persp_chunks++;
        else g_prof3d.affine_chunks++;
        g_prof3d.fp_px[rp.fast_path] += static_cast<uint32_t>(st.count);
        if (rp.fast_path == 0 && rp.prof_fp0_idx >= 0) {
            g_prof3d.fp0_sigs[rp.prof_fp0_idx].px += static_cast<uint32_t>(st.count);
        }
        if (g_prof3d_mode >= 2 && rp.z_test && zb_row && st.count > 0 && (x + st.count) <= rp.zbuf_w) {
            int32_t cz = st.z;
            uint32_t pass = 0u, fail = 0u;
            for (int32_t k = 0; k < st.count; k++) {
                uint16_t zval = static_cast<uint16_t>(cz < 0 ? 0 : (cz >> 8));
                if (zval <= zb_row[x + k]) pass++;
                else fail++;
                cz += st.dz;
            }
            g_prof3d.z_pass_px += pass;
            g_prof3d.z_fail_px += fail;
            g_prof3d.z_chunks_checked++;
            if (pass == 0u) g_prof3d.chunks_all_zfail++;
        }
    }
    if (rp.chunk_fn != nullptr) {
        rp.chunk_fn(rp, fb_row + x, zb_row ? (zb_row + x) : nullptr, st);
    } else {
        draw_affine_chunk_rgb(rp, fb_row, zb_row, x, st, rgb);
    }
}

static inline void emit_flat_span(
    const RasterParams &rp, uint16_t *fb_row, uint16_t *zb_row, int32_t x_start,
    int32_t rem, int32_t persp_shift, const EdgeDDA *L, bool gray_rgb) {
    int32_t cur_u = 0, cur_v = 0;
    if (rp.has_tex) {
        if (persp_shift != 0) eval_persp_uv(L->uq, L->vq, L->q24, cur_u, cur_v);
        else { cur_u = L->u; cur_v = L->v; }
    }
    ChunkUVZ st { rem, L->z, 0, cur_u, 0, cur_v, 0 };
    ChunkRGB rgb { rp.need_rgb ? (L->r >> 8) : 65280, 0, rp.need_rgb ? (L->g >> 8) : 65280, 0,
                   rp.need_rgb ? (L->b >> 8) : 65280, 0, true, gray_rgb };
    emit_chunk(rp, fb_row, zb_row, x_start, st, rgb, false);
}

static __attribute__((noinline)) void raster_span(
    const RasterParams &rp, int32_t y, int32_t persp_shift,
    const TriGrads &tg, const EdgeDDA &ea, const EdgeDDA &eb) {
    const EdgeDDA *L = &ea;
    const EdgeDDA *R = &eb;
    if (L->x > R->x) {
        L = &eb;
        R = &ea;
    }
    int32_t x_start = ceil_pixel_center_q16(L->x);
    int32_t x_end = ceil_pixel_center_q16(R->x) - 1;
    if (x_start < rp.cx0) x_start = rp.cx0;
    if (x_end >= rp.cx1) x_end = rp.cx1 - 1;
    if (x_start > x_end) return;

    int32_t rem = x_end - x_start + 1;
    if (__builtin_expect(g_prof3d_mode != 0, 0)) {
        g_prof3d.spans++;
    }
    uint16_t *fb_row = rp.dst->rgb565 + static_cast<size_t>(y) * static_cast<size_t>(rp.dst->width);
    uint16_t *zb_row = (rp.zbuf && y < rp.zbuf_h) ? (rp.zbuf + static_cast<size_t>(y) * static_cast<size_t>(rp.zbuf_w)) : nullptr;

    if (rem == 1) {
        emit_flat_span(rp, fb_row, zb_row, x_start, 1, persp_shift, L, tg.gray_rgb);
        return;
    }

    int64_t pre_x_q4 = (((static_cast<int64_t>(x_start) << 16) + 32768LL) - L->x) >> 12;
    if (pre_x_q4 < 0) pre_x_q4 = 0;

    int32_t dz, dr, dg, db, du, dv, dq24;
    int64_t duq, dvq;
    bool flat_rgb;
    const bool gray_rgb = tg.gray_rgb;

    if (tg.valid) {
        dz = tg.dz;
        flat_rgb = tg.flat_rgb;
        dr = tg.dr; dg = tg.dg; db = tg.db;
        du = tg.du; dv = tg.dv;
        duq = tg.duq; dvq = tg.dvq; dq24 = tg.dq24;
    } else {
        int64_t span_q16 = R->x - L->x;
        int32_t span_q4 = (span_q16 >= 4096LL) ? static_cast<int32_t>((span_q16 + 2048LL) >> 12) : 0;
        if (span_q4 <= 0) {
            emit_flat_span(rp, fb_row, zb_row, x_start, rem, persp_shift, L, gray_rgb);
            return;
        }
        uint32_t inv_s = 0u, inv_q30 = 0u;
        int inv_lz = 0;
        const bool small_s = (span_q4 < RCP_LUT_SIZE);
        if (small_s) inv_s = g_rcp_q20[span_q4];
        else inv_q30 = rcp_q30(static_cast<uint32_t>(span_q4), inv_lz);

        auto fstep32 = [&](int64_t diff) -> int32_t {
            return small_s ? mul_rcp20(diff << 4, inv_s)
                           : static_cast<int32_t>(mul_rcp_q30_sh_s64(diff, 4, inv_q30, inv_lz));
        };
        auto fstep64 = [&](int64_t diff) -> int64_t {
            return small_s ? div_step64_q20(diff << 4, span_q4, inv_s)
                           : mul_rcp_q30_sh_s64(diff, 4, inv_q30, inv_lz);
        };

        dz = (rp.fast_path == 3) ? 0 : fstep32(static_cast<int64_t>(R->z) - static_cast<int64_t>(L->z));
        flat_rgb = !rp.need_rgb || (L->r == R->r && L->g == R->g && L->b == R->b);
        dr = flat_rgb ? 0 : fstep32((static_cast<int64_t>(R->r) - static_cast<int64_t>(L->r)) >> 8);
        dg = flat_rgb ? 0 : fstep32((static_cast<int64_t>(R->g) - static_cast<int64_t>(L->g)) >> 8);
        db = flat_rgb ? 0 : fstep32((static_cast<int64_t>(R->b) - static_cast<int64_t>(L->b)) >> 8);
        if (persp_shift != 0) {
            duq = fstep64(R->uq - L->uq);
            dvq = fstep64(R->vq - L->vq);
            dq24 = fstep32(static_cast<int64_t>(R->q24) - static_cast<int64_t>(L->q24));
            du = dv = 0;
        } else if (rp.has_tex) {
            du = fstep32(static_cast<int64_t>(R->u) - static_cast<int64_t>(L->u));
            dv = fstep32(static_cast<int64_t>(R->v) - static_cast<int64_t>(L->v));
            duq = dvq = 0; dq24 = 0;
        } else {
            du = dv = 0; duq = dvq = 0; dq24 = 0;
        }
    }

    int32_t cur_z = L->z + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(dz) * pre_x_q4) >> 4) : 0);
    ChunkRGB rgb;
    if (rp.chunk_fn != nullptr) {
        rgb = { 65280, 0, 65280, 0, 65280, 0, true, true };
    } else {
        rgb.r = rp.need_rgb ? ((L->r >> 8) + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(dr) * pre_x_q4) >> 4) : 0)) : 65280;
        rgb.g = rp.need_rgb ? ((L->g >> 8) + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(dg) * pre_x_q4) >> 4) : 0)) : 65280;
        rgb.b = rp.need_rgb ? ((L->b >> 8) + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(db) * pre_x_q4) >> 4) : 0)) : 65280;
        rgb.dr = dr; rgb.dg = dg; rgb.db = db;
        rgb.flat_rgb = flat_rgb;
        rgb.gray_rgb = gray_rgb;
    }

    if (persp_shift == 0) {
        int32_t cur_u = 0, cur_v = 0;
        if (rp.has_tex) {
            cur_u = L->u + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(du) * pre_x_q4) >> 4) : 0);
            cur_v = L->v + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(dv) * pre_x_q4) >> 4) : 0);
        }
        ChunkUVZ st { rem, cur_z, dz, cur_u, du, cur_v, dv };
        emit_chunk(rp, fb_row, zb_row, x_start, st, rgb, false);
        return;
    }

    /* Quake-style 16/32-pixel perspective-correct subspans (division-free via CLZ + Newton-Raphson) */
    int64_t cur_uq = L->uq + ((pre_x_q4 > 0) ? ((duq * pre_x_q4) >> 4) : 0);
    int64_t cur_vq = L->vq + ((pre_x_q4 > 0) ? ((dvq * pre_x_q4) >> 4) : 0);
    int32_t cur_q24 = L->q24 + ((pre_x_q4 > 0) ? static_cast<int32_t>((static_cast<int64_t>(dq24) * pre_x_q4) >> 4) : 0);

    int32_t u0, v0;
    eval_persp_uv(cur_uq, cur_vq, cur_q24, u0, v0);

    int32_t x = x_start;
    const int32_t step = 1 << persp_shift;
    const int64_t duq_s = duq << persp_shift;
    const int64_t dvq_s = dvq << persp_shift;
    const int32_t dq24_s = dq24 << persp_shift;
    while (rem >= step) {
        cur_uq += duq_s;
        cur_vq += dvq_s;
        cur_q24 += dq24_s;
        int32_t u1, v1;
        eval_persp_uv(cur_uq, cur_vq, cur_q24, u1, v1);
        int32_t du_diff = u1 - u0;
        int32_t dv_diff = v1 - v0;
        int32_t du_sub = (du_diff >= 0) ? (du_diff >> persp_shift) : -((-du_diff) >> persp_shift);
        int32_t dv_sub = (dv_diff >= 0) ? (dv_diff >> persp_shift) : -((-dv_diff) >> persp_shift);
        ChunkUVZ st { step, cur_z, dz, u0, du_sub, v0, dv_sub };
        emit_chunk(rp, fb_row, zb_row, x, st, rgb, true);
        u0 = u1;
        v0 = v1;
        x += step;
        rem -= step;
        cur_z += dz << persp_shift;
        if (!rgb.flat_rgb) {
            rgb.r += dr << persp_shift;
            if (!rgb.gray_rgb) {
                rgb.g += dg << persp_shift;
                rgb.b += db << persp_shift;
            }
        }
    }
    if (rem > 0) {
        cur_uq += duq * rem;
        cur_vq += dvq * rem;
        cur_q24 += dq24 * rem;
        int32_t u1, v1;
        eval_persp_uv(cur_uq, cur_vq, cur_q24, u1, v1);
        uint32_t inv_rem = g_rcp_q20[rem];
        int32_t du_sub = mul_rcp20(static_cast<int64_t>(u1) - static_cast<int64_t>(u0), inv_rem);
        int32_t dv_sub = mul_rcp20(static_cast<int64_t>(v1) - static_cast<int64_t>(v0), inv_rem);
        ChunkUVZ st { rem, cur_z, dz, u0, du_sub, v0, dv_sub };
        emit_chunk(rp, fb_row, zb_row, x, st, rgb, true);
    }
}

static inline int32_t calc_norm_q(int64_t w, int shift, int lshift) {
    int64_t wn = (shift > 0) ? (w >> shift) : (w << lshift);
    if (wn < 16384LL) wn = 16384LL;
    if (wn >= (1LL << 30)) return 1;
    uint32_t w32 = static_cast<uint32_t>(wn);
    int lz = __builtin_clz(w32);
    uint32_t qn = (lz >= 16) ? (w32 << (lz - 16)) : (w32 >> (16 - lz));
    uint32_t x0 = g_inv_q15[(qn - 32768u) >> 7];
    uint32_t two_m = (1u << 31) - qn * x0;
    uint32_t inv_qn = static_cast<uint32_t>((static_cast<uint64_t>(x0) * two_m) >> 30);
    int rsh = 16 - lz;
    uint32_t q = (rsh >= 0) ? (inv_qn >> rsh) : (inv_qn << (-rsh));
    if (q < 1u) q = 1u;
    if (q > 65536u) q = 65536u;
    return static_cast<int32_t>(q);
}

void raster_triangle(const RasterParams &rp, int32_t cy0, int32_t cy1,
                     ScreenVert v0, ScreenVert v1, ScreenVert v2) {
    if (v0.sy_q4 > v1.sy_q4) { ScreenVert t = v0; v0 = v1; v1 = t; }
    if (v1.sy_q4 > v2.sy_q4) { ScreenVert t = v1; v1 = v2; v2 = t; }
    if (v0.sy_q4 > v1.sy_q4) { ScreenVert t = v0; v0 = v1; v1 = t; }

    int32_t total_h_q4 = v2.sy_q4 - v0.sy_q4;
    if (total_h_q4 <= 0) return;

    int32_t y_top = ceil_pixel_center_q4(v0.sy_q4);
    int32_t y_mid = ceil_pixel_center_q4(v1.sy_q4);
    int32_t y_bot = ceil_pixel_center_q4(v2.sy_q4);

    int32_t y_start = y_top < cy0 ? cy0 : y_top;
    int32_t y_end = y_bot > cy1 ? cy1 : y_bot;
    if (y_start >= y_end) return;
    if (__builtin_expect(g_prof3d_mode != 0, 0)) {
        g_prof3d.fp_vis_tris[rp.fast_path]++;
    }

    int64_t w_min = v0.w;
    if (v1.w < w_min) w_min = v1.w;
    if (v2.w < w_min) w_min = v2.w;
    int64_t w_max = v0.w;
    if (v1.w > w_max) w_max = v1.w;
    if (v2.w > w_max) w_max = v2.w;

    int32_t sx_min = v0.sx_q4, sx_max = v0.sx_q4;
    if (v1.sx_q4 < sx_min) sx_min = v1.sx_q4; else if (v1.sx_q4 > sx_max) sx_max = v1.sx_q4;
    if (v2.sx_q4 < sx_min) sx_min = v2.sx_q4; else if (v2.sx_q4 > sx_max) sx_max = v2.sx_q4;
    int32_t tri_w_q4 = sx_max - sx_min;

    int32_t persp_shift = 0;
    if (rp.has_tex && (w_min > 0) &&
        (total_h_q4 > (12 << 4) || tri_w_q4 > (12 << 4)) &&
        ((w_max - w_min) > (w_min >> 3))) {
        /* Steep depth gradients (>= 2x) use 16px subspans; moderate slopes use 32px subspans */
        persp_shift = (w_max >= (w_min << 1)) ? 4 : 5;
    }
    bool persp = (persp_shift != 0);
    if (persp) {
        int shift = 0;
        int64_t wm = w_min;
        while (wm >= 32768LL) { wm >>= 1; shift++; }
        int lshift = 0;
        while (wm < 16384LL) { wm <<= 1; lshift++; }

        int32_t q0 = calc_norm_q(v0.w, shift, lshift);
        int32_t q1 = calc_norm_q(v1.w, shift, lshift);
        int32_t q2 = calc_norm_q(v2.w, shift, lshift);

        v0.q24 = q0 << 8;
        v0.uq = (static_cast<int64_t>(v0.u_q16) * q0) >> 8;
        v0.vq = (static_cast<int64_t>(v0.v_q16) * q0) >> 8;

        v1.q24 = q1 << 8;
        v1.uq = (static_cast<int64_t>(v1.u_q16) * q1) >> 8;
        v1.vq = (static_cast<int64_t>(v1.v_q16) * q1) >> 8;

        v2.q24 = q2 << 8;
        v2.uq = (static_cast<int64_t>(v2.u_q16) * q2) >> 8;
        v2.vq = (static_cast<int64_t>(v2.v_q16) * q2) >> 8;
    }

    TriGrads tg;
    tg.flat_rgb = !rp.need_rgb ||
                  (v0.r == v1.r && v1.r == v2.r &&
                   v0.g == v1.g && v1.g == v2.g &&
                   v0.b == v1.b && v1.b == v2.b);
    tg.gray_rgb = (!rp.need_rgb) ||
                  (v0.r == v0.g && v0.r == v0.b &&
                   v1.r == v1.g && v1.r == v1.b &&
                   v2.r == v2.g && v2.r == v2.b);
    tg.dz = tg.du = tg.dv = tg.dq24 = tg.dr = tg.dg = tg.db = 0;
    tg.duq = tg.dvq = 0;
    tg.valid = false;

    int64_t dx1 = static_cast<int64_t>(v1.sx_q4) - v0.sx_q4;
    int64_t dy1 = static_cast<int64_t>(v1.sy_q4) - v0.sy_q4;
    int64_t dx2 = static_cast<int64_t>(v2.sx_q4) - v0.sx_q4;
    int64_t dy2 = static_cast<int64_t>(v2.sy_q4) - v0.sy_q4;
    int64_t area_q8 = dx1 * dy2 - dx2 * dy1;
    int64_t abs_area = (area_q8 >= 0) ? area_q8 : -area_q8;

    if (abs_area >= 64LL && abs_area <= 0x3FFFFFFFLL) {
        int a_lz;
        uint32_t inv_a = rcp_q30(static_cast<uint32_t>(abs_area), a_lz);
        int64_t s = (area_q8 > 0) ? 1LL : -1LL;
        int64_t dy1s = dy1 * s;
        int64_t dy2s = dy2 * s;
        if (rp.fast_path != 3) {
            int64_t num_z = static_cast<int64_t>(v1.z16 - v0.z16) * dy2s -
                            static_cast<int64_t>(v2.z16 - v0.z16) * dy1s;
            tg.dz = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_z, 12, inv_a, a_lz));
        }
        if (persp) {
            int64_t num_uq = (v1.uq - v0.uq) * dy2s - (v2.uq - v0.uq) * dy1s;
            int64_t num_vq = (v1.vq - v0.vq) * dy2s - (v2.vq - v0.vq) * dy1s;
            int64_t num_q = static_cast<int64_t>(v1.q24 - v0.q24) * dy2s -
                            static_cast<int64_t>(v2.q24 - v0.q24) * dy1s;
            tg.duq = mul_rcp_q30_sh_s64(num_uq, 4, inv_a, a_lz);
            tg.dvq = mul_rcp_q30_sh_s64(num_vq, 4, inv_a, a_lz);
            tg.dq24 = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_q, 4, inv_a, a_lz));
        } else if (rp.has_tex) {
            int64_t num_u = static_cast<int64_t>(v1.u_q16 - v0.u_q16) * dy2s -
                            static_cast<int64_t>(v2.u_q16 - v0.u_q16) * dy1s;
            int64_t num_v = static_cast<int64_t>(v1.v_q16 - v0.v_q16) * dy2s -
                            static_cast<int64_t>(v2.v_q16 - v0.v_q16) * dy1s;
            tg.du = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_u, 4, inv_a, a_lz));
            tg.dv = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_v, 4, inv_a, a_lz));
        }
        if (!tg.flat_rgb) {
            int64_t num_r = static_cast<int64_t>(static_cast<int32_t>(v1.r) - v0.r) * dy2s -
                            static_cast<int64_t>(static_cast<int32_t>(v2.r) - v0.r) * dy1s;
            tg.dr = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_r, 12, inv_a, a_lz));
            if (tg.gray_rgb) {
                tg.dg = tg.dr;
                tg.db = tg.dr;
            } else {
                int64_t num_g = static_cast<int64_t>(static_cast<int32_t>(v1.g) - v0.g) * dy2s -
                                static_cast<int64_t>(static_cast<int32_t>(v2.g) - v0.g) * dy1s;
                int64_t num_b = static_cast<int64_t>(static_cast<int32_t>(v1.b) - v0.b) * dy2s -
                                static_cast<int64_t>(static_cast<int32_t>(v2.b) - v0.b) * dy1s;
                tg.dg = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_g, 12, inv_a, a_lz));
                tg.db = static_cast<int32_t>(mul_rcp_q30_sh_s64(num_b, 12, inv_a, a_lz));
            }
        }
        tg.valid = true;
    }

    EdgeDDA long_edge;
    edge_init(long_edge, v0, v2, total_h_q4, y_start, rp.has_tex, persp, rp.need_rgb);

    int32_t h1_q4 = v1.sy_q4 - v0.sy_q4;
    int32_t h2_q4 = v2.sy_q4 - v1.sy_q4;
    bool ran_upper = false;
    int32_t y_hi_end = y_mid < y_end ? y_mid : y_end;

    if (h1_q4 > 0 && y_start < y_hi_end) {
        EdgeDDA upper_edge;
        edge_init(upper_edge, v0, v1, h1_q4, y_start, rp.has_tex, persp, rp.need_rgb);
        for (int32_t y = y_start; y < y_hi_end; y++) {
            raster_span(rp, y, persp_shift, tg, long_edge, upper_edge);
            edge_step(long_edge, rp.has_tex, persp, rp.need_rgb);
            edge_step(upper_edge, rp.has_tex, persp, rp.need_rgb);
        }
        ran_upper = true;
    }

    int32_t y_lo_start = (y_start > y_mid) ? y_start : y_mid;
    if (h2_q4 > 0 && y_lo_start < y_end) {
        EdgeDDA lower_edge;
        edge_init(lower_edge, v1, v2, h2_q4, y_lo_start, rp.has_tex, persp, rp.need_rgb);
        int32_t adv = y_lo_start - y_start;
        if (!ran_upper && adv > 0) {
            edge_advance(long_edge, adv, rp.has_tex, persp, rp.need_rgb);
        }
        for (int32_t y = y_lo_start; y < y_end; y++) {
            raster_span(rp, y, persp_shift, tg, long_edge, lower_edge);
            edge_step(long_edge, rp.has_tex, persp, rp.need_rgb);
            edge_step(lower_edge, rp.has_tex, persp, rp.need_rgb);
        }
    }
}

} // namespace m3g
