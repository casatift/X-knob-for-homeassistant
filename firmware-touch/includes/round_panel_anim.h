#pragma once

#include <algorithm>
#include <cstdint>
#include "lvgl.h"

namespace rp_anim {

inline void exec_tx(void *var, int32_t v) {
  lv_obj_set_style_translate_x(static_cast<lv_obj_t *>(var), v, LV_PART_MAIN);
}

inline void exec_ty(void *var, int32_t v) {
  lv_obj_set_style_translate_y(static_cast<lv_obj_t *>(var), v, LV_PART_MAIN);
}

inline void exec_opa(void *var, int32_t v) {
  lv_obj_set_style_opa(static_cast<lv_obj_t *>(var),
                       (lv_opa_t)std::clamp<int32_t>(v, 0, 255), LV_PART_MAIN);
}

inline void exec_width(void *var, int32_t v) {
  lv_obj_set_width(static_cast<lv_obj_t *>(var), v);
}

inline void slide_x(lv_obj_t *obj, int32_t from_x, uint32_t dur_ms = 170) {
  if (!obj) return;
  lv_anim_delete(obj, exec_tx);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, exec_tx);
  lv_anim_set_values(&a, from_x, 0);
  lv_anim_set_duration(&a, dur_ms);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

inline void slide_y(lv_obj_t *obj, int32_t from_y, uint32_t dur_ms = 160) {
  if (!obj) return;
  lv_anim_delete(obj, exec_ty);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, exec_ty);
  lv_anim_set_values(&a, from_y, 0);
  lv_anim_set_duration(&a, dur_ms);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

inline void fade_in(lv_obj_t *obj, int32_t from_opa = 70, uint32_t dur_ms = 160) {
  if (!obj) return;
  lv_anim_delete(obj, exec_opa);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, exec_opa);
  lv_anim_set_values(&a, from_opa, 255);
  lv_anim_set_duration(&a, dur_ms);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

inline void anim_width(lv_obj_t *obj, int32_t target_w, uint32_t dur_ms = 150) {
  if (!obj) return;
  int32_t cur = lv_obj_get_width(obj);
  if (cur == target_w) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, exec_width);
  lv_anim_set_values(&a, cur, target_w);
  lv_anim_set_duration(&a, dur_ms);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

inline void slide_in_x(lv_obj_t *obj, int dir, int32_t dist = 54, uint32_t dur_ms = 175) {
  if (!obj || dir == 0) return;
  slide_x(obj, dir * dist, dur_ms);
  fade_in(obj, 65, dur_ms);
}

inline void slide_in_y(lv_obj_t *obj, int dir, int32_t dist = 28, uint32_t dur_ms = 165) {
  if (!obj || dir == 0) return;
  slide_y(obj, dir * dist, dur_ms);
  fade_in(obj, 75, dur_ms);
}

}  // namespace rp_anim
