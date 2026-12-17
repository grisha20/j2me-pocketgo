/*
 * m3g_bridge.c - Zero-copy Nano-Java native bindings for JSR-184 M3G and
 * Mascot Capsule v3, sharing RGB565 Image surfaces directly from the
 * non-moving VM heap.
 */
#include "m3g_bridge.h"
#include "m3g_compat.h"
#include "midp_m3g_imports.h"
#include "../vm/vm.h"
#include "../pal/pal.h"
#include "../util/inflate.h"

#include <stdlib.h>
#include <string.h>

#define MAX_3D_IMAGES 512

typedef struct ImgSlot {
    MidpImage img;
    Object   *java_img;
} ImgSlot;

static ImgSlot g_slots[MAX_3D_IMAGES];
static int     g_next_slot = 1;
static bool    g_fields_ready;
static Field  *f_img_w, *f_img_h, *f_img_px, *f_img_al, *f_img_mut, *f_img_h3d;
static Field  *f_addr_ref;

static void free_tex_mip(MidpTexMip *mip)
{
    if (!mip) return;
    for (int i = 0; i < 3; i++) {
        free(mip->rgb565[i]);
        free(mip->alpha[i]);
    }
    free(mip);
}

static Field *req_field(const char *cls, const char *name, const char *desc)
{
    Class *c = class_load(cls);
    Field *f = c ? class_find_field(c, name, desc) : NULL;
    if (!f)
        nj_fatal("m3g_bridge: missing field %s.%s", cls, name);
    return f;
}

static void ensure_fields(void)
{
    if (g_fields_ready) return;
    const char *I = "javax/microedition/lcdui/Image";
    f_img_w   = req_field(I, "width", "I");
    f_img_h   = req_field(I, "height", "I");
    f_img_px  = req_field(I, "pixels", "[S");
    f_img_al  = req_field(I, "alpha", "[B");
    f_img_mut = req_field(I, "mutable", "Z");
    f_img_h3d = req_field(I, "handle3d", "I");
    f_addr_ref = req_field("org/teavm/interop/Address", "ref", "Ljava/lang/Object;");
    g_fields_ready = true;
}

static inline void *addr_ptr(Object *addr)
{
    if (!addr) return NULL;
    Object *arr = GET_REF(addr, f_addr_ref);
    return arr ? (void *)ARRAY_DATA(arr, uint8_t) : NULL;
}

static uint8_t detect_alpha_mode(const uint8_t *alpha, int32_t n)
{
    if (!alpha) return MIDP_ALPHA_OPAQUE;
    bool has_zero = false;
    for (int32_t i = 0; i < n; i++) {
        uint8_t a = alpha[i];
        if (a != 0u && a != 255u)
            return MIDP_ALPHA_8BIT;
        if (a == 0u)
            has_zero = true;
    }
    return has_zero ? MIDP_ALPHA_BITMASK_1BIT : MIDP_ALPHA_OPAQUE;
}

static void sync_slot_from_java(ImgSlot *sl, Object *img_obj)
{
    Object *px = GET_REF(img_obj, f_img_px);
    Object *al = GET_REF(img_obj, f_img_al);
    sl->java_img = img_obj;
    sl->img.width = GET_INT(img_obj, f_img_w);
    sl->img.height = GET_INT(img_obj, f_img_h);
    sl->img.rgb565 = px ? ARRAY_DATA(px, uint16_t) : NULL;
    sl->img.alpha = al ? ARRAY_DATA(al, uint8_t) : NULL;
    sl->img.is_mutable = GET_INT(img_obj, f_img_mut) ? 1u : 0u;
    sl->img.in_use = 1u;
}

static int register_or_sync_image(Object *img_obj)
{
    if (!img_obj) return 0;
    ensure_fields();
    int h = GET_INT(img_obj, f_img_h3d);
    if (h > 0 && h < MAX_3D_IMAGES && g_slots[h].java_img == img_obj) {
        sync_slot_from_java(&g_slots[h], img_obj);
        return h;
    }
    /* Allocate a new handle (wrap around and recycle oldest slot if exhausted). */
    int slot = -1;
    for (int i = 0; i < MAX_3D_IMAGES - 1; i++) {
        int cand = g_next_slot;
        g_next_slot = (g_next_slot + 1 >= MAX_3D_IMAGES) ? 1 : g_next_slot + 1;
        if (!g_slots[cand].img.in_use) {
            slot = cand;
            break;
        }
    }
    if (slot < 0) {
        slot = g_next_slot;
        g_next_slot = (g_next_slot + 1 >= MAX_3D_IMAGES) ? 1 : g_next_slot + 1;
        free_tex_mip(g_slots[slot].img.tex_mip);
        if (g_slots[slot].java_img && heap_is_object(g_slots[slot].java_img))
            SET_INT(g_slots[slot].java_img, f_img_h3d, 0);
        memset(&g_slots[slot], 0, sizeof g_slots[slot]);
    }

    sync_slot_from_java(&g_slots[slot], img_obj);
    g_slots[slot].img.alpha_mode = detect_alpha_mode(
        g_slots[slot].img.alpha, g_slots[slot].img.width * g_slots[slot].img.height);
    SET_INT(img_obj, f_img_h3d, slot);
    return slot;
}

/* ---- C callbacks expected by midp_m3g_*.cpp ---- */

const MidpImage *midp_image_get(int32_t handle)
{
    return midp_image_slot_mut(handle);
}

MidpImage *midp_image_slot_mut(int32_t handle)
{
    if (handle <= 0 || handle >= MAX_3D_IMAGES || !g_slots[handle].img.in_use)
        return NULL;
    return &g_slots[handle].img;
}

uint32_t midp_plat_ticks_ms(void)
{
    return (uint32_t)pal_time_ms();
}

bool midp_profile_enabled(void)
{
    return false;
}

void midp_profile_add_3d(uint32_t ms, uint32_t calls, uint32_t tris)
{
    (void)ms; (void)calls; (void)tris;
}

/* ---- Nano-Java native methods ---- */

static int N_Image_internalHandle(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    ret[0].i = register_or_sync_image(args[0].ref);
    return NATIVE_OK;
}

static int N_bindTarget(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_bind_target(args[0].i, args[1].i, args[2].i, (uint32_t)args[3].i);
    return NATIVE_OK;
}

static int N_drawBackground(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_draw_background(args[0].i, (uint32_t)args[1].i,
                            args[2].i, args[3].i,
                            args[4].i, args[5].i, args[6].i, args[7].i);
    return NATIVE_OK;
}

static int N_setViewport(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    midp_3d_set_viewport(args[0].i, args[1].i, args[2].i, args[3].i);
    return NATIVE_OK;
}

static int N_setCamera(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_set_camera(addr_ptr(args[0].ref), addr_ptr(args[1].ref));
    return NATIVE_OK;
}

static int N_setLight(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    midp_3d_set_light((uint32_t)args[0].i, (uint32_t)args[1].i,
                      args[2].i, args[3].i, args[4].i, args[5].i);
    return NATIVE_OK;
}

static int N_aabbVisible(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    ensure_fields();
    ret[0].i = midp_3d_aabb_visible(addr_ptr(args[0].ref), addr_ptr(args[1].ref));
    return NATIVE_OK;
}

static int N_drawTriangles(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_draw_triangles(
        addr_ptr(args[0].ref),
        addr_ptr(args[1].ref), args[2].i,
        addr_ptr(args[3].ref),
        addr_ptr(args[4].ref),
        addr_ptr(args[5].ref),
        addr_ptr(args[6].ref), args[7].i,
        args[8].i, args[9].i, args[10].i, args[11].i, args[12].i);
    return NATIVE_OK;
}

static int N_m3gSkin(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_m3g_skin(
        addr_ptr(args[0].ref), args[1].i,
        addr_ptr(args[2].ref),
        addr_ptr(args[3].ref),
        addr_ptr(args[4].ref),
        addr_ptr(args[5].ref),
        addr_ptr(args[6].ref),
        addr_ptr(args[7].ref),
        args[8].i,
        addr_ptr(args[9].ref),
        addr_ptr(args[10].ref));
    return NATIVE_OK;
}

static int N_mascotEvalAction(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_mascot_eval_action(
        args[0].i, args[1].i,
        addr_ptr(args[2].ref),
        addr_ptr(args[3].ref),
        addr_ptr(args[4].ref));
    return NATIVE_OK;
}

static int N_mascotSkin(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    ensure_fields();
    midp_3d_mascot_skin(
        args[0].i,
        addr_ptr(args[1].ref),
        addr_ptr(args[2].ref),
        addr_ptr(args[3].ref),
        addr_ptr(args[4].ref),
        addr_ptr(args[5].ref),
        args[6].i,
        addr_ptr(args[7].ref),
        addr_ptr(args[8].ref),
        addr_ptr(args[9].ref),
        addr_ptr(args[10].ref),
        addr_ptr(args[11].ref), args[12].i, addr_ptr(args[13].ref), addr_ptr(args[14].ref),
        addr_ptr(args[15].ref), args[16].i, addr_ptr(args[17].ref), addr_ptr(args[18].ref));
    return NATIVE_OK;
}

static int N_cZlibInflate(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    ensure_fields();
    const uint8_t *src = (const uint8_t *)addr_ptr(args[0].ref);
    int32_t src_len = args[1].i;
    uint8_t *dst = (uint8_t *)addr_ptr(args[2].ref);
    int32_t dst_len = args[3].i;
    if (!src || !dst || src_len <= 0 || dst_len <= 0) {
        ret[0].i = -1;
        return NATIVE_OK;
    }
    ret[0].i = nj_zlib_inflate(dst, (uint32_t)dst_len, src, (uint32_t)src_len);
    return NATIVE_OK;
}

static int N_cImgSetM3gBytes(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    ensure_fields();
    int32_t handle = args[0].i;
    int32_t x = args[1].i, y = args[2].i, w = args[3].i, h = args[4].i;
    int32_t fmt = args[5].i;
    const uint8_t *src = (const uint8_t *)addr_ptr(args[6].ref);
    int32_t src_len = args[7].i;

    MidpImage *im = midp_image_slot_mut(handle);
    if (!im || !im->rgb565 || !src || w <= 0 || h <= 0 ||
        x < 0 || y < 0 || x + w > im->width || y + h > im->height) {
        ret[0].i = 0;
        return NATIVE_OK;
    }

    /* M3G Image2D formats: ALPHA=96, LUMINANCE=97, LUMINANCE_ALPHA=98, RGB=99, RGBA=100 */
    int bpp = (fmt == 100) ? 4 : (fmt == 99) ? 3 : (fmt == 98) ? 2 : 1;
    if (src_len < w * h * bpp) {
        ret[0].i = 0;
        return NATIVE_OK;
    }
    const uint8_t *p = src;
    for (int32_t dy = 0; dy < h; dy++) {
        uint16_t *drow = im->rgb565 + (size_t)(y + dy) * (size_t)im->width + (size_t)x;
        uint8_t  *arow = im->alpha ? im->alpha + (size_t)(y + dy) * (size_t)im->width + (size_t)x : NULL;
        for (int32_t dx = 0; dx < w; dx++, p += bpp) {
            uint8_t r = 255, g = 255, b = 255, a = 255;
            if (fmt == 99) { r = p[0]; g = p[1]; b = p[2]; }
            else if (fmt == 100) { r = p[0]; g = p[1]; b = p[2]; a = p[3]; }
            else if (fmt == 97) { r = g = b = p[0]; }
            else if (fmt == 98) { r = g = b = p[0]; a = p[1]; }
            else { a = p[0]; }
            drow[dx] = midp_rgb888_to_565(r, g, b);
            if (arow) arow[dx] = a;
        }
    }
    if (im->tex_mip) {
        free_tex_mip(im->tex_mip);
        im->tex_mip = NULL;
    }
    ret[0].i = 1;
    return NATIVE_OK;
}

static const NativeEntry m3g_natives[] = {
    {"javax/microedition/lcdui/Image", "internalHandle", "()I", N_Image_internalHandle},
    {"jar2pocketgo/Native3DBridge", "bindTarget", "(IIII)V", N_bindTarget},
    {"jar2pocketgo/Native3DBridge", "drawBackground", "(IIIIIIII)V", N_drawBackground},
    {"jar2pocketgo/Native3DBridge", "setViewport", "(IIII)V", N_setViewport},
    {"jar2pocketgo/Native3DBridge", "setCamera", NULL, N_setCamera},
    {"jar2pocketgo/Native3DBridge", "setLight", "(IIIIII)V", N_setLight},
    {"jar2pocketgo/Native3DBridge", "aabbVisible", NULL, N_aabbVisible},
    {"jar2pocketgo/Native3DBridge", "drawTriangles", NULL, N_drawTriangles},
    {"jar2pocketgo/Native3DBridge", "m3gSkin", NULL, N_m3gSkin},
    {"jar2pocketgo/Native3DBridge", "mascotEvalAction", NULL, N_mascotEvalAction},
    {"jar2pocketgo/Native3DBridge", "mascotSkin", NULL, N_mascotSkin},
    {"jar2pocketgo/NativeBridge", "cZlibInflate", NULL, N_cZlibInflate},
    {"jar2pocketgo/NativeBridge", "cImgSetM3gBytes", NULL, N_cImgSetM3gBytes},
    {NULL, NULL, NULL, NULL}
};

void m3g_bridge_init(void)
{
    memset(g_slots, 0, sizeof g_slots);
    g_next_slot = 1;
    g_fields_ready = false;
    native_register(m3g_natives);
}

void m3g_bridge_shutdown(void)
{
    midp_3d_shutdown();
    for (int i = 0; i < MAX_3D_IMAGES; i++)
        free_tex_mip(g_slots[i].img.tex_mip);
    memset(g_slots, 0, sizeof g_slots);
    g_next_slot = 1;
    g_fields_ready = false;
}
