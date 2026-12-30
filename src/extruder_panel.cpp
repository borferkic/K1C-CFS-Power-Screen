#include "extruder_panel.h"
#include "powerui.h"
#include "state.h"
#include "config.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <limits>

LV_IMG_DECLARE(ui_filament_extrude_img);
LV_IMG_DECLARE(ui_filament_retract_img);
LV_IMG_DECLARE(ui_filament_unload_img);
LV_IMG_DECLARE(ui_filament_load_img);
LV_IMG_DECLARE(filament_img);
LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(ui_hand_img);

namespace {
struct Material {
  const char *name;
  int temp;
};
const Material MATERIALS[] = {{"PLA", 210}, {"PETG", 240}, {"ABS", 250}};
constexpr int OTHER_IDX = 3;
constexpr int MIN_TEMP = 170;     // min_extrude_temp of the K1C
constexpr int MAX_TEMP = 300;
constexpr int READY_MARGIN = 5;   // degrees around the target that count as ready
}  // namespace

ExtruderPanel::ExtruderPanel(KWebSocketClient &websocket_client,
			     std::mutex &lock,
			     Numpad &numpad)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , panel_cont(lv_obj_create(lv_scr_act()))
  , title_bar(lv_obj_create(panel_cont))
  , title_label(lv_label_create(title_bar))
  , time_label(lv_label_create(title_bar))
  , clock_timer(NULL)
  , extruder_temp(ws, panel_cont, &extruder, 150,
	  "EXTRUDER", lv_color_hex(powerui::COLOR_MAT_RED), false, true, numpad, "extruder", NULL, NULL)
  , length_selector(panel_cont, "EXTRUDE LENGTH (MM)",
		    {"5", "10", "15", "20", "25", "30", "35", ""}, 1, &ExtruderPanel::_handle_callback, this)
  , speed_selector(panel_cont, "EXTRUDE SPEED (MM/S)",
		   {"1", "2", "5", "10", "25", "35", "50", ""}, 2, &ExtruderPanel::_handle_callback, this)
  , rightside_btns_cont(lv_obj_create(panel_cont))
  , leftside_btns_cont(lv_obj_create(panel_cont))
  , load_btn(leftside_btns_cont, &ui_filament_load_img, "Load", &ExtruderPanel::_handle_callback, this)
  , unload_btn(leftside_btns_cont, &ui_filament_unload_img, "Unload", &ExtruderPanel::_handle_callback, this)
  , cooldown_btn(leftside_btns_cont, &extruder, "Cooldown", &ExtruderPanel::_handle_callback, this)
  , manual_change_btn(leftside_btns_cont, NULL, "Manual color", &ExtruderPanel::_handle_callback, this)
  , extrude_btn(rightside_btns_cont, &ui_filament_extrude_img, "Extrude", &ExtruderPanel::_handle_callback, this)
  , retract_btn(rightside_btns_cont, &ui_filament_retract_img, "Retract", &ExtruderPanel::_handle_callback, this)
  , keypad(panel_cont)
  , selected_temp(MATERIALS[0].temp)
  , nozzle_temp(0)
  , nozzle_target(0)
  , load_filament_macro("LOAD_FILAMENT")
  , unload_filament_macro("UNLOAD_FILAMENT")
  , cooldown_macro("SET_HEATER_TEMPERATURE HEATER=extruder TARGET=0")
{
  Config *conf = Config::get_instance();
  auto df = conf->get_json("/default_printer");
  if (!df.empty()) {
    auto v = conf->get_json(conf->df() + "default_macros/load_filament");
    if (!v.is_null()) {
      load_filament_macro = v.template get<std::string>();
    }

    v = conf->get_json(conf->df() + "default_macros/unload_filament");
    if (!v.is_null()) {
      unload_filament_macro = v.template get<std::string>();
    }

    v = conf->get_json(conf->df() + "default_macros/cooldown");
    if (!v.is_null()) {
      cooldown_macro = v.template get<std::string>();
    }

    v = conf->get_json(conf->df() + "filament_temp");
    if (!v.is_null()) {
      selected_temp = v.template get<int>();
    }
  }

  lv_obj_move_background(panel_cont);
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);  
  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(panel_cont, 0, 0);
  lv_obj_set_style_pad_row(panel_cont, 1, 0);

  lv_obj_add_flag(title_bar, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_clear_flag(title_bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(title_bar, LV_PCT(100), 32);
  lv_obj_set_pos(title_bar, 0, 0);
  lv_obj_set_style_pad_all(title_bar, 0, 0);
  lv_obj_set_style_bg_color(title_bar, lv_color_hex(powerui::COLOR_CARD), 0);
  lv_obj_set_style_bg_opa(title_bar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(title_bar, 0, 0);

  lv_label_set_text(title_label, "FILAMENT CONTROL");
  lv_obj_set_width(title_label, LV_PCT(100));
  lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(title_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(title_label, lv_color_hex(powerui::COLOR_WHITE), 0);
  lv_obj_set_style_text_font(title_label, &lv_font_montserrat_20, 0);
  lv_obj_align(title_label, LV_ALIGN_CENTER, 0, 0);

  lv_obj_set_width(time_label, LV_SIZE_CONTENT);
  lv_obj_set_style_text_color(time_label, lv_color_hex(powerui::COLOR_WHITE), 0);
  lv_obj_set_style_text_font(time_label, &lv_font_montserrat_20, 0);
  lv_obj_align(time_label, LV_ALIGN_RIGHT_MID, -10, 0);
  update_clock();
  clock_timer = lv_timer_create(&ExtruderPanel::_update_clock_cb, 1000, this);

  // PowerUI layout for the overlay area (736 x 440): left rail, three option cards, right rail.
  using namespace powerui;
  lv_obj_set_style_radius(panel_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_color(panel_cont, lv_color_hex(powerui::COLOR_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(panel_cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(panel_cont, 0, LV_PART_MAIN);

  // The main title bar replaces the panel's own one; the clock timer keeps running on the hidden label.
  lv_obj_add_flag(title_bar, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(leftside_btns_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(rightside_btns_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(panel_cont, LV_OBJ_FLAG_SCROLLABLE);

  // Rail buttons: a small tinted icon above the label (the large image button is hidden; touches reach the container).
  auto stack_icon = [](ButtonContainer &button, const lv_img_dsc_t *src, int icon_px, lv_color_t color,
                       int icon_dy = 12, int label_dy = 12) {
    lv_obj_add_flag(button.get_button(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *glyph = powerui::icon(button.get_container(), src, icon_px, color);
    lv_obj_align(glyph, LV_ALIGN_CENTER, 0, -px(icon_dy));
    lv_obj_align(button.get_label(), LV_ALIGN_BOTTOM_MID, 0, -px(label_dy));
    return glyph;
  };

  auto put = [this](ButtonContainer &button, int x, int y, int w, int h) {
    lv_obj_set_parent(button.get_container(), panel_cont);
    button.set_fixed_size(px(w), px(h));
    lv_obj_set_pos(button.get_container(), px(x), px(y));
  };

  // Left rail (x 12, 140 wide, 12 px gaps): a short text-only Change filament, large Load and Unload, a short Cooldown.
  put(manual_change_btn, 12, 12, 140, 56);
  put(load_btn, 12, 76, 140, 128);
  put(unload_btn, 12, 212, 140, 128);
  put(cooldown_btn, 12, 348, 140, 80);
  // Right rail: two large buttons.
  put(extrude_btn, 584, 12, 140, 202);
  put(retract_btn, 584, 226, 140, 202);

  for (ButtonContainer *button : {&manual_change_btn, &load_btn, &unload_btn, &retract_btn}) {
    style_button(button->get_container(), button->get_button(), ButtonKind::Outline);
  }
  style_button(cooldown_btn.get_container(), cooldown_btn.get_button(), ButtonKind::Outline);
  lv_obj_set_style_text_color(cooldown_btn.get_container(), lv_color_hex(powerui::COLOR_CHAMBER), LV_PART_MAIN);

  // Change filament has no icon: only its label, centered.
  lv_obj_add_flag(manual_change_btn.get_button(), LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(manual_change_btn.get_label(), "Change filament");
  lv_obj_set_style_text_font(manual_change_btn.get_label(), &lv_font_montserrat_14, 0);
  lv_obj_align(manual_change_btn.get_label(), LV_ALIGN_CENTER, 0, 0);
  stack_icon(load_btn, &ui_filament_load_img, 56, lv_color_hex(powerui::COLOR_FG), 13, 23);
  stack_icon(unload_btn, &ui_filament_unload_img, 56, lv_color_hex(powerui::COLOR_FG), 23, 35);
  stack_icon(cooldown_btn, &extruder, 28, lv_color_hex(powerui::COLOR_CHAMBER), 12, 8);
  extrude_icon = stack_icon(extrude_btn, &ui_filament_extrude_img, 64, lv_color_hex(powerui::COLOR_FG), 23, 66);
  stack_icon(retract_btn, &ui_filament_retract_img, 64, lv_color_hex(powerui::COLOR_FG), 23, 66);
  for (ButtonContainer *button : {&extrude_btn, &retract_btn}) {
    button->set_disabled_text_color(lv_color_hex(powerui::COLOR_FG));  // the button is already dimmed
  }
  for (ButtonContainer *button : {&load_btn, &unload_btn, &extrude_btn, &retract_btn}) {
    lv_obj_set_style_text_font(button->get_label(), &lv_font_montserrat_20, 0);
  }

  // Second line of the buttons: the temperature that Unload uses (the Load macro sets its own), the length that Extrude / Retract move.
  auto caption = [](ButtonContainer &button, int label_dy) {
    lv_obj_t *l = label(button.get_container(), "", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
    lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -px(label_dy));
    return l;
  };
  unload_caption = caption(unload_btn, 14);
  extrude_caption = caption(extrude_btn, 46);
  retract_caption = caption(retract_btn, 46);

  // Material card: the material only picks the temperature; the heat button is what turns the heater on.
  lv_obj_t *material_card = card(panel_cont, 164, 12, 408, 176);
  lv_obj_t *material_title = label(material_card, "Material", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
  lv_obj_align(material_title, LV_ALIGN_TOP_LEFT, px(15), px(12));
  for (int i = 0; i <= OTHER_IDX; i++) {
    lv_obj_t *btn = plain(material_card);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(btn, px(15 + i * 96), px(36));
    lv_obj_set_size(btn, px(91), px(66));
    lv_obj_set_style_radius(btn, px(8), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(powerui::COLOR_SECONDARY), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(powerui::COLOR_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(btn, lv_color_hex(powerui::COLOR_ACCENT), LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_20, LV_STATE_CHECKED);
    lv_obj_set_style_border_color(btn, lv_color_hex(powerui::COLOR_ACCENT), 0);
    lv_obj_set_style_border_opa(btn, LV_OPA_50, 0);
    lv_obj_set_style_border_width(btn, 1, LV_STATE_CHECKED);
    lv_obj_t *name = label(btn, i < OTHER_IDX ? MATERIALS[i].name : "Other", &lv_font_montserrat_18,
                           lv_color_hex(powerui::COLOR_FG));
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, px(11));
    lv_obj_t *temp = label(btn, i < OTHER_IDX ? fmt::format("{}°C", MATERIALS[i].temp).c_str() : "keypad",
                           &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
    lv_obj_align(temp, LV_ALIGN_BOTTOM_MID, 0, -px(10));
    lv_obj_add_event_cb(btn, &ExtruderPanel::_handle_callback, LV_EVENT_CLICKED, this);
    material_btns[i] = btn;
  }

  // Nozzle row: current temperature, target and either the heat button or the state.
  lv_obj_set_parent(extruder_temp.get_sensor(), material_card);
  lv_obj_clear_flag(extruder_temp.get_sensor(), LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(extruder_temp.get_sensor(), px(135), px(40));
  lv_obj_set_style_border_width(extruder_temp.get_sensor(), 0, 0);
  lv_obj_set_style_text_font(extruder_temp.get_sensor(), &lv_font_montserrat_24, 0);
  extruder_temp.set_current_only(px(80), -px(12));
  extruder_temp.set_image_zoom(100);
  lv_obj_set_pos(extruder_temp.get_sensor(), -px(5), px(118));   // the zoomed icon has 20 px of empty margin

  target_label = label(material_card, "", &lv_font_montserrat_16, lv_color_hex(powerui::COLOR_MUTED));
  lv_obj_align(target_label, LV_ALIGN_TOP_LEFT, px(130), px(130));
  heat_btn = action_button(material_card, NULL, "", ActionKind::Outline, 230, 114, 163, 48,
                           &ExtruderPanel::_handle_callback, this);
  lv_obj_set_style_text_color(lv_obj_get_child(heat_btn, 0), lv_color_hex(powerui::COLOR_WARNING), 0);
  lv_obj_set_style_border_color(heat_btn, lv_color_hex(powerui::COLOR_WARNING), 0);
  lv_obj_set_style_border_opa(heat_btn, LV_OPA_50, 0);
  status_label = label(material_card, "", &lv_font_montserrat_16, lv_color_hex(powerui::COLOR_ACCENT));
  lv_obj_align(status_label, LV_ALIGN_TOP_RIGHT, -px(15), px(130));

  // Option cards: title on top and a segmented selector below.
  struct CardSpec { Selector *selector; const char *title; int y; };
  const CardSpec specs[2] = {{&length_selector, "Length (mm)", 200},
                             {&speed_selector, "Speed (mm/s)", 320}};
  for (const CardSpec &spec : specs) {
    lv_obj_t *option_card = card(panel_cont, 164, spec.y, 408, 108);
    lv_obj_t *title = label(option_card, spec.title, &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, px(15), px(10));

    lv_obj_t *selector_cont = spec.selector->get_container();
    lv_obj_set_parent(selector_cont, option_card);
    lv_obj_add_flag(spec.selector->get_label(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(selector_cont, px(379), px(56));
    lv_obj_align(selector_cont, LV_ALIGN_BOTTOM_MID, 0, -px(15));
    lv_obj_set_size(spec.selector->get_selector(), px(379), px(56));
    style_segmented(spec.selector->get_selector());
  }

  select_temperature(selected_temp);
  update_length_captions();

  ws.register_notify_update(this);    
}

ExtruderPanel::~ExtruderPanel() {
  if (clock_timer != NULL) {
    lv_timer_del(clock_timer);
    clock_timer = NULL;
  }

  if (panel_cont != NULL) {
    lv_obj_del(panel_cont);
    panel_cont = NULL;
  }
}

void ExtruderPanel::foreground() {
  keypad.close();
  // The state received at startup does not go through consume(): read it here.
  json status = State::get_instance()->get_data("/printer_state/extruder"_json_pointer);
  if (status.contains("target") && status.contains("temperature")) {
    nozzle_target = status["target"].template get<int>();
    nozzle_temp = status["temperature"].template get<int>();
    extruder_temp.update_value(nozzle_temp);
    update_heat_state();
  }
  // A nozzle that is already heating keeps its temperature instead of the last material.
  if (nozzle_target >= MIN_TEMP) {
    select_temperature(nozzle_target);
  }
  lv_obj_move_foreground(panel_cont);
  powerui::overlay_open("Filament", [this]() { lv_obj_move_background(panel_cont); });
}

void ExtruderPanel::update_clock() {
  const std::time_t now = std::time(nullptr);
  const std::tm local_time = *std::localtime(&now);
  char time_text[6] = {};
  std::strftime(time_text, sizeof(time_text), "%H:%M", &local_time);
  lv_label_set_text(time_label, time_text);
}

void ExtruderPanel::show_manual_filament_change() {
  // The window opens locally so it does not wait for Klipper, which may be busy with another macro.
  // Without an opener, the menu defined in powerscreen_cmd.cfg is requested instead.
  if (manual_change_opener) {
    manual_change_opener();
    return;
  }
  ws.gcode_script("_PS_MANUAL_CHANGE_PROMPT");
}

void ExtruderPanel::consume(json& j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  auto target_value = j["/params/0/extruder/target"_json_pointer];
  if (!target_value.is_null()) {
    int target = target_value.template get<int>();
    extruder_temp.update_target(target);
    if (target != nozzle_target) {
      nozzle_target = target;
      update_heat_state();
    }
  }
  
  auto temp_value = j["/params/0/extruder/temperature"_json_pointer];
  if (!temp_value.is_null()) {   
    int value = temp_value.template get<int>();
    extruder_temp.update_value(value);
    if (value != nozzle_temp) {
      nozzle_temp = value;
      update_heat_state();
    }
  }
}

// Marks the material of this temperature ("Other" when none matches). It does not heat.
void ExtruderPanel::select_temperature(int temp) {
  selected_temp = temp;
  int selected = OTHER_IDX;
  for (int i = 0; i < OTHER_IDX; i++) {
    if (MATERIALS[i].temp == temp) {
      selected = i;
    }
  }
  for (int i = 0; i <= OTHER_IDX; i++) {
    const bool checked = i == selected;
    const lv_color_t accent = lv_color_hex(powerui::COLOR_ACCENT);
    if (checked) {
      lv_obj_add_state(material_btns[i], LV_STATE_CHECKED);
    } else {
      lv_obj_clear_state(material_btns[i], LV_STATE_CHECKED);
    }
    lv_obj_set_style_text_color(lv_obj_get_child(material_btns[i], 0),
                                checked ? accent : lv_color_hex(powerui::COLOR_FG), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(material_btns[i], 1),
                                checked ? accent : lv_color_hex(powerui::COLOR_MUTED), 0);
  }
  const std::string temp_text = fmt::format("{}°C", temp);
  lv_label_set_text(lv_obj_get_child(material_btns[OTHER_IDX], 1),
                    selected == OTHER_IDX ? temp_text.c_str() : "keypad");
  lv_label_set_text(unload_caption, ("at " + temp_text).c_str());
  lv_label_set_text(lv_obj_get_child(heat_btn, 0), ("Heat to " + temp_text).c_str());
  update_heat_state();
}

// Temperature chosen by the user: it is remembered for the next start.
void ExtruderPanel::pick_temperature(int temp) {
  select_temperature(temp);
  Config *conf = Config::get_instance();
  if (!conf->get_json("/default_printer").empty()) {
    conf->set<int>(conf->df() + "filament_temp", temp);
    conf->save();
  }
}

void ExtruderPanel::open_keypad() {
  Numpad::Request request;
  request.icon = &extruder;
  request.color = lv_color_hex(powerui::COLOR_EXTRUDER);
  request.name = "Other material";
  request.detail = fmt::format("{} to {}\u00b0", MIN_TEMP, MAX_TEMP);
  request.presets = {200, 220, 230, 260, 270, 280};
  request.on_value = [this](double v) {
    if (v >= MIN_TEMP && v <= MAX_TEMP) {
      pick_temperature(static_cast<int>(v));
      return;
    }
    powerui::confirm_dialog("Temperature out of range",
                            fmt::format("Enter a value between {} and {} °C.", MIN_TEMP, MAX_TEMP).c_str(),
                            "Try again", powerui::ActionKind::Primary, [this]() { open_keypad(); });
  };
  keypad.open(request);
}

void ExtruderPanel::update_length_captions() {
  const char *len = lv_btnmatrix_get_btn_text(length_selector.get_selector(), length_selector.get_selected_idx());
  lv_label_set_text(extrude_caption, fmt::format("{} mm", len).c_str());
  lv_label_set_text(retract_caption, fmt::format("{} mm", len).c_str());
}

// Extrude and Retract only work with the nozzle at the chosen temperature, neither colder nor hotter.
void ExtruderPanel::update_heat_state() {
  using namespace powerui;
  const bool heating_to_selected = nozzle_target == selected_temp;
  const int missing = selected_temp - nozzle_temp;
  const bool ready = heating_to_selected && missing <= READY_MARGIN && missing >= -READY_MARGIN;

  lv_label_set_text(target_label, nozzle_target > 0 ? fmt::format("/ {}°C", nozzle_target).c_str() : "/ off");
  if (heating_to_selected) {
    lv_obj_add_flag(heat_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(status_label, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(status_label, ready ? "Ready" : missing > 0 ? "Heating..." : "Cooling...");
    lv_obj_set_style_text_color(status_label, lv_color_hex(ready ? COLOR_ACCENT
                                                           : missing > 0 ? COLOR_WARNING : COLOR_CHAMBER), 0);
  } else {
    lv_obj_clear_flag(heat_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(status_label, LV_OBJ_FLAG_HIDDEN);
  }

  style_button(extrude_btn.get_container(), extrude_btn.get_button(), ready ? ButtonKind::Soft : ButtonKind::Outline);
  icon_set_color(extrude_icon, lv_color_hex(ready ? COLOR_ACCENT : COLOR_FG));
  if (ready) {
    extrude_btn.enable();
    retract_btn.enable();
  } else {
    extrude_btn.disable();
    retract_btn.disable();
  }
}

void ExtruderPanel::handle_callback(lv_event_t *e) {
  spdlog::trace("handling extruder panel callback");
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    lv_obj_t *selector = lv_event_get_target(e);
    uint32_t idx = lv_btnmatrix_get_selected_btn(selector);
    const char * v = lv_btnmatrix_get_btn_text(selector, idx);

    if (selector == length_selector.get_selector()) {
      length_selector.set_selected_idx(idx);
      update_length_captions();
    }

    if (selector == speed_selector.get_selector()) {
      speed_selector.set_selected_idx(idx);
    }

    spdlog::trace("selector {} {} {}, {} {}", fmt::ptr(selector), idx, v,
		  fmt::ptr(length_selector.get_selector()),
		  fmt::ptr(speed_selector.get_selector()));
    
  } else if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(e);

    for (int i = 0; i < OTHER_IDX; i++) {
      if (btn == material_btns[i]) {
        pick_temperature(MATERIALS[i].temp);
      }
    }

    if (btn == material_btns[OTHER_IDX]) {
      open_keypad();
    }

    // Heating or moving the filament would ruin a print in progress. Paused, everything works (filament change).
    const bool is_action = btn == heat_btn || btn == extrude_btn.get_container() || btn == retract_btn.get_container() ||
                           btn == unload_btn.get_container() || btn == load_btn.get_container() ||
                           btn == manual_change_btn.get_container() || btn == cooldown_btn.get_container();
    if (is_action && KUtils::is_printing()) {
      powerui::confirm_dialog("Printing in progress", "Pause the print first to heat, cool or move the filament.", "OK",
                              powerui::ActionKind::Outline, []() {});
      return;
    }

    if (btn == heat_btn) {
      ws.gcode_script(fmt::format("SET_HEATER_TEMPERATURE HEATER=extruder TARGET={}", selected_temp));
    }

    if (btn == extrude_btn.get_container()) {
      const char * len = lv_btnmatrix_get_btn_text(length_selector.get_selector(),
						   length_selector.get_selected_idx());
      const char *speed = lv_btnmatrix_get_btn_text(speed_selector.get_selector(),
						    speed_selector.get_selected_idx());
      ws.gcode_script(fmt::format("M83\nG1 E{} F{}", len, std::stoi(speed) * 60));
    }

    if (btn == retract_btn.get_container()) {
      const char * len = lv_btnmatrix_get_btn_text(length_selector.get_selector(),
						   length_selector.get_selected_idx());
      const char *speed = lv_btnmatrix_get_btn_text(speed_selector.get_selector(),
						    speed_selector.get_selected_idx());
      ws.gcode_script(fmt::format("M83\nG1 E-{} F{}", len, std::stoi(speed) * 60));
    }

    if (btn == unload_btn.get_container()) {
      if (unload_filament_macro == "_PS_QUIT_MATERIAL") {
        // The macro does not heat, and a cold nozzle cannot unload.
        ws.gcode_script(fmt::format("M109 S{}\n{}", selected_temp, unload_filament_macro));
      } else {
        ws.gcode_script(unload_filament_macro);
      }
    }

    if (btn == manual_change_btn.get_container()) {
      show_manual_filament_change();
    }

    if (btn == load_btn.get_container()) {
      std::string load_script = load_filament_macro;
      if (load_filament_macro == "_PS_LOAD_MATERIAL") {
        const char *len = lv_btnmatrix_get_btn_text(length_selector.get_selector(),
                                                    length_selector.get_selected_idx());
        load_script = fmt::format("{} EXTRUDER_TEMP={} EXTRUDE_LEN={}", load_filament_macro, selected_temp, len);
      }

      if (KUtils::is_homed()) {
        ws.gcode_script(load_script);
      } else {
        // The load macro aborts when the printer is not homed; offer to home first.
        powerui::confirm_dialog("Homing required",
                                "The printer is not homed. Home all axes now and then load the filament?",
                                "Home & Load", powerui::ActionKind::Primary, [this, load_script]() {
          ws.gcode_script("G28\n" + load_script);
        });
      }
    }

    if (btn == cooldown_btn.get_container()) {
      ws.gcode_script(cooldown_macro);
    }
  }
}
