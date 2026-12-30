#include "numpad.h"
#include "powerui.h"
#include "spdlog/spdlog.h"

using namespace powerui;

LV_IMG_DECLARE(extruder);

namespace {
constexpr int KEY_SET = 11;
const char *KEY_MAP[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n", LV_SYMBOL_BACKSPACE, "0", "Set", ""};
}

Numpad::Numpad(lv_obj_t *parent)
  : cont(plain(parent))
  , off_btn(NULL)
  , close_btn(NULL)
  , keys(NULL)
{
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(cont, lv_color_hex(COLOR_BG), 0);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, 0);
  lv_obj_add_flag(cont, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_CLICKABLE);  // clickable: nothing behind it can be touched

  auto on_button = [](lv_event_t *e) { static_cast<Numpad *>(e->user_data)->handle_button(e); };

  lv_obj_t *left = card(cont, 12, 12, 300, 416);
  lv_obj_set_style_pad_all(left, 0, 0);
  icon_box = plain(left);
  lv_obj_set_size(icon_box, px(40), px(40));
  lv_obj_set_pos(icon_box, px(14), px(14));
  name_label = label(left, "", &lv_font_montserrat_20, lv_color_hex(COLOR_FG));
  lv_label_set_long_mode(name_label, LV_LABEL_LONG_DOT);
  lv_obj_set_size(name_label, px(180), px(24));
  lv_obj_set_pos(name_label, px(62), px(12));
  detail_label = label(left, "", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED));
  lv_obj_set_pos(detail_label, px(62), px(40));
  close_btn = action_button(left, NULL, LV_SYMBOL_CLOSE, ActionKind::Outline, 246, 12, 42, 42, on_button, this);

  lv_obj_t *box = plain(left);
  lv_obj_set_size(box, px(268), px(66));
  lv_obj_set_pos(box, px(15), px(74));
  lv_obj_set_style_radius(box, px(10), 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(COLOR_BG), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  value_label = label(box, "", &lv_font_montserrat_40, lv_color_hex(COLOR_FG));
  lv_obj_center(value_label);

  lv_obj_set_pos(label(left, "Quick values", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED)), px(15), px(152));
  for (int i = 0; i < 6; ++i) {
    preset_btns[i] = action_button(left, NULL, "", ActionKind::Outline, 15 + (i % 3) * 92, 178 + (i / 3) * 66, 84, 56, on_button, this);
  }

  off_btn = action_button(left, &extruder, "Turn off", ActionKind::Outline, 15, 326, 268, 72, on_button, this);
  lv_obj_set_style_text_color(lv_obj_get_child(off_btn, 1), lv_color_hex(COLOR_CHAMBER), 0);
  icon_set_color(lv_obj_get_child(off_btn, 0), lv_color_hex(COLOR_CHAMBER));

  lv_obj_t *right = card(cont, 324, 12, 400, 416);
  lv_obj_set_style_pad_all(right, 0, 0);
  keys = lv_btnmatrix_create(right);
  lv_obj_set_size(keys, px(372), px(388));
  lv_obj_center(keys);
  lv_btnmatrix_set_map(keys, KEY_MAP);
  lv_btnmatrix_set_btn_ctrl_all(keys, LV_BTNMATRIX_CTRL_NO_REPEAT | LV_BTNMATRIX_CTRL_CLICK_TRIG);
  lv_btnmatrix_set_btn_ctrl(keys, KEY_SET, LV_BTNMATRIX_CTRL_CHECKED);
  lv_obj_set_style_bg_opa(keys, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(keys, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(keys, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_gap(keys, px(8), LV_PART_MAIN);
  lv_obj_set_style_radius(keys, px(10), LV_PART_ITEMS);
  lv_obj_set_style_border_width(keys, 0, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(keys, 0, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keys, lv_color_hex(COLOR_SECONDARY), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(keys, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_text_color(keys, lv_color_hex(COLOR_FG), LV_PART_ITEMS);
  lv_obj_set_style_text_font(keys, &lv_font_montserrat_24, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(keys, lv_color_hex(COLOR_PRESSED), LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(keys, lv_color_hex(COLOR_PRIMARY), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_color(keys, lv_color_hex(COLOR_WHITE), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_add_event_cb(keys, [](lv_event_t *e) { static_cast<Numpad *>(e->user_data)->handle_key(); },
                      LV_EVENT_VALUE_CHANGED, this);
}

Numpad::~Numpad() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

std::vector<int> Numpad::heater_presets(const std::string &heater) {
  if (heater == "extruder") {
    return {200, 210, 220, 230, 240, 260};
  }
  return {50, 60, 70, 80, 90, 100};
}

std::string Numpad::heater_detail(int value, int target) {
  return fmt::format("Now {}\u00b0 \u2022 {}", value, target > 0 ? fmt::format("target {}\u00b0", target) : "target off");
}

void Numpad::open(const Request &new_request) {
  request = new_request;
  typed.clear();
  lv_obj_clean(icon_box);
  if (request.icon != NULL) {
    lv_obj_center(icon(icon_box, request.icon, 34, request.color));
  }
  lv_label_set_text(name_label, request.name.c_str());
  lv_label_set_text(detail_label, request.detail.c_str());
  for (size_t i = 0; i < 6; ++i) {
    if (i < request.presets.size()) {
      lv_label_set_text(lv_obj_get_child(preset_btns[i], 0), fmt::format("{}\u00b0", request.presets[i]).c_str());
      lv_obj_clear_flag(preset_btns[i], LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(preset_btns[i], LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (request.can_turn_off) {
    lv_obj_clear_flag(off_btn, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(off_btn, LV_OBJ_FLAG_HIDDEN);
  }
  refresh_value();
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(cont);
}

void Numpad::close() {
  request.owner = NULL;
  lv_obj_add_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_background(cont);
}

void Numpad::set_detail(const void *owner, const std::string &detail) {
  if (request.owner == owner && owner != NULL) {
    lv_label_set_text(detail_label, detail.c_str());
  }
}

void Numpad::refresh_value() {
  lv_label_set_text(value_label, typed.empty() ? "--" : (typed + "\u00b0").c_str());
  lv_obj_set_style_text_color(value_label, lv_color_hex(typed.empty() ? COLOR_MUTED : COLOR_FG), 0);
  for (size_t i = 0; i < request.presets.size() && i < 6; ++i) {
    const bool selected = typed == std::to_string(request.presets[i]);
    const lv_color_t accent = lv_color_hex(COLOR_ACCENT);
    lv_obj_set_style_border_color(preset_btns[i], selected ? accent : lv_color_hex(COLOR_WHITE), 0);
    lv_obj_set_style_border_opa(preset_btns[i], selected ? LV_OPA_50 : LV_OPA_10, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(preset_btns[i], 0), selected ? accent : lv_color_hex(COLOR_FG), 0);
  }
}

void Numpad::accept(double v) {
  const std::function<void(double)> on_value = request.on_value;
  close();
  if (on_value) {
    on_value(v);
  }
}

void Numpad::handle_key() {
  const uint16_t key = lv_btnmatrix_get_selected_btn(keys);
  if (key == LV_BTNMATRIX_BTN_NONE) {
    return;
  }
  if (key == KEY_SET) {
    if (!typed.empty()) {
      accept(std::stod(typed));
    }
    return;
  }
  const std::string text = lv_btnmatrix_get_btn_text(keys, key);
  if (text == LV_SYMBOL_BACKSPACE) {
    if (!typed.empty()) {
      typed.pop_back();
    }
  } else if (typed == "0") {
    typed = text;
  } else if (typed.size() < 3) {
    typed += text;
  }
  refresh_value();
}

void Numpad::handle_button(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == close_btn) {
    close();
    return;
  }
  if (btn == off_btn) {
    accept(0);
    return;
  }
  for (size_t i = 0; i < request.presets.size() && i < 6; ++i) {
    if (btn == preset_btns[i]) {
      typed = std::to_string(request.presets[i]);
      refresh_value();
      return;
    }
  }
}
