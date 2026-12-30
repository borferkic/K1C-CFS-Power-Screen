#ifndef __FAN_CONTROL_H__
#define __FAN_CONTROL_H__

#include "lvgl/lvgl.h"

// PowerUI card for one fan: icon, name, current value and the Off / 25 / 50 / 75 % / Max selector.
class FanControl {
 public:
  FanControl(lv_obj_t *parent, const char *name, int y, int height, lv_event_cb_t cb, void *user_data);
  ~FanControl();

  lv_obj_t *get_selector() { return selector; }
  int get_selected();  // percentage of the button just touched, or -1
  void update_value(int value);

 private:
  lv_obj_t *cont;
  lv_obj_t *icon_img;
  lv_obj_t *value_label;
  lv_obj_t *selector;
};

#endif // __FAN_CONTROL_H__
