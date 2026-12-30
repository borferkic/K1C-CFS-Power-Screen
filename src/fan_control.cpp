#include "fan_control.h"
#include "powerui.h"

#include <string>

LV_IMG_DECLARE(fan_on);

using namespace powerui;

namespace {
const char *STEP_MAP[] = {"Off", "25%", "50%", "75%", "Max", ""};
constexpr int STEP_VALUES[] = {0, 25, 50, 75, 100};
}

FanControl::FanControl(lv_obj_t *parent, const char *name, int y, int height, lv_event_cb_t cb, void *user_data)
  : cont(card(parent, 12, y, 712, height))
{
  const int top = (height - 44) / 2;
  lv_obj_t *icon_tile = plain(cont);
  lv_obj_set_size(icon_tile, px(44), px(44));
  lv_obj_set_pos(icon_tile, px(16), px(top));
  lv_obj_set_style_radius(icon_tile, px(10), 0);
  lv_obj_set_style_bg_color(icon_tile, lv_color_hex(COLOR_SECONDARY), 0);
  lv_obj_set_style_bg_opa(icon_tile, LV_OPA_COVER, 0);
  icon_img = icon(icon_tile, &fan_on, 28, lv_color_hex(COLOR_MUTED));
  lv_obj_center(icon_img);

  lv_obj_t *name_label = label(cont, name, &lv_font_montserrat_18, lv_color_hex(COLOR_FG));
  lv_label_set_long_mode(name_label, LV_LABEL_LONG_DOT);
  lv_obj_set_size(name_label, px(150), px(22));
  lv_obj_set_pos(name_label, px(72), px(top - 2));
  value_label = label(cont, "0%", &lv_font_montserrat_16, lv_color_hex(COLOR_MUTED));
  lv_obj_set_pos(value_label, px(72), px(top + 24));

  selector = lv_btnmatrix_create(cont);
  lv_btnmatrix_set_map(selector, STEP_MAP);
  lv_btnmatrix_set_btn_ctrl_all(selector, LV_BTNMATRIX_CTRL_NO_REPEAT | LV_BTNMATRIX_CTRL_CLICK_TRIG);
  lv_obj_set_size(selector, px(474), px(52));
  lv_obj_align(selector, LV_ALIGN_RIGHT_MID, -px(14), 0);
  style_segmented(selector);
  lv_obj_add_event_cb(selector, cb, LV_EVENT_VALUE_CHANGED, user_data);
}

FanControl::~FanControl() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

int FanControl::get_selected() {
  const uint16_t index = lv_btnmatrix_get_selected_btn(selector);
  return index < 5 ? STEP_VALUES[index] : -1;
}

// Marks the button of the current value; none when the printer drives the fan to something in between.
void FanControl::update_value(int value) {
  lv_btnmatrix_clear_btn_ctrl_all(selector, LV_BTNMATRIX_CTRL_CHECKED);
  for (int i = 0; i < 5; ++i) {
    if (value >= STEP_VALUES[i] - 1 && value <= STEP_VALUES[i] + 1) {
      lv_btnmatrix_set_btn_ctrl(selector, i, LV_BTNMATRIX_CTRL_CHECKED);
    }
  }
  lv_label_set_text(value_label, (std::to_string(value) + "%").c_str());
  icon_set_color(icon_img, lv_color_hex(value > 0 ? COLOR_ACCENT : COLOR_MUTED));
}
