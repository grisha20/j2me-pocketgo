#include "midp_m3g_internal.h"

namespace m3g {

static __attribute__((noinline)) void draw_pot_opaque_zrw(
    const uint16_t *tex_px, uint32_t w_mask, uint32_t v_rshift, uint32_t h_mask_sh,
    uint16_t *fp, uint16_t *zp, int32_t count,
    int32_t cur_z, int32_t dz, int32_t cur_u, int32_t du, int32_t cur_v, int32_t dv) {
    if (cur_z < 0) cur_z = 0;
    if (((reinterpret_cast<uintptr_t>(fp) ^ reinterpret_cast<uintptr_t>(zp)) & 2u) == 0u) {
        if (count > 0 && (reinterpret_cast<uintptr_t>(fp) & 2u)) {
            uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
            if (zval <= *zp) {
                *fp = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                *zp = zval;
            }
            fp++; zp++;
            cur_z += dz; cur_u += du; cur_v += dv;
            count--;
        }
        while (count >= 2) {
            uint32_t zpair = *reinterpret_cast<const uint32_t *>(zp);
            int32_t next_z = cur_z + dz;
            uint16_t z0 = static_cast<uint16_t>(cur_z >> 8);
            uint16_t z1 = static_cast<uint16_t>(next_z >> 8);
            uint32_t zb0 = zpair & 0xFFFFu;
            uint32_t zb1 = zpair >> 16;
            int32_t u1 = cur_u + du;
            int32_t v1 = cur_v + dv;
            if (z0 <= zb0) {
                uint16_t c0 = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                if (z1 <= zb1) {
                    uint32_t c1 = tex_px[pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh)];
                    *reinterpret_cast<uint32_t *>(fp) = static_cast<uint32_t>(c0) | (c1 << 16);
                    *reinterpret_cast<uint32_t *>(zp) = static_cast<uint32_t>(z0) | (static_cast<uint32_t>(z1) << 16);
                } else {
                    fp[0] = c0;
                    zp[0] = z0;
                }
            } else if (z1 <= zb1) {
                fp[1] = tex_px[pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh)];
                zp[1] = z1;
            }
            fp += 2; zp += 2;
            cur_z = next_z + dz;
            cur_u = u1 + du;
            cur_v = v1 + dv;
            count -= 2;
        }
    }
    while (count--) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            *fp = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
            *zp = zval;
        }
        fp++; zp++;
        cur_z += dz; cur_u += du; cur_v += dv;
    }
}

__attribute__((noinline))
void chunk_fp1_opaque_zrw(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    if (!zp || st.count <= 0) return;
    int32_t cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;
    draw_pot_opaque_zrw(tex_px, w_mask, v_rshift, h_mask_sh,
                        fp, zp, st.count, st.z, st.dz, cur_u, du, cur_v, dv);
}

__attribute__((noinline))
void chunk_fp3_opaque_noz(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    (void)zp;
    int32_t count = st.count;
    if (count <= 0) return;
    int32_t cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    uint16_t *p = fp;
    if (count > 0 && (reinterpret_cast<uintptr_t>(p) & 2u)) {
        *p++ = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
        cur_u += du; cur_v += dv;
        count--;
    }
    uint32_t *p32 = reinterpret_cast<uint32_t *>(p);
    while (count >= 2) {
        int32_t u1 = cur_u + du;
        int32_t v1 = cur_v + dv;
        uint32_t c0 = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
        uint32_t c1 = tex_px[pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh)];
        *p32++ = c0 | (c1 << 16);
        cur_u = u1 + du;
        cur_v = v1 + dv;
        count -= 2;
    }
    if (count > 0) {
        *reinterpret_cast<uint16_t *>(p32) = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
    }
}

__attribute__((noinline))
void chunk_fp2_cutout_zrw(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if (rp.use_colorkey) {
        if ((reinterpret_cast<uintptr_t>(zp) & 2u) && count > 0) {
            uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
            if (zval <= *zp) {
                uint16_t c = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                if (c != 0xF81Fu) { *fp = c; *zp = zval; }
            }
            fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv; count--;
        }
        if ((reinterpret_cast<uintptr_t>(zp) & 2u) == 0u) {
            while (count >= 2) {
                uint32_t zpair = *reinterpret_cast<const uint32_t *>(zp);
                int32_t next_z = cur_z + dz;
                uint16_t z0 = static_cast<uint16_t>(cur_z >> 8);
                uint16_t z1 = static_cast<uint16_t>(next_z >> 8);
                int32_t u1 = cur_u + du, v1 = cur_v + dv;
                if (z0 <= (zpair & 0xFFFFu)) {
                    uint16_t c0 = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                    if (c0 != 0xF81Fu) { fp[0] = c0; zp[0] = z0; }
                }
                if (z1 <= (zpair >> 16)) {
                    uint16_t c1 = tex_px[pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh)];
                    if (c1 != 0xF81Fu) { fp[1] = c1; zp[1] = z1; }
                }
                fp += 2; zp += 2;
                cur_z = next_z + dz; cur_u = u1 + du; cur_v = v1 + dv;
                count -= 2;
            }
        }
        while (count--) {
            uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
            if (zval <= *zp) {
                uint16_t c = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                if (c != 0xF81Fu) { *fp = c; *zp = zval; }
            }
            fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
        }
        return;
    }
    while (count--) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
            if (tex_alpha[ti] >= 128u) { *fp = tex_px[ti]; *zp = zval; }
        }
        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
    }
}

__attribute__((noinline))
void chunk_fp4_opaque_zro(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if ((reinterpret_cast<uintptr_t>(zp) & 2u) == 0u) {
        while (count >= 2) {
            uint32_t zpair = *reinterpret_cast<const uint32_t *>(zp);
            int32_t next_z = cur_z + dz;
            uint16_t z0 = static_cast<uint16_t>(cur_z >> 8);
            uint16_t z1 = static_cast<uint16_t>(next_z >> 8);
            int32_t u1 = cur_u + du, v1 = cur_v + dv;
            if (z0 <= (zpair & 0xFFFFu)) {
                fp[0] = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
            }
            if (z1 <= (zpair >> 16)) {
                fp[1] = tex_px[pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh)];
            }
            fp += 2; zp += 2;
            cur_z = next_z + dz; cur_u = u1 + du; cur_v = v1 + dv;
            count -= 2;
        }
    }
    while (count--) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            *fp = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
        }
        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
    }
}

__attribute__((noinline))
void chunk_fp5_alpha_zro(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if ((reinterpret_cast<uintptr_t>(zp) & 2u) && count > 0) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
            uint8_t a = tex_alpha[ti];
            if (a >= 252u) *fp = tex_px[ti];
            else if (a > 0u) *fp = blend_rgb565_a8(tex_px[ti], *fp, a);
        }
        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv; count--;
    }
    if ((reinterpret_cast<uintptr_t>(zp) & 2u) == 0u) {
        while (count >= 2) {
            uint32_t zpair = *reinterpret_cast<const uint32_t *>(zp);
            int32_t next_z = cur_z + dz;
            uint16_t z0 = static_cast<uint16_t>(cur_z >> 8);
            uint16_t z1 = static_cast<uint16_t>(next_z >> 8);
            int32_t u1 = cur_u + du, v1 = cur_v + dv;
            if (z0 <= (zpair & 0xFFFFu)) {
                uint32_t ti0 = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
                uint8_t a = tex_alpha[ti0];
                if (a >= 252u) fp[0] = tex_px[ti0];
                else if (a > 0u) fp[0] = blend_rgb565_a8(tex_px[ti0], fp[0], a);
            }
            if (z1 <= (zpair >> 16)) {
                uint32_t ti1 = pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh);
                uint8_t a = tex_alpha[ti1];
                if (a >= 252u) fp[1] = tex_px[ti1];
                else if (a > 0u) fp[1] = blend_rgb565_a8(tex_px[ti1], fp[1], a);
            }
            fp += 2; zp += 2;
            cur_z = next_z + dz; cur_u = u1 + du; cur_v = v1 + dv;
            count -= 2;
        }
    }
    while (count--) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
            uint8_t a = tex_alpha[ti];
            if (a >= 252u) *fp = tex_px[ti];
            else if (a > 0u) *fp = blend_rgb565_a8(tex_px[ti], *fp, a);
        }
        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
    }
}

__attribute__((noinline))
void chunk_fp6_alpha_zrw(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if ((reinterpret_cast<uintptr_t>(zp) & 2u) && count > 0) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
            uint8_t a = tex_alpha[ti];
            if (a >= 252u) { *fp = tex_px[ti]; *zp = zval; }
            else if (a > 0u) { *fp = blend_rgb565_a8(tex_px[ti], *fp, a); if (a >= 128u) *zp = zval; }
        }
        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv; count--;
    }
    if ((reinterpret_cast<uintptr_t>(zp) & 2u) == 0u) {
        while (count >= 2) {
            uint32_t zpair = *reinterpret_cast<const uint32_t *>(zp);
            int32_t next_z = cur_z + dz;
            uint16_t z0 = static_cast<uint16_t>(cur_z >> 8);
            uint16_t z1 = static_cast<uint16_t>(next_z >> 8);
            int32_t u1 = cur_u + du, v1 = cur_v + dv;
            if (z0 <= (zpair & 0xFFFFu)) {
                uint32_t ti0 = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
                uint8_t a = tex_alpha[ti0];
                if (a >= 252u) { fp[0] = tex_px[ti0]; zp[0] = z0; }
                else if (a > 0u) { fp[0] = blend_rgb565_a8(tex_px[ti0], fp[0], a); if (a >= 128u) zp[0] = z0; }
            }
            if (z1 <= (zpair >> 16)) {
                uint32_t ti1 = pot_texel_idx_repeat(u1, v1, w_mask, v_rshift, h_mask_sh);
                uint8_t a = tex_alpha[ti1];
                if (a >= 252u) { fp[1] = tex_px[ti1]; zp[1] = z1; }
                else if (a > 0u) { fp[1] = blend_rgb565_a8(tex_px[ti1], fp[1], a); if (a >= 128u) zp[1] = z1; }
            }
            fp += 2; zp += 2;
            cur_z = next_z + dz; cur_u = u1 + du; cur_v = v1 + dv;
            count -= 2;
        }
    }
    while (count--) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
            uint8_t a = tex_alpha[ti];
            if (a >= 252u) { *fp = tex_px[ti]; *zp = zval; }
            else if (a > 0u) { *fp = blend_rgb565_a8(tex_px[ti], *fp, a); if (a >= 128u) *zp = zval; }
        }
        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
    }
}

__attribute__((noinline))
void chunk_fp8_clamp_opaque(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if (chunk_uv_in_bounds(cur_u, du, cur_v, dv, count, w_mask, h_mask)) {
        draw_pot_opaque_zrw(tex_px, w_mask, v_rshift, h_mask_sh,
                            fp, zp, count, cur_z, dz, cur_u, du, cur_v, dv);
        return;
    }
    const bool clamp_s = rp.clamp_s;
    const bool clamp_t = rp.clamp_t;
    while (count--) {
        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
        if (zval <= *zp) {
            *fp = tex_px[pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, clamp_s, clamp_t)];
            *zp = zval;
        }
        fp++; zp++;
        cur_z += dz; cur_u += du; cur_v += dv;
    }
}

__attribute__((noinline))
void chunk_fp10_add(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    bool need_clamp = (rp.clamp_s || rp.clamp_t) &&
                      !chunk_uv_in_bounds(cur_u, du, cur_v, dv, count, w_mask, h_mask);
    const bool zw = rp.z_write;
    if (!need_clamp) {
        if (rp.use_colorkey) {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint16_t c = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                    if (c != 0xF81Fu) { *fp = add_sat_565(*fp, c); if (zw) *zp = zval; }
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            }
        } else if (!tex_alpha) {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
                    *fp = add_sat_565(*fp, tex_px[ti]);
                    if (zw) *zp = zval;
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            }
        } else {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
                    uint8_t a = tex_alpha[ti];
                    if (a > 0u) {
                        uint16_t c = tex_px[ti];
                        if (a < 252u) c = scale_rgb565_a8(c, a);
                        *fp = add_sat_565(*fp, c);
                        if (zw) *zp = zval;
                    }
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            }
        }
    } else {
        const bool clamp_s = rp.clamp_s;
        const bool clamp_t = rp.clamp_t;
        while (count--) {
            uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
            if (zval <= *zp) {
                uint32_t ti = pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, clamp_s, clamp_t);
                if (rp.use_colorkey) {
                    uint16_t c = tex_px[ti];
                    if (c != 0xF81Fu) { *fp = add_sat_565(*fp, c); if (zw) *zp = zval; }
                } else if (!tex_alpha) {
                    *fp = add_sat_565(*fp, tex_px[ti]);
                    if (zw) *zp = zval;
                } else {
                    uint8_t a = tex_alpha[ti];
                    if (a > 0u) {
                        uint16_t c = tex_px[ti];
                        if (a < 252u) c = scale_rgb565_a8(c, a);
                        *fp = add_sat_565(*fp, c);
                        if (zw) *zp = zval;
                    }
                }
            }
            fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
        }
    }
}

__attribute__((noinline))
void chunk_fp11_clamp_alpha_zro(const RasterParams &rp, uint16_t *fp, uint16_t *zp, const ChunkUVZ &st) {
    int32_t count = st.count;
    if (!zp || count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz, cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    if (cur_z < 0) cur_z = 0;
    const uint16_t *tex_px;
    const uint8_t *tex_alpha;
    uint32_t w_mask, h_mask;
    int32_t w_shift;
    resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if (chunk_uv_in_bounds(cur_u, du, cur_v, dv, count, w_mask, h_mask)) {
        if (rp.use_colorkey) {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint16_t c = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                    if (c != 0xF81Fu) *fp = c;
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            }
        } else {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint32_t ti = pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh);
                    uint8_t a = tex_alpha[ti];
                    if (a >= 252u) *fp = tex_px[ti];
                    else if (a > 0u) *fp = blend_rgb565_a8(tex_px[ti], *fp, a);
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            }
        }
    } else {
        const bool clamp_s = rp.clamp_s;
        const bool clamp_t = rp.clamp_t;
        while (count--) {
            uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
            if (zval <= *zp) {
                uint32_t ti = pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, clamp_s, clamp_t);
                if (rp.use_colorkey) {
                    uint16_t c = tex_px[ti];
                    if (c != 0xF81Fu) *fp = c;
                } else {
                    uint8_t a = tex_alpha[ti];
                    if (a >= 252u) *fp = tex_px[ti];
                    else if (a > 0u) *fp = blend_rgb565_a8(tex_px[ti], *fp, a);
                }
            }
            fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
        }
    }
}

__attribute__((noinline))
void draw_affine_chunk_rgb(const RasterParams &rp, uint16_t *fb_row, uint16_t *zb_row,
                           int32_t x_start, const ChunkUVZ &st, const ChunkRGB &rgb) {
    int32_t count = st.count;
    if (count <= 0) return;
    int32_t cur_z = st.z, dz = st.dz;
    int32_t cur_u = st.u, du = st.du, cur_v = st.v, dv = st.dv;
    int32_t cur_r = rgb.r, dr = rgb.dr, cur_g = rgb.g, dg = rgb.dg, cur_b = rgb.b, db = rgb.db;
    const bool flat_rgb = rgb.flat_rgb;
    const bool gray_rgb = rgb.gray_rgb;

    const uint16_t *tex_px = rp.tex_px;
    const uint8_t *tex_alpha = rp.tex_alpha;
    uint32_t w_mask = rp.w_mask;
    uint32_t h_mask = rp.h_mask;
    int32_t w_shift = rp.w_shift;
    if (rp.fast_path != 0) {
        resolve_mip(rp, cur_u, du, cur_v, dv, tex_px, tex_alpha, w_mask, h_mask, w_shift);
    }
    const uint32_t v_rshift = static_cast<uint32_t>(16 - w_shift);
    const uint32_t h_mask_sh = h_mask << w_shift;

    if (rp.fast_path == 7 && zb_row) {
        uint16_t *fp = fb_row + x_start;
        uint16_t *zp = zb_row + x_start;
        if (flat_rgb) {
            uint32_t cr = clamp_q8_u8(cur_r);
            uint32_t cg = clamp_q8_u8(cur_g);
            uint32_t cb = clamp_q8_u8(cur_b);
            if ((cr & cg & cb) >= 255u) {
                draw_pot_opaque_zrw(tex_px, w_mask, v_rshift, h_mask_sh,
                                    fp, zp, count, cur_z, dz, cur_u, du, cur_v, dv);
            } else if (gray_rgb) {
                uint32_t s5 = (cr + 4u) >> 3;
                while (count--) {
                    uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                    if (zval <= *zp) {
                        *fp = swar_modulate_565(tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)], s5);
                        *zp = zval;
                    }
                    fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
                }
            } else {
                while (count--) {
                    uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                    if (zval <= *zp) {
                        uint16_t tc = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                        *fp = modulate_rgb565_rgb8(tc, cr, cg, cb);
                        *zp = zval;
                    }
                    fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
                }
            }
            return;
        }
        int32_t last_i = count - 1;
        uint32_t ur0 = static_cast<uint32_t>(cur_r), ur1 = static_cast<uint32_t>(cur_r + dr * last_i);
        if (gray_rgb && (ur0 | ur1) <= 65535u) {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint32_t s5 = static_cast<uint32_t>(cur_r + 1024) >> 11;
                    *fp = swar_modulate_565(tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)], s5);
                    *zp = zval;
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv; cur_r += dr;
            }
            return;
        }
        uint32_t ug0 = static_cast<uint32_t>(cur_g), ug1 = static_cast<uint32_t>(cur_g + dg * last_i);
        uint32_t ub0 = static_cast<uint32_t>(cur_b), ub1 = static_cast<uint32_t>(cur_b + db * last_i);
        if ((ur0 | ur1 | ug0 | ug1 | ub0 | ub1) <= 65535u) {
            while (count--) {
                uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                if (zval <= *zp) {
                    uint16_t tc = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                    *fp = modulate_rgb565_rgb8(tc, static_cast<uint32_t>(cur_r) >> 8,
                                               static_cast<uint32_t>(cur_g) >> 8,
                                               static_cast<uint32_t>(cur_b) >> 8);
                    *zp = zval;
                }
                fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
                cur_r += dr; cur_g += dg; cur_b += db;
            }
            return;
        }
        while (count--) {
            uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
            if (zval <= *zp) {
                uint16_t tc = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                *fp = modulate_rgb565_rgb8(tc, clamp_q8_u8(cur_r), clamp_q8_u8(cur_g), clamp_q8_u8(cur_b));
                *zp = zval;
            }
            fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            cur_r += dr; cur_g += dg; cur_b += db;
        }
        return;
    }

    if (rp.fast_path == 9 && zb_row) {
        const bool clamp_s = rp.clamp_s;
        const bool clamp_t = rp.clamp_t;
        uint16_t *fp = fb_row + x_start;
        uint16_t *zp = zb_row + x_start;
        if (flat_rgb) {
            uint32_t cr = clamp_q8_u8(cur_r), cg = clamp_q8_u8(cur_g), cb = clamp_q8_u8(cur_b);
            if ((cr & cg & cb) >= 255u) {
                if (rp.use_colorkey && chunk_uv_in_bounds(cur_u, du, cur_v, dv, count, w_mask, h_mask)) {
                    if (cur_z < 0) cur_z = 0;
                    while (count--) {
                        uint16_t zval = static_cast<uint16_t>(cur_z >> 8);
                        if (zval <= *zp) {
                            uint16_t c = tex_px[pot_texel_idx_repeat(cur_u, cur_v, w_mask, v_rshift, h_mask_sh)];
                            if (c != 0xF81Fu) { *fp = c; *zp = zval; }
                        }
                        fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
                    }
                    return;
                }
                while (count--) {
                    int32_t zi = cur_z >> 8;
                    uint16_t zval = static_cast<uint16_t>(zi < 0 ? 0 : zi);
                    if (zval <= *zp) {
                        uint32_t ti = pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, clamp_s, clamp_t);
                        if (rp.use_colorkey) {
                            uint16_t c = tex_px[ti];
                            if (c != 0xF81Fu) { *fp = c; *zp = zval; }
                        } else {
                            uint8_t a = tex_alpha[ti];
                            if (a >= 252u) { *fp = tex_px[ti]; *zp = zval; }
                            else if (a > 0u) { *fp = blend_rgb565_a8(tex_px[ti], *fp, a); if (a >= 128u) *zp = zval; }
                        }
                    }
                    fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
                }
            } else {
                while (count--) {
                    int32_t zi = cur_z >> 8;
                    uint16_t zval = static_cast<uint16_t>(zi < 0 ? 0 : zi);
                    if (zval <= *zp) {
                        uint32_t ti = pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, clamp_s, clamp_t);
                        uint8_t a = tex_alpha[ti];
                        if (a > 0u) {
                            uint16_t color = modulate_rgb565_rgb8(tex_px[ti], cr, cg, cb);
                            if (a >= 252u) { *fp = color; *zp = zval; }
                            else { *fp = blend_rgb565_a8(color, *fp, a); if (a >= 128u) *zp = zval; }
                        }
                    }
                    fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
                }
            }
            return;
        }
        while (count--) {
            int32_t zi = cur_z >> 8;
            uint16_t zval = static_cast<uint16_t>(zi < 0 ? 0 : zi);
            if (zval <= *zp) {
                uint32_t ti = pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, clamp_s, clamp_t);
                uint8_t a = tex_alpha[ti];
                if (a > 0u) {
                    uint16_t color = modulate_rgb565_rgb8(tex_px[ti], clamp_q8_u8(cur_r), clamp_q8_u8(cur_g), clamp_q8_u8(cur_b));
                    if (a >= 252u) { *fp = color; *zp = zval; }
                    else { *fp = blend_rgb565_a8(color, *fp, a); if (a >= 128u) *zp = zval; }
                }
            }
            fp++; zp++; cur_z += dz; cur_u += du; cur_v += dv;
            cur_r += dr; cur_g += dg; cur_b += db;
        }
        return;
    }

    int32_t x_end = x_start + count - 1;
    for (int32_t x = x_start; x <= x_end; x++) {
        int32_t zi = cur_z >> 8;
        uint16_t zval = static_cast<uint16_t>(zi < 0 ? 0 : (zi > 65535 ? 65535 : zi));
        if (!rp.z_test || !zb_row || zval <= zb_row[x]) {
            uint16_t color;
            uint8_t tex_a = 255u;
            if (rp.has_tex) {
                size_t ti;
                if (rp.tex_pot) {
                    ti = pot_texel_idx_clamped(cur_u, cur_v, w_mask, h_mask, w_shift, rp.clamp_s, rp.clamp_t);
                } else {
                    int32_t tx = cur_u >> 16;
                    int32_t ty = cur_v >> 16;
                    if (rp.clamp_s) {
                        if (tx < 0) tx = 0; else if (tx >= rp.tex_w) tx = rp.tex_w - 1;
                    } else {
                        tx %= rp.tex_w; if (tx < 0) tx += rp.tex_w;
                    }
                    if (rp.clamp_t) {
                        if (ty < 0) ty = 0; else if (ty >= rp.tex_h) ty = rp.tex_h - 1;
                    } else {
                        ty %= rp.tex_h; if (ty < 0) ty += rp.tex_h;
                    }
                    ti = static_cast<size_t>(ty) * static_cast<size_t>(rp.tex_w) + static_cast<size_t>(tx);
                }
                if (tex_alpha) {
                    tex_a = tex_alpha[ti];
                    if (rp.blend_mode == MIDP_3D_BLEND_ALPHA || rp.blend_mode == MIDP_3D_BLEND_ADD) {
                        if (tex_a == 0u) {
                            cur_z += dz; cur_u += du; cur_v += dv; cur_r += dr; cur_g += dg; cur_b += db;
                            continue;
                        }
                    } else if (tex_a < 128u) {
                        cur_z += dz; cur_u += du; cur_v += dv; cur_r += dr; cur_g += dg; cur_b += db;
                        continue;
                    }
                }
                uint16_t tc = tex_px[ti];
                color = rp.need_rgb ? modulate_rgb565_rgb8(tc, clamp_q8_u8(cur_r), clamp_q8_u8(cur_g), clamp_q8_u8(cur_b)) : tc;
            } else {
                color = pack_565(static_cast<uint8_t>(clamp_q8_u8(cur_r)),
                                 static_cast<uint8_t>(clamp_q8_u8(cur_g)),
                                 static_cast<uint8_t>(clamp_q8_u8(cur_b)));
            }

            if (rp.blend_mode == MIDP_3D_BLEND_ALPHA) {
                fb_row[x] = (tex_a >= 252u) ? color : blend_rgb565_a8(color, fb_row[x], tex_a);
            } else if (rp.blend_mode == MIDP_3D_BLEND_ADD) {
                if (tex_a < 252u) color = scale_rgb565_a8(color, tex_a);
                fb_row[x] = add_sat_565(fb_row[x], color);
            } else if (rp.blend_mode == MIDP_3D_BLEND_HALF) {
                uint16_t bg = fb_row[x];
                fb_row[x] = static_cast<uint16_t>(((color & 0xF7DEu) >> 1) + ((bg & 0xF7DEu) >> 1));
            } else if (rp.blend_mode == MIDP_3D_BLEND_SUB) {
                uint16_t bg = fb_row[x];
                int32_t r = static_cast<int32_t>((bg >> 11) & 0x1Fu) - static_cast<int32_t>((color >> 11) & 0x1Fu);
                int32_t g = static_cast<int32_t>((bg >> 5) & 0x3Fu) - static_cast<int32_t>((color >> 5) & 0x3Fu);
                int32_t b = static_cast<int32_t>(bg & 0x1Fu) - static_cast<int32_t>(color & 0x1Fu);
                if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0;
                fb_row[x] = static_cast<uint16_t>((static_cast<uint32_t>(r) << 11) |
                                                  (static_cast<uint32_t>(g) << 5) |
                                                  static_cast<uint32_t>(b));
            } else {
                fb_row[x] = color;
            }
            if (rp.z_write && zb_row && (rp.blend_mode != MIDP_3D_BLEND_ALPHA || tex_a >= 128u)) {
                zb_row[x] = zval;
            }
        }
        cur_z += dz; cur_u += du; cur_v += dv;
        cur_r += dr; cur_g += dg; cur_b += db;
    }
}

} // namespace m3g
