#ifndef MIDP_M3G_IMPORTS_H
#define MIDP_M3G_IMPORTS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Blending modes for 3D triangles */
enum {
    MIDP_3D_BLEND_REPLACE  = 0,
    MIDP_3D_BLEND_ALPHA    = 1,
    MIDP_3D_BLEND_MODULATE = 2,
    MIDP_3D_BLEND_ADD      = 3,
    MIDP_3D_BLEND_HALF     = 4,
    MIDP_3D_BLEND_SUB      = 5
};

/* Culling modes */
enum {
    MIDP_3D_CULL_BACK  = 0,
    MIDP_3D_CULL_FRONT = 1,
    MIDP_3D_CULL_NONE  = 2
};

void midp_3d_bind_target(int32_t img_handle, int32_t clear_color_flag, int32_t clear_depth_flag, uint32_t bg_argb);
void midp_3d_draw_background(int32_t img_handle, uint32_t bg_argb,
                             int32_t mode_x, int32_t mode_y,
                             int32_t crop_x, int32_t crop_y, int32_t crop_w, int32_t crop_h);
void midp_3d_set_viewport(int32_t x, int32_t y, int32_t w, int32_t h);
void midp_3d_set_camera(void *proj_q16, void *view_q16);
void midp_3d_set_light(uint32_t ambient_rgb, uint32_t dir_rgb,
                       int32_t dx_q16, int32_t dy_q16, int32_t dz_q16, int32_t enable_lighting);
int32_t midp_3d_aabb_visible(const void *model_q16, const void *bounds_q16);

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
    int32_t z_write);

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
    void *out_norm_q14);

void midp_3d_mascot_eval_action(
    int32_t num_bones,
    int32_t frame_q16,
    void *bone_desc,
    void *track_data,
    void *out_mats_412);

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
    void *t_tri_v, int32_t t_vert_count, void *t_pos_q16, void *t_norms_q14);

#ifdef __cplusplus
}
#endif

#endif /* MIDP_M3G_IMPORTS_H */
