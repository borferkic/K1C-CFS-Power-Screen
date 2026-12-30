#ifndef __NUMPAD_H__
#define __NUMPAD_H__

#include "lvgl/lvgl.h"

#include <functional>
#include <string>
#include <vector>

// Keypad for a temperature: it fills the parent. Left: what is being set, the value and quick values; right: the keys.
class Numpad {
 public:
  struct Request {
    const void *owner = NULL;  // who is asking, for set_detail()
    const lv_img_dsc_t *icon = NULL;
    lv_color_t color;
    std::string name;
    std::string detail;        // muted line under the name
    std::vector<int> presets;  // up to six quick values
    bool can_turn_off = false;
    std::function<void(double)> on_value;
  };

  Numpad(lv_obj_t *parent);
  ~Numpad();

  void open(const Request &request);
  void close();  // hides the keypad without sending anything
  // Live detail line; ignored unless the keypad is open for that owner.
  void set_detail(const void *owner, const std::string &detail);

  // Quick values and detail line for a heater of the printer.
  static std::vector<int> heater_presets(const std::string &heater);
  static std::string heater_detail(int value, int target);

  void handle_key();
  void handle_button(lv_event_t *event);

 private:
  void refresh_value();
  void accept(double v);

  Request request;
  std::string typed;
  lv_obj_t *cont;
  lv_obj_t *icon_box;
  lv_obj_t *name_label;
  lv_obj_t *detail_label;
  lv_obj_t *value_label;
  lv_obj_t *preset_btns[6];
  lv_obj_t *off_btn;
  lv_obj_t *close_btn;
  lv_obj_t *keys;
};

#endif // __NUMPAD_H__
