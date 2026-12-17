#include "midp_m3g_internal.h"
#include <stdio.h>

namespace m3g {

uint32_t g_rcp_q20[RCP_LUT_SIZE];
uint16_t g_inv_q15[256];
static bool g_rcp_inited = false;

Context3D g_ctx;
int32_t g_prof3d_mode = 0;
Prof3D g_prof3d = {};
static bool g_prof3d_inited = false;

void prof3d_init() {
    if (g_prof3d_inited) return;
    g_prof3d_inited = true;
    const char *env = getenv("MIDP_PROFILE_3D");
    if (env && env[0] != '\0' && env[0] != '0') {
        g_prof3d_mode = (env[0] == '2') ? 2 : 1;
        memset(&g_prof3d, 0, sizeof(g_prof3d));
        g_prof3d.win_start_ms = midp_plat_ticks_ms();
    }
}

int32_t prof3d_record_fp0(const RasterParams &rp, uint8_t amode, bool has_vcol, bool has_light, uint32_t tris) {
    uint8_t cl = static_cast<uint8_t>((rp.clamp_s ? 1u : 0u) | (rp.clamp_t ? 2u : 0u));
    uint8_t nr = rp.need_rgb ? 1u : 0u;
    uint8_t zt = rp.z_test ? 1u : 0u;
    uint8_t zw = rp.z_write ? 1u : 0u;
    uint8_t vc = has_vcol ? 1u : 0u;
    uint8_t lg = has_light ? 1u : 0u;
    for (int32_t i = 0; i < g_prof3d.fp0_sig_count; i++) {
        Prof3DFp0Sig &s = g_prof3d.fp0_sigs[i];
        if (s.tex_w == rp.tex_w && s.tex_h == rp.tex_h && s.blend == rp.blend_mode &&
            s.amode == amode && s.clamp == cl && s.need_rgb == nr && s.z_test == zt &&
            s.z_write == zw && s.vcol == vc && s.lgt == lg) {
            s.calls++;
            s.tris += tris;
            return i;
        }
    }
    if (g_prof3d.fp0_sig_count < 8) {
        int32_t idx = g_prof3d.fp0_sig_count++;
        g_prof3d.fp0_sigs[idx] = {
            rp.tex_w, rp.tex_h, rp.blend_mode, amode, cl, nr, zt, zw, vc, lg, 1u, tris, 0u
        };
        return idx;
    }
    return -1;
}

void prof3d_maybe_flush() {
    if (g_prof3d_mode == 0) return;
    g_prof3d.binds++;
    uint32_t now = midp_plat_ticks_ms();
    uint32_t elapsed = now - g_prof3d.win_start_ms;
    if (elapsed < 2000u) return;

    fprintf(stderr,
            "[PROF3D] elapsed=%ums binds=%u clear=%ums bg=%ums spans=%u chunks=%u(persp=%u,aff=%u) vcol=%u(white=%u) mip=[%u,%u,%u,%u]\n",
            elapsed, g_prof3d.binds, g_prof3d.clear_ms, g_prof3d.bg_ms,
            g_prof3d.spans, g_prof3d.chunks, g_prof3d.persp_chunks, g_prof3d.affine_chunks,
            g_prof3d.vcol_draws, g_prof3d.white_vcol_draws,
            g_prof3d.mip_hits[0], g_prof3d.mip_hits[1], g_prof3d.mip_hits[2], g_prof3d.mip_hits[3]);
    for (int i = 0; i < 12; i++) {
        if (g_prof3d.fp_calls[i] == 0u) continue;
        fprintf(stderr,
                "[PROF3D:FP] path=%d ms=%u calls=%u tris=%u vis=%u px=%u\n",
                i, g_prof3d.fp_ms[i], g_prof3d.fp_calls[i], g_prof3d.fp_tris[i],
                g_prof3d.fp_vis_tris[i], g_prof3d.fp_px[i]);
    }
    for (int32_t i = 0; i < g_prof3d.fp0_sig_count; i++) {
        const Prof3DFp0Sig &s = g_prof3d.fp0_sigs[i];
        fprintf(stderr,
                "[PROF3D:FP0] tex=%dx%d blend=%d amode=%u clamp=%u nrgb=%u zt=%u zw=%u vc=%u lgt=%u calls=%u tris=%u px=%u\n",
                s.tex_w, s.tex_h, s.blend, s.amode, s.clamp, s.need_rgb,
                s.z_test, s.z_write, s.vcol, s.lgt, s.calls, s.tris, s.px);
    }
    if (g_prof3d_mode >= 2) {
        fprintf(stderr,
                "[PROF3D:Z] checked_chunks=%u all_zfail=%u z_pass=%u z_fail=%u\n",
                g_prof3d.z_chunks_checked, g_prof3d.chunks_all_zfail,
                g_prof3d.z_pass_px, g_prof3d.z_fail_px);
    }
    fflush(stderr);
    memset(&g_prof3d, 0, sizeof(g_prof3d));
    g_prof3d.win_start_ms = now;
}

void ensure_rcp_lut() {
    if (g_rcp_inited) return;
    g_rcp_q20[0] = 0;
    for (int32_t i = 1; i < RCP_LUT_SIZE; i++) {
        g_rcp_q20[i] = (1u << 20) / static_cast<uint32_t>(i);
    }
    for (uint32_t i = 0; i < 256u; i++) {
        uint32_t denom = 32768u + (i << 7) + 64u;
        g_inv_q15[i] = static_cast<uint16_t>((1u << 30) / denom);
    }
    g_rcp_inited = true;
}

void ensure_zbuf(int32_t w, int32_t h) {
    if (w <= 0 || h <= 0) return;
    if (g_ctx.zbuf && g_ctx.zbuf_w == w && g_ctx.zbuf_h == h) return;
    free(g_ctx.zbuf);
    g_ctx.zbuf = static_cast<uint16_t *>(malloc(static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint16_t)));
    g_ctx.zbuf_w = w;
    g_ctx.zbuf_h = h;
    if (g_ctx.zbuf) {
        memset(g_ctx.zbuf, 0xFF, static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint16_t));
    }
}

void compute_mvp_and_w_near(const void *model_q16, int32_t *out_mvp, int64_t &out_w_near) {
    int32_t mv[16];
    if (model_q16) {
        mat4_mul(g_ctx.view, static_cast<const int32_t *>(model_q16), mv);
    } else {
        memcpy(mv, g_ctx.view, sizeof(mv));
    }
    mat4_mul(g_ctx.proj, mv, out_mvp);

    int64_t w_near = 256;
    if (g_ctx.proj[11] < -32768 && g_ctx.proj[14] < 0) {
        int64_t cam_near = (-static_cast<int64_t>(g_ctx.proj[14])) >> 1;
        w_near = cam_near >> 1;
        if (w_near < 1024) w_near = 1024;
        if (w_near > 16384) w_near = 16384;
    }
    out_w_near = w_near;
}

static inline uint16_t average_rgb565_n(uint32_t r, uint32_t g, uint32_t b, uint32_t n) {
    if (n == 4u) { r = (r + 2u) >> 2; g = (g + 2u) >> 2; b = (b + 2u) >> 2; }
    else if (n == 2u) { r = (r + 1u) >> 1; g = (g + 1u) >> 1; b = (b + 1u) >> 1; }
    else if (n == 3u) { r = (r * 21846u + 32768u) >> 16; g = (g * 21846u + 32768u) >> 16; b = (b * 21846u + 32768u) >> 16; }
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

void ensure_tex_mip(MidpImage *tex) {
    if (!tex || tex->is_mutable || tex->tex_mip != nullptr) return;
    if (!tex->rgb565 || tex->width <= 0 || tex->height <= 0) return;
    if ((tex->width & (tex->width - 1)) != 0 || (tex->height & (tex->height - 1)) != 0) return;

    MidpTexMip *m = static_cast<MidpTexMip *>(calloc(1, sizeof(MidpTexMip)));
    if (!m) return;

    if (tex->alpha && tex->alpha_mode == MIDP_ALPHA_BITMASK_1BIT) {
        size_t npx = static_cast<size_t>(tex->width) * static_cast<size_t>(tex->height);
        uint16_t *px = tex->rgb565;
        const uint8_t *al = tex->alpha;
        for (size_t i = 0; i < npx; i++) {
            if (al[i] < 128u) {
                px[i] = 0xF81Fu;
            } else if (px[i] == 0xF81Fu) {
                px[i] = 0xF81Eu;
            }
        }
        m->has_colorkey = 1u;
    }

    if (tex->width >= 128 && tex->height >= 128) {
        const uint16_t *src_px = tex->rgb565;
        const uint8_t *src_a = tex->alpha;
        int32_t sw = tex->width;
        int32_t sh = tex->height;
        bool need_alpha = (src_a != nullptr && !m->has_colorkey);

        for (int k = 0; k < 3; k++) {
            int32_t dw = sw >> 1;
            int32_t dh = sh >> 1;
            if (dw < 64 || dh < 64) break;
            size_t dsz = static_cast<size_t>(dw) * static_cast<size_t>(dh);
            uint16_t *dst_px = static_cast<uint16_t *>(malloc(dsz * sizeof(uint16_t)));
            uint8_t *dst_a = need_alpha ? static_cast<uint8_t *>(malloc(dsz)) : nullptr;
            if (!dst_px || (need_alpha && !dst_a)) {
                free(dst_px);
                free(dst_a);
                break;
            }

            for (int32_t y = 0; y < dh; y++) {
                const uint16_t *r0 = src_px + static_cast<size_t>(y * 2) * static_cast<size_t>(sw);
                const uint16_t *r1 = r0 + sw;
                uint16_t *dp = dst_px + static_cast<size_t>(y) * static_cast<size_t>(dw);
                if (!src_a) {
                    for (int32_t x = 0; x < dw; x++) {
                        uint16_t c0 = r0[x * 2], c1 = r0[x * 2 + 1];
                        uint16_t c2 = r1[x * 2], c3 = r1[x * 2 + 1];
                        uint32_t rb = ((c0 & 0xF81Fu) + (c1 & 0xF81Fu) + (c2 & 0xF81Fu) + (c3 & 0xF81Fu) + 0x0802u) >> 2;
                        uint32_t g = ((c0 & 0x07E0u) + (c1 & 0x07E0u) + (c2 & 0x07E0u) + (c3 & 0x07E0u) + 0x0040u) >> 2;
                        dp[x] = static_cast<uint16_t>((rb & 0xF81Fu) | (g & 0x07E0u));
                    }
                } else if (m->has_colorkey) {
                    for (int32_t x = 0; x < dw; x++) {
                        uint16_t p[4] = { r0[x * 2], r0[x * 2 + 1], r1[x * 2], r1[x * 2 + 1] };
                        uint32_t r = 0u, g = 0u, b = 0u, oc = 0u;
                        for (int j = 0; j < 4; j++) {
                            if (p[j] != 0xF81Fu) {
                                r += (p[j] >> 11) & 0x1Fu;
                                g += (p[j] >> 5) & 0x3Fu;
                                b += p[j] & 0x1Fu;
                                oc++;
                            }
                        }
                        if (oc < 2u) {
                            dp[x] = 0xF81Fu;
                        } else {
                            uint16_t out = average_rgb565_n(r, g, b, oc);
                            dp[x] = (out == 0xF81Fu) ? 0xF81Eu : out;
                        }
                    }
                } else {
                    const uint8_t *a0 = src_a + static_cast<size_t>(y * 2) * static_cast<size_t>(sw);
                    const uint8_t *a1 = a0 + sw;
                    uint8_t *da = dst_a + static_cast<size_t>(y) * static_cast<size_t>(dw);
                    for (int32_t x = 0; x < dw; x++) {
                        uint16_t p[4] = { r0[x * 2], r0[x * 2 + 1], r1[x * 2], r1[x * 2 + 1] };
                        uint8_t av[4] = { a0[x * 2], a0[x * 2 + 1], a1[x * 2], a1[x * 2 + 1] };
                        uint32_t asum = static_cast<uint32_t>(av[0]) + av[1] + av[2] + av[3];
                        da[x] = static_cast<uint8_t>((asum + 2u) >> 2);
                        uint32_t r = 0u, g = 0u, b = 0u, vc = 0u;
                        for (int j = 0; j < 4; j++) {
                            if (av[j] > 0u) {
                                r += (p[j] >> 11) & 0x1Fu;
                                g += (p[j] >> 5) & 0x3Fu;
                                b += p[j] & 0x1Fu;
                                vc++;
                            }
                        }
                        dp[x] = (vc == 0u) ? 0u : average_rgb565_n(r, g, b, vc);
                    }
                }
            }
            m->rgb565[k] = dst_px;
            m->alpha[k] = dst_a;
            m->w[k] = dw;
            m->h[k] = dh;
            m->max_level = static_cast<uint8_t>(k + 1);
            src_px = dst_px;
            src_a = dst_a;
            sw = dw;
            sh = dh;
        }
    }

    tex->tex_mip = m;
}

} // namespace m3g

extern "C" {

void midp_3d_bind_target(int32_t img_handle, int32_t clear_color_flag,
                         int32_t clear_depth_flag, uint32_t bg_argb) {
    using namespace m3g;
    ensure_rcp_lut();
    prof3d_init();
    prof3d_maybe_flush();
    MidpImage *dst = midp_image_slot_mut(img_handle);
    if (!dst || !dst->rgb565) return;
    bool prof = midp_profile_enabled();
    bool prof3d = (g_prof3d_mode != 0);
    uint32_t t0 = (prof || prof3d) ? midp_plat_ticks_ms() : 0u;
    g_ctx.target_handle = img_handle;
    ensure_zbuf(dst->width, dst->height);

    if (clear_color_flag) {
        uint16_t c565 = midp_argb_to_565(bg_argb);
        size_t n = static_cast<size_t>(dst->width) * static_cast<size_t>(dst->height);
        if (c565 == 0x0000u || c565 == 0xFFFFu) {
            memset(dst->rgb565, static_cast<int>(c565 & 0xFFu), n * sizeof(uint16_t));
        } else {
            fill_span_565(dst->rgb565, static_cast<int32_t>(n), c565);
        }
    }
    if (clear_depth_flag && g_ctx.zbuf) {
        size_t n = static_cast<size_t>(g_ctx.zbuf_w) * static_cast<size_t>(g_ctx.zbuf_h);
        memset(g_ctx.zbuf, 0xFF, n * sizeof(uint16_t));
    }
    if (prof || prof3d) {
        uint32_t dt = midp_plat_ticks_ms() - t0;
        if (prof) midp_profile_add_3d(dt, 0u, 0u);
        if (prof3d) g_prof3d.clear_ms += dt;
    }
}

void midp_3d_draw_background(int32_t img_handle, uint32_t bg_argb,
                             int32_t mode_x, int32_t mode_y,
                             int32_t crop_x, int32_t crop_y, int32_t crop_w, int32_t crop_h) {
    using namespace m3g;
    MidpImage *dst = midp_image_slot_mut(g_ctx.target_handle);
    if (!dst || !dst->rgb565) return;

    int32_t vx0 = g_ctx.vp_x < 0 ? 0 : g_ctx.vp_x;
    int32_t vy0 = g_ctx.vp_y < 0 ? 0 : g_ctx.vp_y;
    int32_t vx1 = (g_ctx.vp_x + g_ctx.vp_w > dst->width) ? dst->width : (g_ctx.vp_x + g_ctx.vp_w);
    int32_t vy1 = (g_ctx.vp_y + g_ctx.vp_h > dst->height) ? dst->height : (g_ctx.vp_y + g_ctx.vp_h);
    if (vx0 >= vx1 || vy0 >= vy1) return;

    bool prof = midp_profile_enabled();
    bool prof3d = (g_prof3d_mode != 0);
    uint32_t t0 = (prof || prof3d) ? midp_plat_ticks_ms() : 0u;

    uint16_t bg_c565 = midp_argb_to_565(bg_argb);
    const MidpImage *src = (img_handle > 0) ? midp_image_get(img_handle) : nullptr;
    int32_t span = vx1 - vx0;
    if (!src || !src->rgb565 || src->width <= 0 || src->height <= 0 || crop_w <= 0 || crop_h <= 0) {
        for (int32_t dy = vy0; dy < vy1; dy++) {
            uint16_t *row = dst->rgb565 + static_cast<size_t>(dy) * static_cast<size_t>(dst->width) + vx0;
            fill_span_565(row, span, bg_c565);
        }
        if (prof || prof3d) {
            uint32_t dt = midp_plat_ticks_ms() - t0;
            if (prof) midp_profile_add_3d(dt, 0u, 0u);
            if (prof3d) g_prof3d.bg_ms += dt;
        }
        return;
    }

    int32_t vp_w = g_ctx.vp_w > 0 ? g_ctx.vp_w : 1;
    int32_t vp_h = g_ctx.vp_h > 0 ? g_ctx.vp_h : 1;
    const int32_t REPEAT_MODE = 33;

    /* Fast path: 1:1 unscaled opaque background copy (scrolling/repeating or border-filled via memcpy) */
    if (!src->alpha && crop_w == vp_w && crop_h == vp_h) {
        int32_t sx_base = crop_x + (vx0 - g_ctx.vp_x);
        if (mode_x == REPEAT_MODE) {
            sx_base %= src->width;
            if (sx_base < 0) sx_base += src->width;
        }
        for (int32_t dy = vy0; dy < vy1; dy++) {
            int32_t sy = crop_y + (dy - g_ctx.vp_y);
            if (mode_y == REPEAT_MODE) {
                sy %= src->height;
                if (sy < 0) sy += src->height;
            }
            uint16_t *dst_row = dst->rgb565 + static_cast<size_t>(dy) * static_cast<size_t>(dst->width) + vx0;
            if (sy < 0 || sy >= src->height) {
                fill_span_565(dst_row, span, bg_c565);
                continue;
            }
            const uint16_t *src_row = src->rgb565 + static_cast<size_t>(sy) * static_cast<size_t>(src->width);
            if (mode_x == REPEAT_MODE) {
                int32_t rem = span;
                int32_t sx = sx_base;
                uint16_t *dp = dst_row;
                while (rem > 0) {
                    int32_t chunk = src->width - sx;
                    if (chunk > rem) chunk = rem;
                    memcpy(dp, src_row + sx, static_cast<size_t>(chunk) * sizeof(uint16_t));
                    dp += chunk;
                    rem -= chunk;
                    sx = 0;
                }
            } else {
                int32_t sx0 = sx_base;
                int32_t sx1 = sx0 + span;
                int32_t cl0 = (sx0 < 0) ? 0 : sx0;
                int32_t cl1 = (sx1 > src->width) ? src->width : sx1;
                if (cl0 >= cl1) {
                    fill_span_565(dst_row, span, bg_c565);
                } else {
                    int32_t pre = cl0 - sx0;
                    int32_t mid = cl1 - cl0;
                    int32_t post = sx1 - cl1;
                    if (pre > 0) fill_span_565(dst_row, pre, bg_c565);
                    memcpy(dst_row + pre, src_row + cl0, static_cast<size_t>(mid) * sizeof(uint16_t));
                    if (post > 0) fill_span_565(dst_row + pre + mid, post, bg_c565);
                }
            }
        }
        if (prof || prof3d) {
            uint32_t dt = midp_plat_ticks_ms() - t0;
            if (prof) midp_profile_add_3d(dt, 0u, 0u);
            if (prof3d) g_prof3d.bg_ms += dt;
        }
        return;
    }

    int32_t sx_lut[512];
    bool use_lut = (span <= 512);
    if (use_lut) {
        for (int32_t i = 0; i < span; i++) {
            int32_t dx = vx0 + i;
            int32_t sx = crop_x + static_cast<int32_t>((static_cast<int64_t>(dx - g_ctx.vp_x) * crop_w) / vp_w);
            if (mode_x == REPEAT_MODE) {
                sx %= src->width;
                if (sx < 0) sx += src->width;
            }
            sx_lut[i] = sx;
        }
    }

    for (int32_t dy = vy0; dy < vy1; dy++) {
        int32_t sy = crop_y + static_cast<int32_t>((static_cast<int64_t>(dy - g_ctx.vp_y) * crop_h) / vp_h);
        if (mode_y == REPEAT_MODE) {
            sy %= src->height;
            if (sy < 0) sy += src->height;
        }
        uint16_t *dst_row = dst->rgb565 + static_cast<size_t>(dy) * static_cast<size_t>(dst->width) + vx0;
        if (sy < 0 || sy >= src->height) {
            fill_span_565(dst_row, span, bg_c565);
            continue;
        }
        const uint16_t *src_row = src->rgb565 + static_cast<size_t>(sy) * static_cast<size_t>(src->width);
        const uint8_t *src_a = src->alpha ? (src->alpha + static_cast<size_t>(sy) * static_cast<size_t>(src->width)) : nullptr;
        if (use_lut && !src_a) {
            for (int32_t i = 0; i < span; i++) {
                int32_t sx = sx_lut[i];
                dst_row[i] = (static_cast<uint32_t>(sx) >= static_cast<uint32_t>(src->width)) ? bg_c565 : src_row[sx];
            }
        } else {
            for (int32_t i = 0; i < span; i++) {
                int32_t sx;
                if (use_lut) {
                    sx = sx_lut[i];
                } else {
                    int32_t dx = vx0 + i;
                    sx = crop_x + static_cast<int32_t>((static_cast<int64_t>(dx - g_ctx.vp_x) * crop_w) / vp_w);
                    if (mode_x == REPEAT_MODE) {
                        sx %= src->width;
                        if (sx < 0) sx += src->width;
                    }
                }
                if (sx < 0 || sx >= src->width) {
                    dst_row[i] = bg_c565;
                } else if (!src_a || src_a[sx] >= 252u) {
                    dst_row[i] = src_row[sx];
                } else if (src_a[sx] == 0u) {
                    dst_row[i] = bg_c565;
                } else {
                    dst_row[i] = blend_rgb565_a8(src_row[sx], bg_c565, src_a[sx]);
                }
            }
        }
    }
    if (prof || prof3d) {
        uint32_t dt = midp_plat_ticks_ms() - t0;
        if (prof) midp_profile_add_3d(dt, 0u, 0u);
        if (prof3d) g_prof3d.bg_ms += dt;
    }
}

void midp_3d_set_viewport(int32_t x, int32_t y, int32_t w, int32_t h) {
    m3g::g_ctx.vp_x = x;
    m3g::g_ctx.vp_y = y;
    m3g::g_ctx.vp_w = w > 0 ? w : 1;
    m3g::g_ctx.vp_h = h > 0 ? h : 1;
}

void midp_3d_set_camera(void *proj_q16, void *view_q16) {
    if (proj_q16) memcpy(m3g::g_ctx.proj, proj_q16, 16 * sizeof(int32_t));
    if (view_q16) memcpy(m3g::g_ctx.view, view_q16, 16 * sizeof(int32_t));
}

void midp_3d_set_light(uint32_t ambient_rgb, uint32_t dir_rgb,
                       int32_t dx_q16, int32_t dy_q16, int32_t dz_q16, int32_t enable_lighting) {
    m3g::g_ctx.ambient_rgb = ambient_rgb;
    m3g::g_ctx.dir_rgb = dir_rgb;
    m3g::g_ctx.light_dx = dx_q16;
    m3g::g_ctx.light_dy = dy_q16;
    m3g::g_ctx.light_dz = dz_q16;
    m3g::g_ctx.lighting_enabled = (enable_lighting != 0);
}

int32_t midp_3d_aabb_visible(const void *model_q16, const void *bounds_q16) {
    using namespace m3g;
    if (!bounds_q16) return 1;
    const int32_t *b = static_cast<const int32_t *>(bounds_q16);
    int32_t mvp[16];
    int64_t w_near;
    compute_mvp_and_w_near(model_q16, mvp, w_near);

    uint8_t all_out = 0x1Fu;
    for (int i = 0; i < 8; i++) {
        int32_t x = (i & 1) ? b[3] : b[0];
        int32_t y = (i & 2) ? b[4] : b[1];
        int32_t z = (i & 4) ? b[5] : b[2];
        Vec4 c = mat4_xform(mvp, x, y, z);
        uint8_t out = 0u;
        if (c.x < -c.w) out |= 1u;
        if (c.x >  c.w) out |= 2u;
        if (c.y < -c.w) out |= 4u;
        if (c.y >  c.w) out |= 8u;
        if (c.w < w_near) out |= 16u;
        all_out &= out;
        if (all_out == 0u) return 1;
    }
    return 0;
}

void midp_3d_shutdown(void) {
    free(m3g::g_ctx.zbuf);
    m3g::g_ctx.zbuf = nullptr;
    m3g::g_ctx.zbuf_w = 0;
    m3g::g_ctx.zbuf_h = 0;
    m3g::g_ctx.target_handle = -1;
}

} // extern "C"
