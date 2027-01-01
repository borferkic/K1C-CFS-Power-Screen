#include "homing_panel.h"
#include "powerui.h"
#include "state.h"
#include "spdlog/spdlog.h"
#include "config.h"
#include "utils.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace {
constexpr double BED_SIZE = 220;    // K1C bed, mm
constexpr double MAP_MARGIN = 5;    // the map never sends the nozzle closer than this to the edge
constexpr double MAP_SAFE_Z = 10;   // the map raises the nozzle to this height before moving
constexpr int MAP_PX = 192;
}  // namespace

LV_IMG_DECLARE(arrow_left);
LV_IMG_DECLARE(arrow_up);
LV_IMG_DECLARE(arrow_right);
LV_IMG_DECLARE(arrow_down);
LV_IMG_DECLARE(ui_crosshair_img);
LV_IMG_DECLARE(home_z);
LV_IMG_DECLARE(z_closer);
LV_IMG_DECLARE(z_farther);
LV_IMG_DECLARE(ui_estop_img);
LV_IMG_DECLARE(ui_motor_off_slash_img);

HomingPanel::HomingPanel(KWebSocketClient &websocket_client, std::mutex &lock)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , homing_cont(lv_obj_create(lv_scr_act()))
  , title_bar(lv_obj_create(homing_cont))
  , title_label(lv_label_create(title_bar))
  , time_label(lv_label_create(title_bar))
  , clock_timer(NULL)
  , motion_cont(lv_obj_create(homing_cont))
  , motion_top_cont(lv_obj_create(motion_cont))
  , motion_bottom_cont(lv_obj_create(motion_cont))
  , safety_cont(lv_obj_create(homing_cont))
  , home_all_btn(motion_top_cont, &ui_crosshair_img, "Home All", &HomingPanel::_handle_callback, this)
  , y_up_btn(motion_top_cont, &arrow_up, "Y+", &HomingPanel::_handle_callback, this)
  , z_down_btn(motion_top_cont, &z_farther, "Z-", &HomingPanel::_handle_callback, this)
  , home_z_btn(motion_top_cont, &home_z, "Home Z", &HomingPanel::_handle_callback, this)
  , x_down_btn(motion_bottom_cont, &arrow_left, "X-", &HomingPanel::_handle_callback, this)
  , y_down_btn(motion_bottom_cont, &arrow_down, "Y-", &HomingPanel::_handle_callback, this)
  , x_up_btn(motion_bottom_cont, &arrow_right, "X+", &HomingPanel::_handle_callback, this)
  , z_up_btn(motion_bottom_cont, &z_closer, "Z+", &HomingPanel::_handle_callback, this)
  , emergency_btn(safety_cont, &ui_estop_img, "E-Stop", &HomingPanel::_handle_callback, this,
		  "Do you want to emergency stop?",
		  [&websocket_client]() {
		    spdlog::debug("emergency stop pressed");
		    websocket_client.send_jsonrpc("printer.emergency_stop");
		  })
  , motoroff_btn(safety_cont, &ui_motor_off_slash_img, "Motor Off", &HomingPanel::_handle_callback, this)
  , distance_selector(motion_cont, "Move Distance (mm)",
		     {".1", "1", "5", "10", "50", ""}, 1, 70, 15, &HomingPanel::_handle_selector_cb, this)
  , position{0, 0, 0}
{
  // PowerUI layout for the overlay area (736 x 440): bed map with the X/Y arrows around it, Z column, actions column
  // and a distance bar.
  using namespace powerui;
  lv_obj_clear_flag(homing_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(homing_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(homing_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(homing_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_color(homing_cont, lv_color_hex(COLOR_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(homing_cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(homing_cont, 0, LV_PART_MAIN);

  // The main title bar replaces the panel's own one; the clock timer keeps running on the hidden label.
  lv_obj_add_flag(title_bar, LV_OBJ_FLAG_HIDDEN);
  update_clock();
  clock_timer = lv_timer_create(&HomingPanel::_update_clock_cb, 1000, this);

  lv_obj_add_flag(motion_cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(safety_cont, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t *xy_card = card(homing_cont, 12, 12, 332, 416);
  lv_obj_t *z_card = card(homing_cont, 356, 12, 128, 344);
  lv_obj_t *actions_card = card(homing_cont, 496, 12, 228, 344);
  lv_obj_t *distance_card = card(homing_cont, 356, 368, 368, 60);

  auto place = [](ButtonContainer &button, lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_set_parent(button.get_container(), parent);
    button.set_fixed_size(px(w), px(h));
    lv_obj_set_pos(button.get_container(), px(x), px(y));
  };

  // X/Y arrows on the four sides of the map.
  place(y_up_btn, xy_card, 94, 8, 144, 48);
  place(x_down_btn, xy_card, 8, 136, 48, 144);
  place(x_up_btn, xy_card, 276, 136, 48, 144);
  place(y_down_btn, xy_card, 94, 360, 144, 48);

  // Bed map, seen from above with the front of the printer at the bottom.
  map_hint = label(xy_card, "", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED));
  lv_obj_align(map_hint, LV_ALIGN_TOP_MID, 0, px(68));
  map = plain(xy_card);
  lv_obj_add_flag(map, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(map, px(70), px(92));
  lv_obj_set_size(map, px(MAP_PX), px(MAP_PX));
  lv_obj_set_style_bg_color(map, lv_color_hex(COLOR_BG), 0);
  lv_obj_set_style_bg_opa(map, LV_OPA_COVER, 0);
  lv_obj_set_style_outline_width(map, 1, 0);
  lv_obj_set_style_outline_color(map, lv_color_hex(COLOR_ACCENT), 0);
  lv_obj_set_style_outline_opa(map, LV_OPA_50, 0);
  lv_obj_set_style_opa(map, LV_OPA_50, LV_STATE_DISABLED);
  for (int i = 1; i < 6; i++) {
    for (bool vertical : {true, false}) {
      lv_obj_t *line = plain(map);
      lv_obj_set_pos(line, vertical ? px(i * MAP_PX / 6) : 0, vertical ? 0 : px(i * MAP_PX / 6));
      lv_obj_set_size(line, vertical ? 1 : px(MAP_PX), vertical ? px(MAP_PX) : 1);
      lv_obj_set_style_bg_color(line, lv_color_hex(COLOR_SECONDARY), 0);
      lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    }
  }
  nozzle_dot = plain(map);
  lv_obj_set_size(nozzle_dot, px(18), px(18));
  lv_obj_set_style_radius(nozzle_dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(nozzle_dot, lv_color_hex(COLOR_ACCENT), 0);
  lv_obj_set_style_bg_opa(nozzle_dot, LV_OPA_COVER, 0);
  lv_obj_add_event_cb(map, &HomingPanel::_handle_callback, LV_EVENT_CLICKED, this);
  lv_obj_t *front_label = label(xy_card, "FRONT", &lv_font_montserrat_12, lv_color_hex(COLOR_MUTED));
  lv_obj_align(front_label, LV_ALIGN_TOP_MID, 0, px(289));
  center_btn = action_button(xy_card, NULL, "Center", ActionKind::Outline, 70, 309, 92, 40,
                             &HomingPanel::_handle_callback, this);
  front_btn = action_button(xy_card, NULL, "Front", ActionKind::Outline, 170, 309, 92, 40,
                            &HomingPanel::_handle_callback, this);

  // Z column.
  place(z_up_btn, z_card, 12, 12, 102, 100);
  place(home_z_btn, z_card, 12, 120, 102, 100);
  place(z_down_btn, z_card, 12, 228, 102, 100);

  // Actions: position, Home All, Motor Off and a short E-Stop.
  position_title = label(actions_card, "", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED));
  lv_obj_set_pos(position_title, px(13), px(8));
  const char *axes[3] = {"X", "Y", "Z"};
  for (int i = 0; i < 3; i++) {
    lv_obj_t *axis = label(actions_card, axes[i], &lv_font_montserrat_12, lv_color_hex(COLOR_MUTED));
    position_labels[i] = label(actions_card, "-", &lv_font_montserrat_18, lv_color_hex(COLOR_FG));
    for (lv_obj_t *l : {axis, position_labels[i]}) {
      lv_obj_set_width(l, px(68));
      lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_set_pos(axis, px(12 + i * 68), px(30));
    lv_obj_set_pos(position_labels[i], px(12 + i * 68), px(48));
  }
  place(home_all_btn, actions_card, 12, 84, 202, 100);
  place(motoroff_btn, actions_card, 12, 190, 202, 100);
  place(emergency_btn, actions_card, 12, 296, 202, 40);

  for (ButtonContainer *button : {&y_up_btn, &x_down_btn, &x_up_btn, &y_down_btn, &z_up_btn, &z_down_btn, &motoroff_btn}) {
    style_button(button->get_container(), button->get_button(), ButtonKind::Outline);
  }
  style_button(home_all_btn.get_container(), home_all_btn.get_button(), ButtonKind::Soft);
  style_button(home_z_btn.get_container(), home_z_btn.get_button(), ButtonKind::Soft);
  style_button(emergency_btn.get_container(), emergency_btn.get_button(), ButtonKind::Destructive);

  // The map arrows are only an icon; E-Stop is only its text.
  auto icon_only = [](ButtonContainer &button, const lv_img_dsc_t *src) {
    lv_obj_add_flag(button.get_button(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(button.get_label(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_center(icon(button.get_container(), src, 40, lv_color_hex(COLOR_FG)));
  };
  icon_only(y_up_btn, &arrow_up);
  icon_only(y_down_btn, &arrow_down);
  icon_only(x_down_btn, &arrow_left);
  icon_only(x_up_btn, &arrow_right);
  lv_obj_add_flag(emergency_btn.get_button(), LV_OBJ_FLAG_HIDDEN);
  lv_obj_align(emergency_btn.get_label(), LV_ALIGN_CENTER, 0, 0);

  // Move distance bar: unit on the left, segmented selector on the right.
  lv_obj_t *distance_label = label(distance_card, "mm", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED));
  lv_obj_align(distance_label, LV_ALIGN_LEFT_MID, px(14), 0);

  lv_obj_t *selector_cont = distance_selector.get_container();
  lv_obj_set_parent(selector_cont, distance_card);
  lv_obj_add_flag(distance_selector.get_label(), LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_size(selector_cont, px(306), px(44));
  lv_obj_align(selector_cont, LV_ALIGN_RIGHT_MID, -px(12), 0);
  lv_obj_set_size(distance_selector.get_selector(), px(306), px(44));
  style_segmented(distance_selector.get_selector());

  refresh();
  ws.register_notify_update(this);
}

HomingPanel::~HomingPanel() {
  if (clock_timer != NULL) {
    lv_timer_del(clock_timer);
    clock_timer = NULL;
  }

  if (homing_cont != NULL) {
    lv_obj_del(homing_cont);
    homing_cont = NULL;
  }

  ws.unregister_notify_update(this);
}

void HomingPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  read_state(j["params"][0]);
  // Only the panel on top follows the head; foreground() catches up when it opens again.
  if (lv_obj_get_index(homing_cont) == lv_obj_get_child_cnt(lv_obj_get_parent(homing_cont)) - 1) {
    refresh();
  }
}

// Keeps the values that came in this update; a notification only carries what changed.
void HomingPanel::read_state(const json &status) {
  if (status.contains("toolhead")) {
    const json &toolhead = status["toolhead"];
    if (toolhead.contains("homed_axes") && toolhead["homed_axes"].is_string()) {
      homed_axes = toolhead["homed_axes"].template get<std::string>();
    }
    if (toolhead.contains("position") && toolhead["position"].size() >= 3) {
      for (int i = 0; i < 3; i++) {
        position[i] = toolhead["position"][i].template get<double>();
      }
    }
  }
  if (status.contains("print_stats")) {
    const json &print_stats = status["print_stats"];
    if (print_stats.contains("state") && print_stats["state"].is_string()) {
      print_state = print_stats["state"].template get<std::string>();
    }
  }
}

// The map moves to absolute positions: it needs the three axes homed and no print, running or paused.
bool HomingPanel::map_ready() {
  return homed_axes.find("x") != std::string::npos && homed_axes.find("y") != std::string::npos
    && homed_axes.find("z") != std::string::npos && print_state != "printing" && print_state != "paused";
}

void HomingPanel::refresh() {
  using namespace powerui;
  ButtonContainer *axis_btns[3][2] = {{&x_up_btn, &x_down_btn}, {&y_up_btn, &y_down_btn}, {&z_up_btn, &z_down_btn}};
  bool all_homed = true;
  bool xy_homed = true;
  for (int i = 0; i < 3; i++) {
    const bool homed = homed_axes.find("xyz"[i]) != std::string::npos;
    all_homed = all_homed && homed;
    xy_homed = xy_homed && (homed || i == 2);
    for (ButtonContainer *button : axis_btns[i]) {
      if (homed) {
        button->enable();
      } else {
        button->disable();
      }
    }
    lv_label_set_text(position_labels[i], homed ? fmt::format("{:.1f}", position[i]).c_str() : "-");
  }
  lv_label_set_text(position_title, all_homed ? "Position (mm)" : "Not homed");
  lv_obj_set_style_text_color(position_title, lv_color_hex(all_homed ? COLOR_MUTED : COLOR_WARNING), 0);

  const bool ready = map_ready();
  lv_label_set_text(map_hint, ready ? "Tap to move" : all_homed ? "Locked while printing" : "Home first");
  lv_obj_set_style_text_color(map_hint, lv_color_hex(ready ? COLOR_MUTED : COLOR_WARNING), 0);
  for (lv_obj_t *o : {map, center_btn, front_btn}) {
    if (ready) {
      lv_obj_clear_state(o, LV_STATE_DISABLED);
    } else {
      lv_obj_add_state(o, LV_STATE_DISABLED);
    }
  }

  if (xy_homed) {
    const double x = std::min(std::max(position[0], 0.0), BED_SIZE);
    const double y = std::min(std::max(position[1], 0.0), BED_SIZE);
    lv_obj_set_pos(nozzle_dot, px(std::lround(x / BED_SIZE * MAP_PX) - 9), px(std::lround((1 - y / BED_SIZE) * MAP_PX) - 9));
    lv_obj_clear_flag(nozzle_dot, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(nozzle_dot, LV_OBJ_FLAG_HIDDEN);
  }
}

// Goes to a point of the bed, raising the nozzle first when it is low.
void HomingPanel::move_to(double x, double y) {
  if (!map_ready()) {
    return;
  }
  x = std::min(std::max(x, MAP_MARGIN), BED_SIZE - MAP_MARGIN);
  y = std::min(std::max(y, MAP_MARGIN), BED_SIZE - MAP_MARGIN);
  const std::string lift = position[2] < MAP_SAFE_Z ? fmt::format("G0 Z{} F600\n", MAP_SAFE_Z) : "";
  ws.gcode_script(fmt::format("G90\n{}G0 X{:.1f} Y{:.1f} F6000", lift, x, y));
}

lv_obj_t *HomingPanel::get_container() {
  return homing_cont;
}

void HomingPanel::foreground() {
  read_state(State::get_instance()->get_data("/printer_state"_json_pointer));
  refresh();

  //Set the Z axis buttons

  auto v = Config::get_instance()->get_json("/invert_z_icon");
  bool inverted = !v.is_null() && v.template get<bool>();
  if (inverted) {
    // UP arrow
    z_up_btn.set_image(&z_farther);
    z_down_btn.set_image(&z_closer);
  } else {
    // DOWN arrow
    z_up_btn.set_image(&z_closer);
    z_down_btn.set_image(&z_farther);
  }

  lv_obj_move_foreground(homing_cont);
  powerui::overlay_open("Movement", [this]() { lv_obj_move_background(homing_cont); });
}

void HomingPanel::update_clock() {
  const std::time_t now = std::time(nullptr);
  const std::tm local_time = *std::localtime(&now);
  char time_text[6] = {};
  std::strftime(time_text, sizeof(time_text), "%H:%M", &local_time);
  lv_label_set_text(time_label, time_text);
}

void HomingPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);  
  const char * distance = lv_btnmatrix_get_btn_text(distance_selector.get_selector(),
						    distance_selector.get_selected_idx());
  std::string move_op;

  // Moving the head would ruin a print in progress. Paused, the axes can move, but homing would hit the part and
  // turning the motors off would lose the position.
  if (btn != emergency_btn.get_container()) {
    const bool is_home = btn == home_all_btn.get_container() || btn == home_z_btn.get_container();
    if (KUtils::is_printing() || is_home || btn == motoroff_btn.get_container()) {
      if (KUtils::blocked_by_print(is_home ? "Homing" : btn == motoroff_btn.get_container() ? "Motor Off" : "Movement")) {
        return;
      }
    }
  }

  if (btn == home_all_btn.get_container()) {
    spdlog::debug("home all pressed");
    ws.gcode_script("G28 X Y Z");

  }
  else if (btn == map) {
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(lv_indev_get_act(), &point);
    lv_obj_get_coords(map, &area);
    move_to(BED_SIZE * (point.x - area.x1) / lv_area_get_width(&area),
            BED_SIZE * (area.y2 - point.y) / lv_area_get_height(&area));

  }
  else if (btn == center_btn) {
    move_to(BED_SIZE / 2, BED_SIZE / 2);

  }
  else if (btn == front_btn) {
    move_to(BED_SIZE / 2, 10);

  }
  else if (btn == y_up_btn.get_container()) {
    spdlog::debug("y up pressed");
    move_op = fmt::format("G0 Y+{} F1200", distance);

  }
  else if (btn == y_down_btn.get_container()) {
    spdlog::debug("y down pressed");
    move_op = fmt::format("G0 Y-{} F1200", distance);

  }
  else if (btn == x_up_btn.get_container()) {
    spdlog::debug("x up pressed");
    move_op = fmt::format("G0 X+{} F1200", distance);

  }
  else if (btn == x_down_btn.get_container()) {
    spdlog::debug("x down pressed");
    move_op = fmt::format("G0 X-{} F1200", distance);

  }
  else if (btn == z_up_btn.get_container()) {
    spdlog::debug("z up pressed");
    move_op = fmt::format("G0 Z+{} F1200", distance);

  }
  else if (btn == z_down_btn.get_container()) {
    spdlog::debug("z down pressed");
    move_op = fmt::format("G0 Z-{} F1200", distance);

  }
  else if (btn == home_z_btn.get_container()) {
    spdlog::debug("home z pressed");
    ws.gcode_script("G28 Z");

  }
  else if (btn == emergency_btn.get_container()) {
    spdlog::debug("emergency stop pressed");
    ws.send_jsonrpc("printer.emergency_stop");

  }
  else if (btn == motoroff_btn.get_container()) {
    spdlog::debug("motor off pressed");
    ws.gcode_script("M84");

  }
  else {
    spdlog::debug("Unknown action button pressed");
  }

  if (move_op.size() > 0) {
    // ws.gcode_script("G91");
    ws.gcode_script(fmt::format("G91\n{}\nG90", move_op));
  }
}

void HomingPanel::handle_selector_cb(lv_event_t *event) {
  lv_obj_t * obj = lv_event_get_target(event);
  uint32_t idx = lv_btnmatrix_get_selected_btn(obj);
  distance_selector.set_selected_idx(idx);
  spdlog::debug("selector move distance index {}", idx);
}
