/*
 * gfx.c - integer/fixed-point software RGB565 rasterizer (ARM926EJ-S tuned):
 * rectangles, lines, triangles, arcs (0 float/double), image blits with
 * fast paths for untransformed/mirrored opaque & alpha sprites.
 */
#include "gfx.h"

#include <stdlib.h>
#include <string.h>

static inline void plot(Surface *s, const Clip *c, int x, int y, uint16_t color)
{
    if (x >= c->x1 && x < c->x2 && y >= c->y1 && y < c->y2)
        s->px[y * s->w + x] = color;
}

static inline void fill_span16(uint16_t *dst, int n, uint16_t color)
{
    if (n <= 0)
        return;
    if (((uintptr_t)dst & 2u) && n > 0) {
        *dst++ = color;
        n--;
    }
    uint32_t c32 = (uint32_t)color | ((uint32_t)color << 16);
    uint32_t *d32 = (uint32_t *)dst;
    int pairs = n >> 1;
    while (pairs >= 4) {
        d32[0] = c32;
        d32[1] = c32;
        d32[2] = c32;
        d32[3] = c32;
        d32 += 4;
        pairs -= 4;
    }
    while (pairs--)
        *d32++ = c32;
    if (n & 1)
        *(uint16_t *)d32 = color;
}

void gfx_fill_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color)
{
    int x1 = x > c->x1 ? x : c->x1;
    int y1 = y > c->y1 ? y : c->y1;
    int x2 = x + w < c->x2 ? x + w : c->x2;
    int y2 = y + h < c->y2 ? y + h : c->y2;
    if (x1 >= x2 || y1 >= y2)
        return;
    int n = x2 - x1;
    uint16_t *row = s->px + y1 * s->w + x1;
    fill_span16(row, n, color);
    size_t bytes = (size_t)n * 2u;
    for (int yy = y1 + 1; yy < y2; yy++)
        memcpy(s->px + yy * s->w + x1, row, bytes);
}

void gfx_line(Surface *s, const Clip *c, int x1, int y1, int x2, int y2, uint16_t color, bool dotted)
{
    if (y1 == y2 && !dotted) {
        if (x1 > x2) { int t = x1; x1 = x2; x2 = t; }
        gfx_fill_rect(s, c, x1, y1, x2 - x1 + 1, 1, color);
        return;
    }
    if (x1 == x2 && !dotted) {
        if (y1 > y2) { int t = y1; y1 = y2; y2 = t; }
        gfx_fill_rect(s, c, x1, y1, 1, y2 - y1 + 1, color);
        return;
    }
    int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
    int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
    int err = dx + dy;
    for (int step = 0;; step++) {
        if (!dotted || (step & 2) == 0)
            plot(s, c, x1, y1, color);
        if (x1 == x2 && y1 == y2)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x1 += sx; }
        if (e2 <= dx) { err += dx; y1 += sy; }
    }
}

void gfx_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color, bool dotted)
{
    if (w < 0 || h < 0)
        return;
    if (w == 0 || h == 0) {
        gfx_line(s, c, x, y, x + w, y + h, color, dotted);
        return;
    }
    gfx_line(s, c, x, y, x + w, y, color, dotted);
    gfx_line(s, c, x, y + h, x + w, y + h, color, dotted);
    gfx_line(s, c, x, y + 1, x, y + h - 1, color, dotted);
    gfx_line(s, c, x + w, y + 1, x + w, y + h - 1, color, dotted);
}

/* Scanline triangle fill with precomputed Q16.16 edge slopes (0 divisions in inner loop). */
void gfx_fill_triangle(Surface *s, const Clip *c, int x1, int y1, int x2, int y2,
                       int x3, int y3, uint16_t color)
{
    int t;
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y2 > y3) { t = y2; y2 = y3; y3 = t; t = x2; x2 = x3; x3 = t; }
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y1 == y3) {
        int lo = x1 < x2 ? x1 : x2, hi = x1 > x2 ? x1 : x2;
        if (x3 < lo) lo = x3;
        if (x3 > hi) hi = x3;
        gfx_fill_rect(s, c, lo, y1, hi - lo + 1, 1, color);
        return;
    }
    int ystart = y1 > c->y1 ? y1 : c->y1;
    int yend = y3 < c->y2 - 1 ? y3 : c->y2 - 1;
    if (ystart > yend)
        return;

    int32_t dxa = (int32_t)(((int64_t)(x3 - x1) * 65536) / (y3 - y1));
    int32_t dxb1 = (y2 != y1) ? (int32_t)(((int64_t)(x2 - x1) * 65536) / (y2 - y1)) : 0;
    int32_t dxb2 = (y3 != y2) ? (int32_t)(((int64_t)(x3 - x2) * 65536) / (y3 - y2)) : 0;

    int32_t xa = (int32_t)(x1 * 65536) + dxa * (ystart - y1);
    int ysplit = (y2 == y3) ? yend + 1 : y2;

    int y = ystart;
    if (y < ysplit) {
        int y_lim = ysplit - 1 < yend ? ysplit - 1 : yend;
        int32_t xb = (y2 == y1) ? (int32_t)(x2 * 65536)
                                : (int32_t)(x1 * 65536) + dxb1 * (y - y1);
        for (; y <= y_lim; y++, xa += dxa, xb += dxb1) {
            int32_t a = xa, b = xb;
            if (a > b) { int32_t tmp = a; a = b; b = tmp; }
            int l = (a + 0x8000) >> 16, r = (b + 0x8000) >> 16;
            if (l < c->x1) l = c->x1;
            if (r >= c->x2) r = c->x2 - 1;
            if (l <= r)
                fill_span16(s->px + y * s->w + l, r - l + 1, color);
        }
    }
    if (y <= yend) {
        int32_t xb = (int32_t)(x2 * 65536) + dxb2 * (y - y2);
        for (; y <= yend; y++, xa += dxa, xb += dxb2) {
            int32_t a = xa, b = xb;
            if (a > b) { int32_t tmp = a; a = b; b = tmp; }
            int l = (a + 0x8000) >> 16, r = (b + 0x8000) >> 16;
            if (l < c->x1) l = c->x1;
            if (r >= c->x2) r = c->x2 - 1;
            if (l <= r)
                fill_span16(s->px + y * s->w + l, r - l + 1, color);
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Arcs (100% integer fixed-point, zero float/double)                       */

/* Angle in degrees [0, 360) of (dx, -dy) CCW from +X axis.
 * Uses Q12 octant polynomial (max error ~0.3 deg, 0 float/LUT). */
static int angle_of_fixed(int32_t dx, int32_t dy)
{
    int32_t ax = dx < 0 ? -dx : dx;
    int32_t ay = dy < 0 ? -dy : dy;
    if (ax == 0 && ay == 0)
        return 0;

    int32_t z;
    bool    steep = ay > ax;
    if (!steep)
        z = (ay << 12) / ax;
    else
        z = (ax << 12) / ay;

    /* 45*z + z*(1-z)*(14 + 3.83*z) in Q12 degrees */
    int32_t one_m_z = 4096 - z;
    int32_t c = (14 << 12) + ((15688 * z) >> 12);
    int32_t corr = (((z * one_m_z) >> 12) * c) >> 12;
    int32_t a_q12 = 45 * z + corr;
    if (steep)
        a_q12 = (90 << 12) - a_q12;

    int ang = (int)((a_q12 + 2048) >> 12);
    if (dx < 0) ang = 180 - ang;
    if (dy < 0) ang = 360 - ang;
    if (ang >= 360) ang -= 360;
    if (ang < 0) ang += 360;
    return ang;
}

static inline bool in_arc_norm(int ang, int start_norm, int arc_abs)
{
    int d = ang - start_norm;
    if (d < 0)
        d += 360;
    return d <= arc_abs;
}

void gfx_arc(Surface *s, const Clip *c, int x, int y, int w, int h, int start, int arc,
             uint16_t color, bool fill)
{
    if (w < 0 || h < 0 || arc == 0)
        return;
    if (w == 0 || h == 0) {
        gfx_line(s, c, x, y, x + w, y + h, color, false);
        return;
    }
    int y1 = y > c->y1 ? y : c->y1;
    int y2 = y + h < c->y2 - 1 ? y + h : c->y2 - 1;
    int x1 = x > c->x1 ? x : c->x1;
    int x2 = x + w < c->x2 - 1 ? x + w : c->x2 - 1;
    if (x1 > x2 || y1 > y2)
        return;

    bool full_circle = (arc >= 360 || arc <= -360);
    int  start_norm = start;
    int  arc_abs = arc;
    if (!full_circle) {
        if (arc_abs < 0) {
            start_norm += arc_abs;
            arc_abs = -arc_abs;
        }
        start_norm %= 360;
        if (start_norm < 0)
            start_norm += 360;
    }

    /* Precompute Q16 reciprocals once per arc (0 divisions in pixel loop).
     * u = 2*px + off - (2*x + w) in [-w..+w]; nx_q12 = (u * rx_inv) >> 4 in [-4096..+4096]. */
    int32_t rx_inv = (1 << 16) / w;
    int32_t ry_inv = (1 << 16) / h;
    int32_t cx2 = 2 * x + w;
    int32_t cy2 = 2 * y + h;
    int32_t off = fill ? 1 : 0;

    const int32_t R2 = 1 << 24;   /* 1.0^2 in Q24 */
    int32_t d_hi = R2, d_lo = 0;
    if (!fill) {
        /* tol = 2.0 / min(w/2, h/2) = 4.0 / min(w, h) in Q24 = (max_inv << 10) */
        int32_t max_inv = rx_inv > ry_inv ? rx_inv : ry_inv;
        int32_t tol24 = max_inv << 10;
        d_hi = R2 + (tol24 >> 1);
        d_lo = R2 - tol24;
    }

    for (int py = y1; py <= y2; py++) {
        int32_t ny = ((2 * py + off - cy2) * ry_inv) >> 4;
        int32_t ny2 = ny * ny;
        if (ny2 > d_hi)
            continue;
        uint16_t *row = s->px + py * s->w;
        int32_t   nx_step = rx_inv >> 3; /* step of 2*rx_inv >> 4 per px */
        int32_t   nx = ((2 * x1 + off - cx2) * rx_inv) >> 4;

        if (full_circle && fill) {
            int32_t lim = R2 - ny2;
            for (int px = x1; px <= x2; px++, nx += nx_step) {
                if (nx * nx <= lim)
                    row[px] = color;
            }
        } else if (fill) {
            int32_t lim = R2 - ny2;
            for (int px = x1; px <= x2; px++, nx += nx_step) {
                if (nx * nx <= lim && in_arc_norm(angle_of_fixed(nx, -ny), start_norm, arc_abs))
                    row[px] = color;
            }
        } else if (full_circle) {
            for (int px = x1; px <= x2; px++, nx += nx_step) {
                int32_t d = nx * nx + ny2;
                if (d <= d_hi && d >= d_lo)
                    row[px] = color;
            }
        } else {
            for (int px = x1; px <= x2; px++, nx += nx_step) {
                int32_t d = nx * nx + ny2;
                if (d <= d_hi && d >= d_lo &&
                    in_arc_norm(angle_of_fixed(nx, -ny), start_norm, arc_abs))
                    row[px] = color;
            }
        }
    }
}

void gfx_round_rect(Surface *s, const Clip *c, int x, int y, int w, int h, int aw, int ah,
                    uint16_t color, bool fill)
{
    if (w < 0 || h < 0)
        return;
    if (aw < 0) aw = -aw;
    if (ah < 0) ah = -ah;
    if (aw > w) aw = w;
    if (ah > h) ah = h;
    int rw = aw / 2, rh = ah / 2;
    if (fill) {
        gfx_fill_rect(s, c, x + rw, y, w - 2 * rw, h, color);
        gfx_fill_rect(s, c, x, y + rh, rw, h - 2 * rh, color);
        gfx_fill_rect(s, c, x + w - rw, y + rh, rw, h - 2 * rh, color);
        gfx_arc(s, c, x, y, aw, ah, 90, 90, color, true);
        gfx_arc(s, c, x + w - aw, y, aw, ah, 0, 90, color, true);
        gfx_arc(s, c, x, y + h - ah, aw, ah, 180, 90, color, true);
        gfx_arc(s, c, x + w - aw, y + h - ah, aw, ah, 270, 90, color, true);
    } else {
        gfx_line(s, c, x + rw, y, x + w - rw, y, color, false);
        gfx_line(s, c, x + rw, y + h, x + w - rw, y + h, color, false);
        gfx_line(s, c, x, y + rh, x, y + h - rh, color, false);
        gfx_line(s, c, x + w, y + rh, x + w, y + h - rh, color, false);
        gfx_arc(s, c, x, y, aw, ah, 90, 90, color, false);
        gfx_arc(s, c, x + w - aw, y, aw, ah, 0, 90, color, false);
        gfx_arc(s, c, x, y + h - ah, aw, ah, 180, 90, color, false);
        gfx_arc(s, c, x + w - aw, y + h - ah, aw, ah, 270, 90, color, false);
    }
}

/* ------------------------------------------------------------------------ */
/* Blits (fast pointer-walking paths for TRANS_NONE and TRANS_MIRROR)       */

void gfx_blit(Surface *dst, const Clip *c, const Surface *src, int sx, int sy, int w, int h,
              int transform, int dx, int dy)
{
    bool swap = transform >= 4;   /* the ROT90/ROT270 family swaps axes */
    int  dw = swap ? h : w, dh = swap ? w : h;

    int x1 = dx > c->x1 ? dx : c->x1;
    int y1 = dy > c->y1 ? dy : c->y1;
    int x2 = dx + dw < c->x2 ? dx + dw : c->x2;
    int y2 = dy + dh < c->y2 ? dy + dh : c->y2;
    if (x1 >= x2 || y1 >= y2)
        return;

    int n = x2 - x1;

    /* Fast path 1: untransformed opaque copy. */
    if (transform == TRANS_NONE && !src->alpha) {
        size_t bytes = (size_t)n * 2u;
        int    sx0 = sx + (x1 - dx);
        if (src != dst) {
            for (int y = y1; y < y2; y++)
                memcpy(dst->px + y * dst->w + x1,
                       src->px + (sy + y - dy) * src->w + sx0, bytes);
        } else if (dy < sy) {
            for (int y = y1; y < y2; y++)
                memmove(dst->px + y * dst->w + x1,
                        src->px + (sy + y - dy) * src->w + sx0, bytes);
        } else {
            for (int y = y2 - 1; y >= y1; y--)
                memmove(dst->px + y * dst->w + x1,
                        src->px + (sy + y - dy) * src->w + sx0, bytes);
        }
        return;
    }

    /* Fast path 2: untransformed alpha sprite (most common J2ME sprite draw). */
    if (transform == TRANS_NONE && src->alpha && src != dst) {
        int sx0 = sx + (x1 - dx);
        for (int y = y1; y < y2; y++) {
            int soff = (sy + y - dy) * src->w + sx0;
            const uint16_t *sp = src->px + soff;
            const uint8_t  *ap = src->alpha + soff;
            uint16_t       *dp = dst->px + y * dst->w + x1;
            int rem = n;
            while (rem >= 4 && (((uintptr_t)ap & 3u) == 0)) {
                uint32_t a4 = *(const uint32_t *)ap;
                if (a4 == 0u) {
                    sp += 4; ap += 4; dp += 4; rem -= 4;
                    continue;
                }
                if (a4 == 0xFFFFFFFFu) {
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
                    sp += 4; ap += 4; dp += 4; rem -= 4;
                    continue;
                }
                for (int k = 0; k < 4; k++) {
                    uint8_t a = ap[k];
                    if (a == 255)
                        dp[k] = sp[k];
                    else if (a)
                        dp[k] = gfx_blend(dp[k], sp[k], a);
                }
                sp += 4; ap += 4; dp += 4; rem -= 4;
            }
            while (rem > 0) {
                uint8_t a = *ap++;
                uint16_t p = *sp++;
                if (a == 255)
                    *dp = p;
                else if (a)
                    *dp = gfx_blend(*dp, p, a);
                dp++;
                rem--;
            }
        }
        return;
    }

    /* Fast path 3: horizontally mirrored sprite (common for left/right character facing). */
    if (transform == TRANS_MIRROR && src != dst) {
        int sx_end = sx + (w - 1) - (x1 - dx);
        if (!src->alpha) {
            for (int y = y1; y < y2; y++) {
                const uint16_t *sp = src->px + (sy + y - dy) * src->w + sx_end;
                uint16_t       *dp = dst->px + y * dst->w + x1;
                for (int i = 0; i < n; i++)
                    dp[i] = *sp--;
            }
        } else {
            for (int y = y1; y < y2; y++) {
                int soff = (sy + y - dy) * src->w + sx_end;
                const uint16_t *sp = src->px + soff;
                const uint8_t  *ap = src->alpha + soff;
                uint16_t       *dp = dst->px + y * dst->w + x1;
                for (int i = 0; i < n; i++, sp--, ap--) {
                    uint8_t a = *ap;
                    if (a == 255)
                        dp[i] = *sp;
                    else if (a)
                        dp[i] = gfx_blend(dp[i], *sp, a);
                }
            }
        }
        return;
    }

    /* General path: remaining 6 transforms (ROT90/180/270 + mirrors) and self-blit. */
    int u0, v0, ux, vx, uy, vy;
    switch (transform) {
    default:
    case TRANS_NONE:          u0 = 0;     v0 = 0;     ux = 1;  vx = 0;  uy = 0;  vy = 1;  break;
    case TRANS_MIRROR:        u0 = w - 1; v0 = 0;     ux = -1; vx = 0;  uy = 0;  vy = 1;  break;
    case TRANS_MIRROR_ROT180: u0 = 0;     v0 = h - 1; ux = 1;  vx = 0;  uy = 0;  vy = -1; break;
    case TRANS_ROT180:        u0 = w - 1; v0 = h - 1; ux = -1; vx = 0;  uy = 0;  vy = -1; break;
    case TRANS_ROT90:         u0 = 0;     v0 = h - 1; ux = 0;  vx = -1; uy = 1;  vy = 0;  break;
    case TRANS_ROT270:        u0 = w - 1; v0 = 0;     ux = 0;  vx = 1;  uy = -1; vy = 0;  break;
    case TRANS_MIRROR_ROT90:  u0 = w - 1; v0 = h - 1; ux = 0;  vx = -1; uy = -1; vy = 0;  break;
    case TRANS_MIRROR_ROT270: u0 = 0;     v0 = 0;     ux = 0;  vx = 1;  uy = 1;  vy = 0;  break;
    }

    uint16_t *tmp = NULL;
    const uint16_t *spx = src->px;
    int sstride = src->w;
    if (src == dst) {
        tmp = malloc((size_t)w * (size_t)h * 2u);
        if (!tmp)
            return;
        for (int y = 0; y < h; y++)
            memcpy(tmp + y * w, src->px + (sy + y) * src->w + sx, (size_t)w * 2u);
        spx = tmp;
        sstride = w;
        sx = sy = 0;
    }

    int step = vx * sstride + ux;
    for (int y = y1; y < y2; y++) {
        int ddx = x1 - dx, ddy = y - dy;
        int u = u0 + ux * ddx + uy * ddy;
        int v = v0 + vx * ddx + vy * ddy;
        int si = (sy + v) * sstride + sx + u;
        uint16_t *out = dst->px + y * dst->w + x1;
        if (src->alpha && !tmp) {
            for (int x = x1; x < x2; x++, si += step, out++) {
                uint8_t a = src->alpha[si];
                if (a == 255)
                    *out = spx[si];
                else if (a)
                    *out = gfx_blend(*out, spx[si], a);
            }
        } else {
            for (int x = x1; x < x2; x++, si += step, out++)
                *out = spx[si];
        }
    }
    free(tmp);
}

void gfx_draw_rgb(Surface *dst, const Clip *c, const int32_t *rgb, int offset, int scan,
                  int x, int y, int w, int h, bool alpha)
{
    int x1 = x > c->x1 ? x : c->x1;
    int y1 = y > c->y1 ? y : c->y1;
    int x2 = x + w < c->x2 ? x + w : c->x2;
    int y2 = y + h < c->y2 ? y + h : c->y2;
    if (x1 >= x2 || y1 >= y2)
        return;
    int n = x2 - x1;
    if (!alpha) {
        for (int yy = y1; yy < y2; yy++) {
            const int32_t *row = rgb + offset + (yy - y) * scan + (x1 - x);
            uint16_t      *out = dst->px + yy * dst->w + x1;
            for (int i = 0; i < n; i++)
                out[i] = gfx_pack((uint32_t)row[i]);
        }
    } else {
        for (int yy = y1; yy < y2; yy++) {
            const int32_t *row = rgb + offset + (yy - y) * scan + (x1 - x);
            uint16_t      *out = dst->px + yy * dst->w + x1;
            for (int i = 0; i < n; i++) {
                uint32_t argb = (uint32_t)row[i];
                unsigned a = argb >> 24;
                if (a == 255u)
                    out[i] = gfx_pack(argb);
                else if (a)
                    out[i] = gfx_blend(out[i], gfx_pack(argb), a);
            }
        }
    }
}
