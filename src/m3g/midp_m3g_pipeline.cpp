#include "midp_m3g_internal.h"

namespace m3g {

static ScreenVert g_vcache[VCACHE_SIZE];
static uint32_t g_vcache_stamp[VCACHE_SIZE];
static uint32_t g_vcache_gen = 0;

struct TransformCtx {
    const int32_t *mvp;
    const int32_t *pos;
    const int32_t *uv;
    const uint32_t *col;
    const int16_t *nrm;
    int32_t half_w, half_h;
    int32_t cx, cy;
    int32_t cx0_q4, cx1_q4, cy0_q4, cy1_q4;
    int32_t tex_w, tex_h;
    int64_t w_near;
    bool has_uv;
    bool need_vcolor;
    bool do_light;
    int32_t ldx, ldy, ldz;
    int32_t ar, ag, ab;
    int32_t dr, dg, db;
};

static inline void project_clip_to_screen(const TransformCtx &tc, Vec4 c, ScreenVert &sv) {
    sv.w = c.w;
    sv.uq = sv.vq = 0;
    sv.q24 = 0;
    while (c.w > 0x3FFFFFFFLL) {
        c.x >>= 1; c.y >>= 1; c.z >>= 1; c.w >>= 1;
    }
    int lz;
    uint32_t inv_w = rcp_q30(static_cast<uint32_t>(c.w), lz);
    int rshift = 45 - lz;

    int64_t ndc_x = (c.x * static_cast<int64_t>(inv_w)) >> rshift;
    int64_t ndc_y = (c.y * static_cast<int64_t>(inv_w)) >> rshift;
    int64_t ndc_z = (c.z * static_cast<int64_t>(inv_w)) >> rshift;

    int64_t sx_q4 = (static_cast<int64_t>(tc.cx) << 4) + ((ndc_x * tc.half_w + 2048LL) >> 12);
    int64_t sy_q4 = (static_cast<int64_t>(tc.cy) << 4) - ((ndc_y * tc.half_h + 2048LL) >> 12);
    if (sx_q4 < -262144LL) sx_q4 = -262144LL; else if (sx_q4 > 262144LL) sx_q4 = 262144LL;
    if (sy_q4 < -262144LL) sy_q4 = -262144LL; else if (sy_q4 > 262144LL) sy_q4 = 262144LL;
    sv.sx_q4 = static_cast<int32_t>(sx_q4);
    sv.sy_q4 = static_cast<int32_t>(sy_q4);

    int64_t depth = (ndc_z + Q16_ONE) >> 1; /* 0..Q16_ONE */
    if (depth < 16) depth = 16;
    if (depth > 65519) depth = 65519;
    sv.z16 = static_cast<int32_t>(depth);
    sv.clipped = 0;

    uint8_t oc = 0u;
    if (sv.sx_q4 < tc.cx0_q4) oc |= 1u;
    else if (sv.sx_q4 >= tc.cx1_q4) oc |= 2u;
    if (sv.sy_q4 < tc.cy0_q4) oc |= 4u;
    else if (sv.sy_q4 >= tc.cy1_q4) oc |= 8u;
    sv.outcode = oc;
}

static inline void fill_vert_attrs(const TransformCtx &tc, uint16_t vi,
                                   int32_t &out_u, int32_t &out_v,
                                   uint8_t &out_r, uint8_t &out_g, uint8_t &out_b) {
    if (tc.has_uv) {
        out_u = tc.uv[static_cast<size_t>(vi) * 2u + 0u] * tc.tex_w;
        out_v = tc.uv[static_cast<size_t>(vi) * 2u + 1u] * tc.tex_h;
    } else {
        out_u = 0;
        out_v = 0;
    }

    if (tc.need_vcolor) {
        uint8_t vr = 255, vg = 255, vb = 255;
        if (tc.col) {
            uint32_t vc = tc.col[vi];
            vr = static_cast<uint8_t>((vc >> 16) & 0xFFu);
            vg = static_cast<uint8_t>((vc >> 8) & 0xFFu);
            vb = static_cast<uint8_t>(vc & 0xFFu);
        }
        if (tc.do_light) {
            const int16_t *np = tc.nrm + static_cast<size_t>(vi) * 3u;
            int32_t nx = static_cast<int32_t>(np[0]);
            int32_t ny = static_cast<int32_t>(np[1]);
            int32_t nz = static_cast<int32_t>(np[2]);
            int32_t dot = static_cast<int32_t>(
                (static_cast<int64_t>(nx) * tc.ldx +
                 static_cast<int64_t>(ny) * tc.ldy +
                 static_cast<int64_t>(nz) * tc.ldz) >> 20);
            if (dot < 0) dot = 0;
            if (dot > 255) dot = 255;
            int32_t lr = tc.ar + ((tc.dr * dot) >> 8);
            int32_t lg = tc.ag + ((tc.dg * dot) >> 8);
            int32_t lb = tc.ab + ((tc.db * dot) >> 8);
            if (lr > 255) lr = 255;
            if (lg > 255) lg = 255;
            if (lb > 255) lb = 255;
            vr = static_cast<uint8_t>((vr * lr) >> 8);
            vg = static_cast<uint8_t>((vg * lg) >> 8);
            vb = static_cast<uint8_t>((vb * lb) >> 8);
        }
        out_r = vr; out_g = vg; out_b = vb;
    } else {
        out_r = out_g = out_b = 255;
    }
}

static inline ScreenVert transform_vertex(const TransformCtx &tc, uint16_t vi) {
    ScreenVert sv;
    const int32_t *p = tc.pos + static_cast<size_t>(vi) * 3u;
    Vec4 c = mat4_xform(tc.mvp, p[0], p[1], p[2]);
    if (c.w < tc.w_near) {
        sv.clipped = 1;
        sv.outcode = 0u;
        sv.w = sv.uq = sv.vq = 0;
        sv.q24 = 0;
        sv.sx_q4 = sv.sy_q4 = sv.z16 = sv.u_q16 = sv.v_q16 = 0;
        sv.r = sv.g = sv.b = 255;
        return sv;
    }
    project_clip_to_screen(tc, c, sv);
    fill_vert_attrs(tc, vi, sv.u_q16, sv.v_q16, sv.r, sv.g, sv.b);
    return sv;
}

static inline void emit_screen_triangle(const RasterParams &rp, int32_t cy0, int32_t cy1,
                                        int32_t cx0, int32_t cx1, int32_t cull_mode,
                                        const ScreenVert &v0, const ScreenVert &v1, const ScreenVert &v2) {
    int64_t cross = static_cast<int64_t>(v1.sx_q4 - v0.sx_q4) * (v2.sy_q4 - v0.sy_q4) -
                    static_cast<int64_t>(v1.sy_q4 - v0.sy_q4) * (v2.sx_q4 - v0.sx_q4);
    if (cull_mode == MIDP_3D_CULL_BACK && cross >= 0) return;
    if (cull_mode == MIDP_3D_CULL_FRONT && cross <= 0) return;
    if (cross == 0) return;

    int32_t min_x = v0.sx_q4, max_x = v0.sx_q4;
    if (v1.sx_q4 < min_x) min_x = v1.sx_q4; else if (v1.sx_q4 > max_x) max_x = v1.sx_q4;
    if (v2.sx_q4 < min_x) min_x = v2.sx_q4; else if (v2.sx_q4 > max_x) max_x = v2.sx_q4;
    if (max_x < (cx0 << 4) || min_x >= (cx1 << 4)) return;

    int32_t min_y = v0.sy_q4, max_y = v0.sy_q4;
    if (v1.sy_q4 < min_y) min_y = v1.sy_q4; else if (v1.sy_q4 > max_y) max_y = v1.sy_q4;
    if (v2.sy_q4 < min_y) min_y = v2.sy_q4; else if (v2.sy_q4 > max_y) max_y = v2.sy_q4;
    if (max_y < (cy0 << 4) || min_y >= (cy1 << 4)) return;

    raster_triangle(rp, cy0, cy1, v0, v1, v2);
}

static void clip_and_raster_near(const TransformCtx &tc, const RasterParams &rp,
                                 int32_t cy0, int32_t cy1, int32_t cx0, int32_t cx1,
                                 int32_t cull_mode, uint16_t i0, uint16_t i1, uint16_t i2) {
    uint16_t idx[3] = { i0, i1, i2 };
    ClipVert in_v[3];
    for (int k = 0; k < 3; k++) {
        const int32_t *p = tc.pos + static_cast<size_t>(idx[k]) * 3u;
        in_v[k].c = mat4_xform(tc.mvp, p[0], p[1], p[2]);
        fill_vert_attrs(tc, idx[k], in_v[k].u_q16, in_v[k].v_q16, in_v[k].r, in_v[k].g, in_v[k].b);
    }

    ClipVert out_v[4];
    int out_cnt = 0;
    const int64_t wn = tc.w_near;
    for (int k = 0; k < 3; k++) {
        const ClipVert &a = in_v[k];
        const ClipVert &b = in_v[(k + 1) % 3];
        bool in_a = (a.c.w >= wn);
        bool in_b = (b.c.w >= wn);
        if (in_a) {
            out_v[out_cnt++] = a;
        }
        if (in_a != in_b) {
            int64_t num = wn - a.c.w;
            int64_t denom = b.c.w - a.c.w;
            if (denom < 0) { num = -num; denom = -denom; }
            while (num > 0x7FFFFFFFFFLL) { num >>= 1; denom >>= 1; }
            int64_t t_q24 = (denom > 0) ? ((num << 24) / denom) : 0;
            if (t_q24 < 0) t_q24 = 0;
            if (t_q24 > (1LL << 24)) t_q24 = (1LL << 24);

            ClipVert iv;
            iv.c.x = a.c.x + (((b.c.x - a.c.x) * t_q24) >> 24);
            iv.c.y = a.c.y + (((b.c.y - a.c.y) * t_q24) >> 24);
            iv.c.z = a.c.z + (((b.c.z - a.c.z) * t_q24) >> 24);
            iv.c.w = wn;
            iv.u_q16 = a.u_q16 + static_cast<int32_t>((static_cast<int64_t>(b.u_q16 - a.u_q16) * t_q24) >> 24);
            iv.v_q16 = a.v_q16 + static_cast<int32_t>((static_cast<int64_t>(b.v_q16 - a.v_q16) * t_q24) >> 24);
            iv.r = static_cast<uint8_t>(a.r + (((static_cast<int64_t>(b.r) - a.r) * t_q24) >> 24));
            iv.g = static_cast<uint8_t>(a.g + (((static_cast<int64_t>(b.g) - a.g) * t_q24) >> 24));
            iv.b = static_cast<uint8_t>(a.b + (((static_cast<int64_t>(b.b) - a.b) * t_q24) >> 24));
            out_v[out_cnt++] = iv;
        }
    }
    if (out_cnt < 3) return;

    ScreenVert sv[4];
    for (int k = 0; k < out_cnt; k++) {
        project_clip_to_screen(tc, out_v[k].c, sv[k]);
        sv[k].u_q16 = out_v[k].u_q16;
        sv[k].v_q16 = out_v[k].v_q16;
        sv[k].r = out_v[k].r;
        sv[k].g = out_v[k].g;
        sv[k].b = out_v[k].b;
    }
    emit_screen_triangle(rp, cy0, cy1, cx0, cx1, cull_mode, sv[0], sv[1], sv[2]);
    if (out_cnt == 4) {
        emit_screen_triangle(rp, cy0, cy1, cx0, cx1, cull_mode, sv[0], sv[2], sv[3]);
    }
}

} // namespace m3g

extern "C" {

void midp_3d_draw_triangles(
    void *model_q16,
    void *pos_xyz_q16, int32_t vertex_count,
    void *uv_q16,
    void *colors_argb,
    void *norms_q14,
    void *indices_u16, int32_t index_count,
    int32_t tex_img_handle,
    int32_t blend_mode,
    int32_t cull_mode,
    int32_t z_test,
    int32_t z_write) {
    using namespace m3g;

    ensure_rcp_lut();
    MidpImage *dst = midp_image_slot_mut(g_ctx.target_handle);
    if (!dst || !dst->is_mutable || !pos_xyz_q16 || !indices_u16 || vertex_count <= 0 || index_count < 3)
        return;

    MidpImage *tex = (tex_img_handle > 0) ? midp_image_slot_mut(tex_img_handle) : nullptr;
    const uint16_t *idx = static_cast<const uint16_t *>(indices_u16);

    int32_t mvp[16];
    int64_t w_near;
    compute_mvp_and_w_near(model_q16, mvp, w_near);

    int32_t cy0 = g_ctx.vp_y < 0 ? 0 : g_ctx.vp_y;
    int32_t cy1 = (g_ctx.vp_y + g_ctx.vp_h > dst->height) ? dst->height : (g_ctx.vp_y + g_ctx.vp_h);
    int32_t cx0 = g_ctx.vp_x < 0 ? 0 : g_ctx.vp_x;
    int32_t cx1 = (g_ctx.vp_x + g_ctx.vp_w > dst->width) ? dst->width : (g_ctx.vp_x + g_ctx.vp_w);
    if (cx0 >= cx1 || cy0 >= cy1) return;

    bool prof = midp_profile_enabled();
    bool prof3d = (g_prof3d_mode != 0);
    uint32_t t0 = (prof || prof3d) ? midp_plat_ticks_ms() : 0u;

    RasterParams rp;
    rp.prof_fp0_idx = -1;
    rp.dst = dst;
    rp.zbuf = g_ctx.zbuf;
    rp.zbuf_w = g_ctx.zbuf_w;
    rp.zbuf_h = g_ctx.zbuf_h;
    rp.cx0 = cx0;
    rp.cx1 = cx1;
    rp.has_tex = (tex && tex->rgb565 && tex->width > 0 && tex->height > 0);
    rp.tex_w = rp.has_tex ? tex->width : 0;
    rp.tex_h = rp.has_tex ? tex->height : 0;
    rp.tex_pot = rp.has_tex && ((rp.tex_w & (rp.tex_w - 1)) == 0) && ((rp.tex_h & (rp.tex_h - 1)) == 0);
    rp.w_mask = static_cast<uint32_t>(rp.tex_w - 1);
    rp.h_mask = static_cast<uint32_t>(rp.tex_h - 1);
    rp.w_shift = 0;
    if (rp.tex_pot) {
        while ((1 << rp.w_shift) < rp.tex_w) rp.w_shift++;
    }
    if (rp.has_tex && rp.tex_pot && !tex->is_mutable && tex->tex_mip == nullptr) {
        ensure_tex_mip(tex);
    }
    rp.mip = (rp.has_tex && rp.tex_pot) ? tex->tex_mip : nullptr;
    rp.mip_max = rp.mip ? rp.mip->max_level : 0u;
    rp.use_colorkey = (rp.mip != nullptr && rp.mip->has_colorkey != 0u);
    rp.tex_px = rp.has_tex ? tex->rgb565 : nullptr;
    rp.tex_alpha = rp.has_tex ? tex->alpha : nullptr;
    rp.clamp_s = (blend_mode & 0x100) != 0;
    rp.clamp_t = (blend_mode & 0x200) != 0;
    blend_mode &= 0xFF;

    bool has_nonwhite_light = (g_ctx.lighting_enabled && norms_q14 != nullptr &&
                               (g_ctx.ambient_rgb != 0x00FFFFFFu || g_ctx.dir_rgb != 0u));
    if (blend_mode == MIDP_3D_BLEND_MODULATE && rp.has_tex && colors_argb == nullptr && !has_nonwhite_light) {
        blend_mode = MIDP_3D_BLEND_REPLACE;
    }
    rp.blend_mode = blend_mode;
    rp.need_rgb = !rp.has_tex ||
                  (blend_mode == MIDP_3D_BLEND_MODULATE) ||
                  (blend_mode == MIDP_3D_BLEND_ALPHA && (colors_argb != nullptr || has_nonwhite_light));
    rp.z_test = (z_test != 0);
    rp.z_write = (z_write != 0);
    const bool has_soft_alpha = rp.has_tex && rp.tex_alpha && (tex->alpha_mode == MIDP_ALPHA_8BIT);
    rp.fast_path = 0;
    if (rp.tex_pot && rp.w_shift <= 16) {
        if (blend_mode == MIDP_3D_BLEND_ADD) {
            if (!rp.need_rgb && rp.z_test && rp.zbuf) rp.fast_path = 10;
        } else if (blend_mode != MIDP_3D_BLEND_HALF && blend_mode != MIDP_3D_BLEND_SUB) {
            if (!rp.clamp_s && !rp.clamp_t) {
                if (!rp.need_rgb) {
                    if (!rp.tex_alpha) {
                        if (!rp.z_test && !rp.z_write) rp.fast_path = 3;
                        else if (rp.z_test && rp.z_write && rp.zbuf) rp.fast_path = 1;
                        else if (rp.z_test && !rp.z_write && rp.zbuf) rp.fast_path = 4;
                    } else if (blend_mode == MIDP_3D_BLEND_ALPHA && has_soft_alpha) {
                        if (rp.z_test && !rp.z_write && rp.zbuf) rp.fast_path = 5;
                        else if (rp.z_test && rp.z_write && rp.zbuf) rp.fast_path = 6;
                    } else if (rp.z_test && rp.z_write && rp.zbuf) {
                        rp.fast_path = 2;
                    }
                } else if (blend_mode == MIDP_3D_BLEND_MODULATE && !rp.tex_alpha &&
                           rp.z_test && rp.z_write && rp.zbuf) {
                    rp.fast_path = 7;
                }
            } else if (rp.z_test && rp.zbuf) {
                if (!rp.need_rgb && !rp.tex_alpha && rp.z_write) {
                    rp.fast_path = 8;
                } else if (rp.tex_alpha && blend_mode == MIDP_3D_BLEND_ALPHA) {
                    if (!rp.z_write && !rp.need_rgb) rp.fast_path = 11;
                    else if (rp.z_write) rp.fast_path = 9;
                }
            }
        }
    }
    switch (rp.fast_path) {
        case 1:  rp.chunk_fn = chunk_fp1_opaque_zrw; break;
        case 2:  rp.chunk_fn = chunk_fp2_cutout_zrw; break;
        case 3:  rp.chunk_fn = chunk_fp3_opaque_noz; break;
        case 4:  rp.chunk_fn = chunk_fp4_opaque_zro; break;
        case 5:  rp.chunk_fn = chunk_fp5_alpha_zro; break;
        case 6:  rp.chunk_fn = chunk_fp6_alpha_zrw; break;
        case 8:  rp.chunk_fn = chunk_fp8_clamp_opaque; break;
        case 10: rp.chunk_fn = chunk_fp10_add; break;
        case 11: rp.chunk_fn = chunk_fp11_clamp_alpha_zro; break;
        default: rp.chunk_fn = nullptr; break;
    }

    TransformCtx tc;
    tc.mvp = mvp;
    tc.pos = static_cast<const int32_t *>(pos_xyz_q16);
    tc.uv = static_cast<const int32_t *>(uv_q16);
    tc.col = static_cast<const uint32_t *>(colors_argb);
    tc.nrm = static_cast<const int16_t *>(norms_q14);
    tc.half_w = g_ctx.vp_w >> 1;
    tc.half_h = g_ctx.vp_h >> 1;
    tc.cx = g_ctx.vp_x + tc.half_w;
    tc.cy = g_ctx.vp_y + tc.half_h;
    tc.cx0_q4 = cx0 << 4;
    tc.cx1_q4 = cx1 << 4;
    tc.cy0_q4 = cy0 << 4;
    tc.cy1_q4 = cy1 << 4;
    tc.tex_w = rp.tex_w;
    tc.tex_h = rp.tex_h;
    tc.w_near = w_near;
    tc.has_uv = (tc.uv != nullptr && rp.has_tex);
    tc.need_vcolor = rp.need_rgb;
    tc.do_light = (rp.need_rgb && g_ctx.lighting_enabled && tc.nrm != nullptr);
    if (tc.do_light && model_q16 != nullptr) {
        const int32_t *mm = static_cast<const int32_t *>(model_q16);
        int64_t lx = g_ctx.light_dx;
        int64_t ly = g_ctx.light_dy;
        int64_t lz = g_ctx.light_dz;
        tc.ldx = static_cast<int32_t>(((static_cast<int64_t>(mm[0]) * lx + static_cast<int64_t>(mm[1]) * ly + static_cast<int64_t>(mm[2])  * lz) >> 16) >> 2);
        tc.ldy = static_cast<int32_t>(((static_cast<int64_t>(mm[4]) * lx + static_cast<int64_t>(mm[5]) * ly + static_cast<int64_t>(mm[6])  * lz) >> 16) >> 2);
        tc.ldz = static_cast<int32_t>(((static_cast<int64_t>(mm[8]) * lx + static_cast<int64_t>(mm[9]) * ly + static_cast<int64_t>(mm[10]) * lz) >> 16) >> 2);
    } else {
        tc.ldx = g_ctx.light_dx >> 2;
        tc.ldy = g_ctx.light_dy >> 2;
        tc.ldz = g_ctx.light_dz >> 2;
    }
    tc.ar = static_cast<int32_t>((g_ctx.ambient_rgb >> 16) & 0xFFu);
    tc.ag = static_cast<int32_t>((g_ctx.ambient_rgb >> 8) & 0xFFu);
    tc.ab = static_cast<int32_t>(g_ctx.ambient_rgb & 0xFFu);
    tc.dr = static_cast<int32_t>((g_ctx.dir_rgb >> 16) & 0xFFu);
    tc.dg = static_cast<int32_t>((g_ctx.dir_rgb >> 8) & 0xFFu);
    tc.db = static_cast<int32_t>(g_ctx.dir_rgb & 0xFFu);

    uint32_t gen = ++g_vcache_gen;
    if (gen == 0u) {
        memset(g_vcache_stamp, 0, sizeof(g_vcache_stamp));
        gen = ++g_vcache_gen;
    }

    if (__builtin_expect(prof3d, 0)) {
        if (colors_argb != nullptr) {
            g_prof3d.vcol_draws++;
            const uint32_t *vc = static_cast<const uint32_t *>(colors_argb);
            bool all_white = true;
            for (int32_t vi = 0; vi < vertex_count; vi++) {
                if ((vc[vi] & 0x00FFFFFFu) != 0x00FFFFFFu) {
                    all_white = false;
                    break;
                }
            }
            if (all_white) g_prof3d.white_vcol_draws++;
        }
        if (rp.fast_path == 0) {
            uint8_t amode = (rp.tex_alpha && tex) ? tex->alpha_mode : 0u;
            bool hl = (g_ctx.lighting_enabled && norms_q14 != nullptr);
            rp.prof_fp0_idx = prof3d_record_fp0(
                rp, amode, colors_argb != nullptr, hl, static_cast<uint32_t>(index_count / 3));
        }
    }

    for (int32_t i = 0; i + 2 < index_count; i += 3) {
        uint16_t i0 = idx[i], i1 = idx[i + 1], i2 = idx[i + 2];
        if (i0 >= vertex_count || i1 >= vertex_count || i2 >= vertex_count) continue;

        uint16_t tri[3] = { i0, i1, i2 };
        ScreenVert sv[3];
        int clip_cnt = 0;

        for (int k = 0; k < 3; k++) {
            uint16_t vi = tri[k];
            if (vi < VCACHE_SIZE) {
                if (g_vcache_stamp[vi] != gen) {
                    g_vcache[vi] = transform_vertex(tc, vi);
                    g_vcache_stamp[vi] = gen;
                }
                sv[k] = g_vcache[vi];
            } else {
                sv[k] = transform_vertex(tc, vi);
            }
            if (sv[k].clipped) clip_cnt++;
        }
        if (clip_cnt == 3) continue;
        if (clip_cnt > 0) {
            clip_and_raster_near(tc, rp, cy0, cy1, cx0, cx1, cull_mode, i0, i1, i2);
            continue;
        }
        if ((sv[0].outcode & sv[1].outcode & sv[2].outcode) != 0u) continue;

        emit_screen_triangle(rp, cy0, cy1, cx0, cx1, cull_mode, sv[0], sv[1], sv[2]);
    }
    if (prof || prof3d) {
        uint32_t dt = midp_plat_ticks_ms() - t0;
        if (prof) {
            midp_profile_add_3d(dt, 1u, static_cast<uint32_t>(index_count / 3));
        }
        if (prof3d) {
            g_prof3d.fp_ms[rp.fast_path] += dt;
            g_prof3d.fp_calls[rp.fast_path]++;
            g_prof3d.fp_tris[rp.fast_path] += static_cast<uint32_t>(index_count / 3);
        }
    }
}

} // extern "C"
