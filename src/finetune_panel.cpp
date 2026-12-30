#include "finetune_panel.h"
#include "powerui.h"
#include "state.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace powerui;

namespace {
struct Spec {
  const char *title;
  const char *steps[4];
  int default_step;
};
const Spec SPECS[] = {{"Z offset", {"0.01", "0.025", "0.05", ""}, 0},
                      {"Pressure advance", {"0.001", "0.005", "0.01", ""}, 1},
                      {"Speed", {"1", "5", "10", ""}, 1},
                      {"Flow", {"1", "5", "10", ""}, 0}};

// Value of a status object, or `fallback` when it is not there.
double number_at(const json &object, const char *key, double fallback) {
  auto it = object.find(key);
  return it != object.end() && it->is_number() ? it->get<double>() : fallback;
}

json printer_object(const char *name) {
  return State::get_instance()->get_data(json::json_pointer(std::string("/printer_state/") + name));
}
}

FineTunePanel::FineTunePanel(KWebSocketClient &websocket_client, std::mutex &l)
  : NotifyConsumer(l)
  , ws(websocket_client)
  , panel_cont(plain(lv_scr_act()))
{
  lv_obj_move_background(panel_cont);
  lv_obj_set_size(panel_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_add_flag(panel_cont, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(panel_cont, lv_color_hex(COLOR_BG), 0);
  lv_obj_set_style_bg_opa(panel_cont, LV_OPA_COVER, 0);

  auto on_button = [](lv_event_t *e) { static_cast<FineTunePanel *>(e->user_data)->handle_button(e); };
  for (int i = 0; i < METRICS; ++i) {
    Row &row = rows[i];
    lv_obj_t *box = card(panel_cont, 12, 12 + i * 105, 712, 97);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_pos(label(box, SPECS[i].title, &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED)), px(16), px(16));
    row.value = label(box, "--", &lv_font_montserrat_24, lv_color_hex(COLOR_FG));
    lv_obj_set_pos(row.value, px(16), px(42));

    lv_obj_set_pos(label(box, i == Z_OFFSET ? "Step (mm)" : i == PRESSURE_ADVANCE ? "Step" : "Step (%)", &lv_font_montserrat_12,
                         lv_color_hex(COLOR_MUTED)), px(186), px(12));
    row.steps = lv_btnmatrix_create(box);
    lv_btnmatrix_set_map(row.steps, const_cast<const char **>(SPECS[i].steps));
    lv_btnmatrix_set_btn_ctrl_all(row.steps, LV_BTNMATRIX_CTRL_CHECKABLE);
    lv_btnmatrix_set_one_checked(row.steps, true);
    lv_btnmatrix_set_btn_ctrl(row.steps, SPECS[i].default_step, LV_BTNMATRIX_CTRL_CHECKED);
    lv_obj_set_size(row.steps, px(210), px(50));
    lv_obj_set_pos(row.steps, px(186), px(32));
    style_segmented(row.steps);
    lv_obj_set_style_text_font(row.steps, &lv_font_montserrat_14, LV_PART_ITEMS);

    row.down = action_button(box, NULL, "-", ActionKind::Outline, 414, 13, 92, 69, on_button, this);
    row.up = action_button(box, NULL, "+", ActionKind::Outline, 516, 13, 92, 69, on_button, this);
    row.reset = action_button(box, NULL, "Reset", ActionKind::Outline, 622, 13, 76, 69, on_button, this);
    for (lv_obj_t *btn : {row.down, row.up}) {
      lv_obj_set_style_bg_color(btn, lv_color_hex(COLOR_SECONDARY), 0);
      lv_obj_set_style_bg_color(btn, lv_color_hex(COLOR_PRESSED), LV_STATE_PRESSED);
      lv_obj_set_style_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_24, 0);
    }
    lv_obj_set_style_text_font(lv_obj_get_child(row.reset, 0), &lv_font_montserrat_14, 0);
  }

  ws.register_notify_update(this);
}

FineTunePanel::~FineTunePanel() {
  if (panel_cont != NULL) {
    lv_obj_del(panel_cont);
    panel_cont = NULL;
  }
  ws.unregister_notify_update(this);
}

// Updates the values present in a (possibly partial) printer status.
void FineTunePanel::show_values(const json &status) {
  auto move = status.find("gcode_move");
  if (move != status.end() && move->is_object()) {
    auto origin = move->find("homing_origin");
    if (origin != move->end() && origin->is_array() && origin->size() > 2 && (*origin)[2].is_number()) {
      lv_label_set_text(rows[Z_OFFSET].value, fmt::format("{:.3f} mm", (*origin)[2].get<double>()).c_str());
    }
    for (int i : {SPEED, FLOW}) {
      const double factor = number_at(*move, i == SPEED ? "speed_factor" : "extrude_factor", -1);
      if (factor >= 0) {
        lv_label_set_text(rows[i].value, fmt::format("{} %", std::lround(factor * 100)).c_str());
      }
    }
  }
  auto extruder = status.find("extruder");
  if (extruder != status.end() && extruder->is_object()) {
    const double advance = number_at(*extruder, "pressure_advance", -1);
    if (advance >= 0) {
      lv_label_set_text(rows[PRESSURE_ADVANCE].value, fmt::format("{:.3f}", advance).c_str());
    }
  }
}

void FineTunePanel::foreground() {
  show_values(json{{"gcode_move", printer_object("gcode_move")}, {"extruder", printer_object("extruder")}});
  lv_obj_move_foreground(panel_cont);
  powerui::overlay_open("Fine Tune", [this]() { lv_obj_move_background(panel_cont); });
}

void FineTunePanel::consume(json &j) {
  auto params = j.find("params");
  if (params == j.end() || !params->is_array() || params->empty() || !(*params)[0].is_object()) {
    return;
  }
  std::lock_guard<std::mutex> lock(lv_lock);
  show_values((*params)[0]);
}

void FineTunePanel::handle_button(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  for (int i = 0; i < METRICS; ++i) {
    if (btn == rows[i].reset) {
      reset(i);
      return;
    }
    if (btn != rows[i].up && btn != rows[i].down) {
      continue;
    }
    for (int s = 0; s < 3; ++s) {
      if (lv_btnmatrix_has_btn_ctrl(rows[i].steps, s, LV_BTNMATRIX_CTRL_CHECKED)) {
        const double step = std::stod(SPECS[i].steps[s]);
        adjust(i, btn == rows[i].up ? step : -step);
        return;
      }
    }
  }
}

void FineTunePanel::adjust(int metric, double step) {
  if (metric == Z_OFFSET) {
    ws.gcode_script(fmt::format("SET_GCODE_OFFSET Z_ADJUST={:+.3f} MOVE=1", step));
    return;
  }
  if (metric == PRESSURE_ADVANCE) {
    const double current = number_at(printer_object("extruder"), "pressure_advance", -1);
    if (current >= 0) {
      ws.gcode_script(fmt::format("SET_PRESSURE_ADVANCE ADVANCE={:.4f}", std::max(0.0, current + step)));
    }
    return;
  }
  const double current = number_at(printer_object("gcode_move"), metric == SPEED ? "speed_factor" : "extrude_factor", -1);
  if (current >= 0) {
    ws.gcode_script(fmt::format("{} S{}", metric == SPEED ? "M220" : "M221", std::max(1L, std::lround(current * 100 + step))));
  }
}

void FineTunePanel::reset(int metric) {
  if (metric == Z_OFFSET) {
    ws.gcode_script("SET_GCODE_OFFSET Z=0 MOVE=1");
  } else if (metric == PRESSURE_ADVANCE) {
    const json advance = State::get_instance()->get_data(
      "/printer_state/configfile/settings/extruder/pressure_advance"_json_pointer);
    if (advance.is_number()) {
      ws.gcode_script(fmt::format("SET_PRESSURE_ADVANCE ADVANCE={}", advance.get<double>()));
    }
  } else {
    ws.gcode_script(metric == SPEED ? "M220 S100" : "M221 S100");
  }
}
