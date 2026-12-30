#ifndef __SQUARE_BUTTON_H__
#define __SQUARE_BUTTON_H__

#include "lvgl/lvgl.h"

// Standard menu tile (Calibrations, Settings): icon tile top-left, optional status pill top-right,
// title and subtitle bottom-left. The tile stretches to its grid cell.
// Compact tile (Calibrations): icon on the left, title and subtitle to its right.
class SquareButton {
 public:
  SquareButton(lv_obj_t *parent,
               const void *button_img,
               const char *text,
               lv_event_cb_t cb,
               void *user_data,
               bool compact = false);
  ~SquareButton();

  lv_obj_t *get_button();
  void set_icon_color(lv_color_t color);
  void set_background_visible(bool visible);
  void set_subtitle(const char *text);
  void set_pill(const char *text, lv_color_t dot);
  void hide_pill();
  void set_active(bool active, lv_color_t active_color);
  void disable();
  void enable();

 private:
  lv_obj_t *button;
  lv_obj_t *icon_tile;
  lv_obj_t *icon;
  lv_obj_t *text_cont;
  lv_obj_t *label;
  lv_obj_t *subtitle = NULL;
  lv_obj_t *pill = NULL;
  bool compact;
  lv_color_t icon_color;
  lv_color_t text_color;
};

#endif // __SQUARE_BUTTON_H__
