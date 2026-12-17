#include "midp_m3g_internal.h"

namespace {

using m3g::Q16_ONE;

static inline uint32_t isqrt64(uint64_t n) {
    if (n == 0u) return 0u;
    int32_t shift = (63 - __builtin_clzll(n)) & ~1;
    uint64_t bit = 1ULL << shift;
    uint64_t res = 0u;
    while (bit != 0u) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return static_cast<uint32_t>(res);
}

/* Angle in [0..65536) = [0..2*PI). Output in Q16.16 [-65536..+65536]. */
static inline int32_t fast_sin_q16(int32_t angle_65536) {
    uint16_t a = static_cast<uint16_t>(angle_65536);
    if (a >= 16384u && a < 49152u) {
        a = static_cast<uint16_t>(32768u - a);
    }
    int32_t t = static_cast<int16_t>(a);
    int64_t u2 = (static_cast<int64_t>(t) * t) >> 14;
    int64_t p = -297;
    p = 5223 + ((p * u2) >> 14);
    p = -42334 + ((p * u2) >> 14);
    p = 102944 + ((p * u2) >> 14);
    return static_cast<int32_t>((p * t) >> 14);
}

static inline int32_t fast_cos_q16(int32_t angle_65536) {
    return fast_sin_q16(angle_65536 + 16384);
}

static inline int32_t shl_s32(int32_t v, int32_t sh) {
    return static_cast<int32_t>(static_cast<uint32_t>(v) << sh);
}

static inline void sample_vec3_track(
    const int16_t *td, int32_t off, int32_t cnt, int32_t frame_q16, int32_t shift_out,
    int32_t &ox, int32_t &oy, int32_t &oz) {
    if (cnt <= 0) {
        ox = oy = oz = 0;
        return;
    }
    const int16_t *p = td + off;
    int64_t fq = frame_q16;
    int32_t last = cnt - 1;
    int64_t klast_q16 = static_cast<int64_t>(static_cast<uint16_t>(p[last * 4])) << 16;
    if (cnt == 1 || fq >= klast_q16) {
        ox = shl_s32(p[last * 4 + 1], shift_out);
        oy = shl_s32(p[last * 4 + 2], shift_out);
        oz = shl_s32(p[last * 4 + 3], shift_out);
        return;
    }
    int64_t kfirst_q16 = static_cast<int64_t>(static_cast<uint16_t>(p[0])) << 16;
    if (fq <= kfirst_q16) {
        ox = shl_s32(p[1], shift_out);
        oy = shl_s32(p[2], shift_out);
        oz = shl_s32(p[3], shift_out);
        return;
    }
    for (int32_t i = last - 1; i >= 0; i--) {
        int32_t k0 = static_cast<int32_t>(static_cast<uint16_t>(p[i * 4]));
        int64_t k0_q16 = static_cast<int64_t>(k0) << 16;
        if (k0_q16 > fq) continue;
        int32_t x0 = p[i * 4 + 1];
        int32_t y0 = p[i * 4 + 2];
        int32_t z0 = p[i * 4 + 3];
        if (k0_q16 == fq) {
            ox = shl_s32(x0, shift_out);
            oy = shl_s32(y0, shift_out);
            oz = shl_s32(z0, shift_out);
            return;
        }
        int32_t k1 = static_cast<int32_t>(static_cast<uint16_t>(p[(i + 1) * 4]));
        int32_t x1 = p[(i + 1) * 4 + 1];
        int32_t y1 = p[(i + 1) * 4 + 2];
        int32_t z1 = p[(i + 1) * 4 + 3];
        int32_t dk = k1 - k0;
        if (dk <= 0) {
            ox = shl_s32(x0, shift_out);
            oy = shl_s32(y0, shift_out);
            oz = shl_s32(z0, shift_out);
            return;
        }
        int32_t t_q16 = (dk == 1) ? static_cast<int32_t>(fq - k0_q16)
                                  : static_cast<int32_t>((fq - k0_q16) / dk);
        int32_t rsh = 16 - shift_out;
        ox = shl_s32(x0, shift_out) + static_cast<int32_t>((static_cast<int64_t>(x1 - x0) * t_q16) >> rsh);
        oy = shl_s32(y0, shift_out) + static_cast<int32_t>((static_cast<int64_t>(y1 - y0) * t_q16) >> rsh);
        oz = shl_s32(z0, shift_out) + static_cast<int32_t>((static_cast<int64_t>(z1 - z0) * t_q16) >> rsh);
        return;
    }
    ox = oy = oz = 0;
}

/* Output in 65536 = 2*PI units (raw MTRA 4096 = 2*PI shifted << 4). */
static inline int32_t sample_roll_track(
    const int16_t *td, int32_t off, int32_t cnt, int32_t frame_q16) {
    if (cnt <= 0) return 0;
    const int16_t *p = td + off;
    int64_t fq = frame_q16;
    int32_t last = cnt - 1;
    int64_t klast_q16 = static_cast<int64_t>(static_cast<uint16_t>(p[last * 2])) << 16;
    if (cnt == 1 || fq >= klast_q16) {
        return shl_s32(p[last * 2 + 1], 4);
    }
    int64_t kfirst_q16 = static_cast<int64_t>(static_cast<uint16_t>(p[0])) << 16;
    if (fq <= kfirst_q16) {
        return shl_s32(p[1], 4);
    }
    for (int32_t i = last - 1; i >= 0; i--) {
        int32_t k0 = static_cast<int32_t>(static_cast<uint16_t>(p[i * 2]));
        int64_t k0_q16 = static_cast<int64_t>(k0) << 16;
        if (k0_q16 > fq) continue;
        int32_t a0 = p[i * 2 + 1];
        if (k0_q16 == fq) return shl_s32(a0, 4);
        int32_t k1 = static_cast<int32_t>(static_cast<uint16_t>(p[(i + 1) * 2]));
        int32_t a1 = p[(i + 1) * 2 + 1];
        int32_t dk = k1 - k0;
        if (dk <= 0) return shl_s32(a0, 4);
        int32_t t_q16 = (dk == 1) ? static_cast<int32_t>(fq - k0_q16)
                                  : static_cast<int32_t>((fq - k0_q16) / dk);
        return shl_s32(a0, 4) + static_cast<int32_t>((static_cast<int64_t>(a1 - a0) * t_q16) >> 12);
    }
    return 0;
}

static inline void set_identity_412(int32_t *m) {
    m[0] = 4096; m[1] = 0;    m[2]  = 0;    m[3]  = 0;
    m[4] = 0;    m[5] = 4096; m[6]  = 0;    m[7]  = 0;
    m[8] = 0;    m[9] = 0;    m[10] = 4096; m[11] = 0;
}

static inline bool is_identity_412(const int32_t *m) {
    return m[0] == 4096 && m[1] == 0    && m[2]  == 0    && m[3]  == 0
        && m[4] == 0    && m[5] == 4096 && m[6]  == 0    && m[7]  == 0
        && m[8] == 0    && m[9] == 0    && m[10] == 4096 && m[11] == 0;
}

static inline void mul_mat_412(const int32_t *a, const int32_t *b, int32_t *dst) {
    int64_t a00 = a[0], a01 = a[1], a02 = a[2],  a03 = a[3];
    int64_t a10 = a[4], a11 = a[5], a12 = a[6],  a13 = a[7];
    int64_t a20 = a[8], a21 = a[9], a22 = a[10], a23 = a[11];
    int64_t b00 = b[0], b01 = b[1], b02 = b[2],  b03 = b[3];
    int64_t b10 = b[4], b11 = b[5], b12 = b[6],  b13 = b[7];
    int64_t b20 = b[8], b21 = b[9], b22 = b[10], b23 = b[11];

    dst[0]  = static_cast<int32_t>((a00 * b00 + a01 * b10 + a02 * b20) >> 12);
    dst[1]  = static_cast<int32_t>((a00 * b01 + a01 * b11 + a02 * b21) >> 12);
    dst[2]  = static_cast<int32_t>((a00 * b02 + a01 * b12 + a02 * b22) >> 12);
    dst[3]  = static_cast<int32_t>(((a00 * b03 + a01 * b13 + a02 * b23) >> 12) + a03);

    dst[4]  = static_cast<int32_t>((a10 * b00 + a11 * b10 + a12 * b20) >> 12);
    dst[5]  = static_cast<int32_t>((a10 * b01 + a11 * b11 + a12 * b21) >> 12);
    dst[6]  = static_cast<int32_t>((a10 * b02 + a11 * b12 + a12 * b22) >> 12);
    dst[7]  = static_cast<int32_t>(((a10 * b03 + a11 * b13 + a12 * b23) >> 12) + a13);

    dst[8]  = static_cast<int32_t>((a20 * b00 + a21 * b10 + a22 * b20) >> 12);
    dst[9]  = static_cast<int32_t>((a20 * b01 + a21 * b11 + a22 * b21) >> 12);
    dst[10] = static_cast<int32_t>((a20 * b02 + a21 * b12 + a22 * b22) >> 12);
    dst[11] = static_cast<int32_t>(((a20 * b03 + a21 * b13 + a22 * b23) >> 12) + a23);
}

static inline int32_t clamp_q14(int32_t v) {
    if (v > 16384) return 16384;
    if (v < -16384) return -16384;
    return v;
}

static inline void flatten_mascot_buf(
    const int32_t *w, const int16_t *wn, int32_t num_verts,
    const int32_t *tri_v, int32_t vert_count, int32_t *pos_q16, int16_t *norms_q14) {
    if (!tri_v || vert_count <= 0 || !pos_q16) return;
    if (norms_q14 && wn) {
        for (int32_t i = 0; i < vert_count; i++) {
            int32_t vi = tri_v[i];
            if (static_cast<uint32_t>(vi) >= static_cast<uint32_t>(num_verts)) continue;
            const int32_t s3 = vi * 3;
            const int32_t d3 = i * 3;
            pos_q16[d3]     = shl_s32(w[s3],     16);
            pos_q16[d3 + 1] = shl_s32(w[s3 + 1], 16);
            pos_q16[d3 + 2] = shl_s32(w[s3 + 2], 16);
            norms_q14[d3]     = wn[s3];
            norms_q14[d3 + 1] = wn[s3 + 1];
            norms_q14[d3 + 2] = wn[s3 + 2];
        }
    } else {
        for (int32_t i = 0; i < vert_count; i++) {
            int32_t vi = tri_v[i];
            if (static_cast<uint32_t>(vi) >= static_cast<uint32_t>(num_verts)) continue;
            const int32_t s3 = vi * 3;
            const int32_t d3 = i * 3;
            pos_q16[d3]     = shl_s32(w[s3],     16);
            pos_q16[d3 + 1] = shl_s32(w[s3 + 1], 16);
            pos_q16[d3 + 2] = shl_s32(w[s3 + 2], 16);
        }
    }
}

} // namespace

extern "C" {

void midp_3d_m3g_skin(
    void *bone_mats_q16, int32_t bone_count,
    void *rest_pos_q16,
    void *rest_norm_q14,
    void *vtx_start,
    void *vtx_len,
    void *entry_bone,
    void *entry_weight_q16,
    int32_t v_count,
    void *out_pos_q16,
    void *out_norm_q14) {
    if (!bone_mats_q16 || bone_count <= 0 || !rest_pos_q16 || !vtx_start || !vtx_len ||
        !entry_bone || !entry_weight_q16 || v_count <= 0 || !out_pos_q16) {
        return;
    }
    const int32_t *mats = static_cast<const int32_t *>(bone_mats_q16);
    const int32_t *rpos = static_cast<const int32_t *>(rest_pos_q16);
    const int16_t *rnorm = static_cast<const int16_t *>(rest_norm_q14);
    const int32_t *vstart = static_cast<const int32_t *>(vtx_start);
    const uint8_t *vlen = static_cast<const uint8_t *>(vtx_len);
    const int16_t *ebone = static_cast<const int16_t *>(entry_bone);
    const int32_t *ewq16 = static_cast<const int32_t *>(entry_weight_q16);
    int32_t *opos = static_cast<int32_t *>(out_pos_q16);
    int16_t *onorm = static_cast<int16_t *>(out_norm_q14);

    if (rnorm != nullptr && onorm != nullptr) {
        for (int32_t v = 0; v < v_count; v++) {
            uint8_t cnt = vlen[v];
            if (cnt == 0u) continue;
            const int32_t p3 = v * 3;
            const int32_t px = rpos[p3], py = rpos[p3 + 1], pz = rpos[p3 + 2];
            const int32_t nx = rnorm[p3], ny = rnorm[p3 + 1], nz = rnorm[p3 + 2];
            const int32_t off = vstart[v];
            int32_t out_nx, out_ny, out_nz;
            if (cnt == 1u) {
                int32_t bi = static_cast<uint16_t>(ebone[off]);
                if (bi >= bone_count) continue;
                const int32_t *q = mats + bi * 12;
                opos[p3]     = static_cast<int32_t>((static_cast<int64_t>(q[0]) * px + static_cast<int64_t>(q[1]) * py + static_cast<int64_t>(q[2])  * pz) >> 16) + q[3];
                opos[p3 + 1] = static_cast<int32_t>((static_cast<int64_t>(q[4]) * px + static_cast<int64_t>(q[5]) * py + static_cast<int64_t>(q[6])  * pz) >> 16) + q[7];
                opos[p3 + 2] = static_cast<int32_t>((static_cast<int64_t>(q[8]) * px + static_cast<int64_t>(q[9]) * py + static_cast<int64_t>(q[10]) * pz) >> 16) + q[11];
                out_nx = static_cast<int32_t>((static_cast<int64_t>(q[0]) * nx + static_cast<int64_t>(q[1]) * ny + static_cast<int64_t>(q[2])  * nz) >> 16);
                out_ny = static_cast<int32_t>((static_cast<int64_t>(q[4]) * nx + static_cast<int64_t>(q[5]) * ny + static_cast<int64_t>(q[6])  * nz) >> 16);
                out_nz = static_cast<int32_t>((static_cast<int64_t>(q[8]) * nx + static_cast<int64_t>(q[9]) * ny + static_cast<int64_t>(q[10]) * nz) >> 16);
            } else {
                int64_t apx = 0, apy = 0, apz = 0;
                int64_t anx = 0, any = 0, anz = 0;
                for (uint8_t k = 0; k < cnt; k++) {
                    const int32_t idx = off + k;
                    int32_t bi = static_cast<uint16_t>(ebone[idx]);
                    if (bi >= bone_count) continue;
                    const int32_t *q = mats + bi * 12;
                    const int64_t wq = ewq16[idx];
                    const int64_t tpx = ((static_cast<int64_t>(q[0]) * px + static_cast<int64_t>(q[1]) * py + static_cast<int64_t>(q[2])  * pz) >> 16) + q[3];
                    const int64_t tpy = ((static_cast<int64_t>(q[4]) * px + static_cast<int64_t>(q[5]) * py + static_cast<int64_t>(q[6])  * pz) >> 16) + q[7];
                    const int64_t tpz = ((static_cast<int64_t>(q[8]) * px + static_cast<int64_t>(q[9]) * py + static_cast<int64_t>(q[10]) * pz) >> 16) + q[11];
                    apx += tpx * wq;
                    apy += tpy * wq;
                    apz += tpz * wq;
                    const int64_t tnx = (static_cast<int64_t>(q[0]) * nx + static_cast<int64_t>(q[1]) * ny + static_cast<int64_t>(q[2])  * nz) >> 16;
                    const int64_t tny = (static_cast<int64_t>(q[4]) * nx + static_cast<int64_t>(q[5]) * ny + static_cast<int64_t>(q[6])  * nz) >> 16;
                    const int64_t tnz = (static_cast<int64_t>(q[8]) * nx + static_cast<int64_t>(q[9]) * ny + static_cast<int64_t>(q[10]) * nz) >> 16;
                    anx += tnx * wq;
                    any += tny * wq;
                    anz += tnz * wq;
                }
                opos[p3]     = static_cast<int32_t>(apx >> 16);
                opos[p3 + 1] = static_cast<int32_t>(apy >> 16);
                opos[p3 + 2] = static_cast<int32_t>(apz >> 16);
                out_nx = static_cast<int32_t>(anx >> 16);
                out_ny = static_cast<int32_t>(any >> 16);
                out_nz = static_cast<int32_t>(anz >> 16);
            }
            onorm[p3]     = static_cast<int16_t>(clamp_q14(out_nx));
            onorm[p3 + 1] = static_cast<int16_t>(clamp_q14(out_ny));
            onorm[p3 + 2] = static_cast<int16_t>(clamp_q14(out_nz));
        }
    } else {
        for (int32_t v = 0; v < v_count; v++) {
            uint8_t cnt = vlen[v];
            if (cnt == 0u) continue;
            const int32_t p3 = v * 3;
            const int32_t px = rpos[p3], py = rpos[p3 + 1], pz = rpos[p3 + 2];
            const int32_t off = vstart[v];
            if (cnt == 1u) {
                int32_t bi = static_cast<uint16_t>(ebone[off]);
                if (bi >= bone_count) continue;
                const int32_t *q = mats + bi * 12;
                opos[p3]     = static_cast<int32_t>((static_cast<int64_t>(q[0]) * px + static_cast<int64_t>(q[1]) * py + static_cast<int64_t>(q[2])  * pz) >> 16) + q[3];
                opos[p3 + 1] = static_cast<int32_t>((static_cast<int64_t>(q[4]) * px + static_cast<int64_t>(q[5]) * py + static_cast<int64_t>(q[6])  * pz) >> 16) + q[7];
                opos[p3 + 2] = static_cast<int32_t>((static_cast<int64_t>(q[8]) * px + static_cast<int64_t>(q[9]) * py + static_cast<int64_t>(q[10]) * pz) >> 16) + q[11];
            } else {
                int64_t apx = 0, apy = 0, apz = 0;
                for (uint8_t k = 0; k < cnt; k++) {
                    const int32_t idx = off + k;
                    int32_t bi = static_cast<uint16_t>(ebone[idx]);
                    if (bi >= bone_count) continue;
                    const int32_t *q = mats + bi * 12;
                    const int64_t wq = ewq16[idx];
                    const int64_t tpx = ((static_cast<int64_t>(q[0]) * px + static_cast<int64_t>(q[1]) * py + static_cast<int64_t>(q[2])  * pz) >> 16) + q[3];
                    const int64_t tpy = ((static_cast<int64_t>(q[4]) * px + static_cast<int64_t>(q[5]) * py + static_cast<int64_t>(q[6])  * pz) >> 16) + q[7];
                    const int64_t tpz = ((static_cast<int64_t>(q[8]) * px + static_cast<int64_t>(q[9]) * py + static_cast<int64_t>(q[10]) * pz) >> 16) + q[11];
                    apx += tpx * wq;
                    apy += tpy * wq;
                    apz += tpz * wq;
                }
                opos[p3]     = static_cast<int32_t>(apx >> 16);
                opos[p3 + 1] = static_cast<int32_t>(apy >> 16);
                opos[p3 + 2] = static_cast<int32_t>(apz >> 16);
            }
        }
    }
}

void midp_3d_mascot_eval_action(
    int32_t num_bones,
    int32_t frame_q16,
    void *bone_desc,
    void *track_data,
    void *out_mats_412) {
    if (num_bones <= 0 || !bone_desc || !out_mats_412) return;
    const int32_t *bdesc = static_cast<const int32_t *>(bone_desc);
    const int16_t *td = static_cast<const int16_t *>(track_data);
    int32_t *out_all = static_cast<int32_t *>(out_mats_412);

    for (int32_t b = 0; b < num_bones; b++) {
        const int32_t *desc = bdesc + b * 10;
        int32_t *out = out_all + b * 12;
        int32_t type = desc[0];
        if (type == 1) {
            set_identity_412(out);
            continue;
        }
        if (type == 0) {
            int32_t soff = desc[1];
            if (soff >= 0 && td != nullptr) {
                for (int32_t i = 0; i < 12; i++) {
                    out[i] = static_cast<int32_t>(td[soff + i]);
                }
            } else {
                set_identity_412(out);
            }
            continue;
        }
        if (type < 2 || type > 6 || td == nullptr) {
            set_identity_412(out);
            continue;
        }

        int32_t tx = 0, ty = 0, tz = 0;
        if (desc[3] > 0) {
            sample_vec3_track(td, desc[2], desc[3], frame_q16, 0, tx, ty, tz);
        }

        int32_t m00 = Q16_ONE, m01 = 0,       m02 = 0;
        int32_t m10 = 0,       m11 = Q16_ONE, m12 = 0;
        int32_t m20 = 0,       m21 = 0,       m22 = Q16_ONE;

        if (desc[7] > 0) {
            int32_t rx, ry, rz;
            sample_vec3_track(td, desc[6], desc[7], frame_q16, 8, rx, ry, rz);
            uint64_t len2 = static_cast<uint64_t>(
                static_cast<int64_t>(rx) * rx +
                static_cast<int64_t>(ry) * ry +
                static_cast<int64_t>(rz) * rz);
            uint32_t len = isqrt64(len2);
            if (len > 0u) {
                int64_t len64 = static_cast<int64_t>(len);
                int32_t x_q16 = static_cast<int32_t>((static_cast<int64_t>(rx) << 16) / len64);
                int32_t y_q16 = static_cast<int32_t>((static_cast<int64_t>(ry) << 16) / len64);
                int32_t z_q16 = static_cast<int32_t>((static_cast<int64_t>(rz) << 16) / len64);
                int64_t xx = static_cast<int64_t>(x_q16) * x_q16;
                int64_t yy = static_cast<int64_t>(y_q16) * y_q16;
                int64_t denom = xx + yy;
                if (denom > 0) {
                    int64_t omz = static_cast<int64_t>(Q16_ONE) - z_q16;
                    int32_t b_q16 = static_cast<int32_t>((-(static_cast<int64_t>(x_q16) * y_q16) * omz) / denom);
                    m00 = z_q16 + static_cast<int32_t>((yy * omz) / denom);
                    m01 = b_q16;
                    m02 = x_q16;
                    m10 = b_q16;
                    m11 = z_q16 + static_cast<int32_t>((xx * omz) / denom);
                    m12 = y_q16;
                    m20 = -x_q16;
                    m21 = -y_q16;
                    m22 = z_q16;
                } else {
                    m00 = Q16_ONE; m01 = 0;     m02 = 0;
                    m10 = 0;       m11 = z_q16; m12 = 0;
                    m20 = 0;       m21 = 0;     m22 = z_q16;
                }
            }
        }

        if (desc[9] > 0) {
            int32_t ang = sample_roll_track(td, desc[8], desc[9], frame_q16);
            if ((ang & 0xFFFF) != 0) {
                int32_t s = fast_sin_q16(ang);
                int32_t c = fast_cos_q16(ang);
                int32_t n00 = static_cast<int32_t>((static_cast<int64_t>(m00) * c + static_cast<int64_t>(m01) * s) >> 16);
                int32_t n01 = static_cast<int32_t>((static_cast<int64_t>(m01) * c - static_cast<int64_t>(m00) * s) >> 16);
                int32_t n10 = static_cast<int32_t>((static_cast<int64_t>(m10) * c + static_cast<int64_t>(m11) * s) >> 16);
                int32_t n11 = static_cast<int32_t>((static_cast<int64_t>(m11) * c - static_cast<int64_t>(m10) * s) >> 16);
                int32_t n20 = static_cast<int32_t>((static_cast<int64_t>(m20) * c + static_cast<int64_t>(m21) * s) >> 16);
                int32_t n21 = static_cast<int32_t>((static_cast<int64_t>(m21) * c - static_cast<int64_t>(m20) * s) >> 16);
                m00 = n00; m01 = n01;
                m10 = n10; m11 = n11;
                m20 = n20; m21 = n21;
            }
        }

        if (desc[5] > 0) {
            int32_t sx, sy, sz;
            sample_vec3_track(td, desc[4], desc[5], frame_q16, 4, sx, sy, sz);
            m00 = static_cast<int32_t>((static_cast<int64_t>(m00) * sx) >> 16);
            m01 = static_cast<int32_t>((static_cast<int64_t>(m01) * sy) >> 16);
            m02 = static_cast<int32_t>((static_cast<int64_t>(m02) * sz) >> 16);
            m10 = static_cast<int32_t>((static_cast<int64_t>(m10) * sx) >> 16);
            m11 = static_cast<int32_t>((static_cast<int64_t>(m11) * sy) >> 16);
            m12 = static_cast<int32_t>((static_cast<int64_t>(m12) * sz) >> 16);
            m20 = static_cast<int32_t>((static_cast<int64_t>(m20) * sx) >> 16);
            m21 = static_cast<int32_t>((static_cast<int64_t>(m21) * sy) >> 16);
            m22 = static_cast<int32_t>((static_cast<int64_t>(m22) * sz) >> 16);
        }

        out[0]  = m00 >> 4; out[1]  = m01 >> 4; out[2]  = m02 >> 4; out[3]  = tx;
        out[4]  = m10 >> 4; out[5]  = m11 >> 4; out[6]  = m12 >> 4; out[7]  = ty;
        out[8]  = m20 >> 4; out[9]  = m21 >> 4; out[10] = m22 >> 4; out[11] = tz;
    }
}

void midp_3d_mascot_skin(
    int32_t num_bones,
    void *bone_seg_verts,
    void *bone_parent,
    void *bind_mats_412,
    void *action_mats_412,
    void *world_mats_412,
    int32_t num_verts,
    void *v_xyz_s16,
    void *n_xyz_s16,
    void *w_xyz_s32,
    void *wn_xyz_s16,
    void *c_tri_v, int32_t c_vert_count, void *c_pos_q16, void *c_norms_q14,
    void *t_tri_v, int32_t t_vert_count, void *t_pos_q16, void *t_norms_q14) {
    if (num_verts <= 0 || !v_xyz_s16 || !w_xyz_s32) return;

    const int16_t *v_s16 = static_cast<const int16_t *>(v_xyz_s16);
    const int16_t *n_s16 = static_cast<const int16_t *>(n_xyz_s16);
    int32_t *w_s32 = static_cast<int32_t *>(w_xyz_s32);
    int16_t *wn_s16 = static_cast<int16_t *>(wn_xyz_s16);
    const bool has_norms = (n_s16 != nullptr && wn_s16 != nullptr);

    if (num_bones > 0 && bone_seg_verts && bone_parent && bind_mats_412 && world_mats_412) {
        const int32_t *seg_verts = static_cast<const int32_t *>(bone_seg_verts);
        const int32_t *parents = static_cast<const int32_t *>(bone_parent);
        const int32_t *bind = static_cast<const int32_t *>(bind_mats_412);
        const int32_t *act = static_cast<const int32_t *>(action_mats_412);
        int32_t *world = static_cast<int32_t *>(world_mats_412);

        int32_t tmp_local[12];
        int32_t v_cursor = 0;

        for (int32_t b = 0; b < num_bones; b++) {
            const int32_t lo = b * 12;
            const int32_t parent = parents[b];
            const int32_t *local_mat = bind + lo;
            if (act != nullptr && !is_identity_412(act + lo)) {
                mul_mat_412(bind + lo, act + lo, tmp_local);
                local_mat = tmp_local;
            }
            if (parent >= 0 && parent < b) {
                mul_mat_412(world + parent * 12, local_mat, world + lo);
            } else {
                memcpy(world + lo, local_mat, 12 * sizeof(int32_t));
            }

            const int32_t *wm = world + lo;
            const int64_t m00 = wm[0], m01 = wm[1], m02 = wm[2];  const int32_t m03 = wm[3];
            const int64_t m10 = wm[4], m11 = wm[5], m12 = wm[6];  const int32_t m13 = wm[7];
            const int64_t m20 = wm[8], m21 = wm[9], m22 = wm[10]; const int32_t m23 = wm[11];

            int32_t end_v = v_cursor + seg_verts[b];
            if (end_v > num_verts) end_v = num_verts;

            if (has_norms) {
                for (; v_cursor < end_v; v_cursor++) {
                    const int32_t v3 = v_cursor * 3;
                    const int32_t x = v_s16[v3], y = v_s16[v3 + 1], z = v_s16[v3 + 2];
                    w_s32[v3]     = static_cast<int32_t>((m00 * x + m01 * y + m02 * z) >> 12) + m03;
                    w_s32[v3 + 1] = static_cast<int32_t>((m10 * x + m11 * y + m12 * z) >> 12) + m13;
                    w_s32[v3 + 2] = static_cast<int32_t>((m20 * x + m21 * y + m22 * z) >> 12) + m23;
                    const int32_t bx = n_s16[v3], by = n_s16[v3 + 1], bz = n_s16[v3 + 2];
                    wn_s16[v3]     = static_cast<int16_t>(shl_s32(static_cast<int32_t>((m00 * bx + m01 * by + m02 * bz) >> 12), 2));
                    wn_s16[v3 + 1] = static_cast<int16_t>(shl_s32(static_cast<int32_t>((m10 * bx + m11 * by + m12 * bz) >> 12), 2));
                    wn_s16[v3 + 2] = static_cast<int16_t>(shl_s32(static_cast<int32_t>((m20 * bx + m21 * by + m22 * bz) >> 12), 2));
                }
            } else {
                for (; v_cursor < end_v; v_cursor++) {
                    const int32_t v3 = v_cursor * 3;
                    const int32_t x = v_s16[v3], y = v_s16[v3 + 1], z = v_s16[v3 + 2];
                    w_s32[v3]     = static_cast<int32_t>((m00 * x + m01 * y + m02 * z) >> 12) + m03;
                    w_s32[v3 + 1] = static_cast<int32_t>((m10 * x + m11 * y + m12 * z) >> 12) + m13;
                    w_s32[v3 + 2] = static_cast<int32_t>((m20 * x + m21 * y + m22 * z) >> 12) + m23;
                }
            }
        }
    } else {
        const int32_t total = num_verts * 3;
        if (has_norms) {
            for (int32_t i = 0; i < total; i++) {
                w_s32[i] = static_cast<int32_t>(v_s16[i]);
                wn_s16[i] = static_cast<int16_t>(shl_s32(static_cast<int32_t>(n_s16[i]), 2));
            }
        } else {
            for (int32_t i = 0; i < total; i++) {
                w_s32[i] = static_cast<int32_t>(v_s16[i]);
            }
        }
    }

    flatten_mascot_buf(
        w_s32, wn_s16, num_verts,
        static_cast<const int32_t *>(c_tri_v), c_vert_count,
        static_cast<int32_t *>(c_pos_q16), static_cast<int16_t *>(c_norms_q14));
    flatten_mascot_buf(
        w_s32, wn_s16, num_verts,
        static_cast<const int32_t *>(t_tri_v), t_vert_count,
        static_cast<int32_t *>(t_pos_q16), static_cast<int16_t *>(t_norms_q14));
}

} // extern "C"
