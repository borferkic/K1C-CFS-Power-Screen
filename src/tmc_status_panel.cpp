#include "tmc_status_panel.h"
#include "powerui.h"
#include "spdlog/spdlog.h"

using namespace powerui;

TmcStatusPanel::TmcStatusPanel(KWebSocketClient &c, std::mutex &l)
  : NotifyConsumer(l)
  , ws(c)
  , cont(lv_obj_create(lv_scr_act()))
  , motors{{"tmc2209 stepper_x", "X motor"},
           {"tmc2209 stepper_y", "Y motor"},
           {"tmc2209 stepper_z", "Z motor"},
           {"tmc2209 extruder", "Extruder"}}
{
  lv_obj_move_background(cont);
  style_overlay_root(cont);

  for (int i = 0; i < 4; i++) {
    build_card(motors[i], i % 2 == 0 ? 12 : 374, i < 2 ? 12 : 212);
  }
  lv_obj_t *note = label(cont, "Read only. Klipper reads each motor that is on once per second.",
                         &lv_font_montserrat_12, lv_color_hex(COLOR_MUTED));
  lv_obj_set_pos(note, px(14), px(412));

  ws.register_notify_update(this);
}

TmcStatusPanel::~TmcStatusPanel() {
  ws.unregister_notify_update(this);
  lv_obj_del(cont);
}

void TmcStatusPanel::build_card(Motor &motor, int x, int y) {
  lv_obj_t *k = card(cont, x, y, 350, 188);

  lv_obj_set_pos(label(k, motor.title, &lv_font_montserrat_20, lv_color_hex(COLOR_FG)), px(20), px(16));
  motor.badge = badge(k, "Off", lv_color_hex(COLOR_MUTED));
  lv_obj_align(motor.badge, LV_ALIGN_TOP_RIGHT, -px(16), px(16));
  motor.current = label(k, "0.00 A", &lv_font_montserrat_40, lv_color_hex(COLOR_FG));
  lv_obj_set_pos(motor.current, px(20), px(48));

  const char *names[3] = {"Moving current", "Holding current", "Driver temperature"};
  lv_obj_t **values[3] = {&motor.running, &motor.holding, &motor.temperature};
  for (int i = 0; i < 3; i++) {
    const int row = 104 + i * 24;
    lv_obj_set_pos(label(k, names[i], &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED)), px(20), px(row));
    *values[i] = label(k, "-", &lv_font_montserrat_14, lv_color_hex(COLOR_FG));
    lv_obj_align(*values[i], LV_ALIGN_TOP_RIGHT, -px(20), px(row));
  }
}

void TmcStatusPanel::foreground() {
  lv_obj_move_foreground(cont);
  overlay_open("TMC Metrics", [this]() { lv_obj_move_background(cont); });
}

void TmcStatusPanel::init(json &j) {
  update(j["/result/status"_json_pointer]);
}

void TmcStatusPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);
  update(j["/params/0"_json_pointer]);
}

// Klipper only sends the fields that changed.
void TmcStatusPanel::update(json &status) {
  if (!status.is_object()) {
    return;
  }
  for (Motor &motor : motors) {
    auto found = status.find(motor.object);
    if (found == status.end() || !found->is_object()) {
      continue;
    }
    const json &data = *found;
    bool changed = false;
    for (auto &field : {std::make_pair("run_current", &motor.run_current), std::make_pair("hold_current", &motor.hold_current)}) {
      if (data.contains(field.first) && data[field.first].is_number()) {
        *field.second = data[field.first].get<double>();
        changed = true;
      }
    }
    if (data.contains("drv_status")) {
      motor.driver = data["drv_status"];
      changed = true;
    }
    if (changed) {
      show(motor);
    }
  }
}

void TmcStatusPanel::show(const Motor &motor) {
  const auto any = [&motor](std::initializer_list<const char *> flags) {
    for (const char *flag : flags) {
      if (motor.driver.contains(flag)) {
        return true;
      }
    }
    return false;
  };
  const bool on = motor.driver.is_object();
  const bool still = any({"stst"});

  if (any({"ot", "s2ga", "s2gb", "s2vsa", "s2vsb"})) {  // too hot to run, or a short circuit
    badge_set(motor.badge, "Fault", lv_color_hex(COLOR_DESTRUCTIVE));
  } else if (any({"otpw"})) {
    badge_set(motor.badge, "Hot", lv_color_hex(COLOR_WARNING));
  } else {
    badge_set(motor.badge, !on ? "Off" : still ? "Holding" : "Moving", lv_color_hex(on ? COLOR_ACCENT : COLOR_MUTED));
  }

  const double current = !on ? 0 : still ? motor.hold_current : motor.run_current;
  lv_label_set_text(motor.current, fmt::format("{:.2f} A", current).c_str());
  lv_label_set_text(motor.running, fmt::format("{:.2f} A", motor.run_current).c_str());
  lv_label_set_text(motor.holding, fmt::format("{:.2f} A", motor.hold_current).c_str());

  // The driver has no thermometer: it only tells which of these limits it is over.
  const char *temperature = on ? "Under 120 °C" : "-";
  if (any({"t157"})) {
    temperature = "Over 157 °C";
  } else if (any({"t150"})) {
    temperature = "Over 150 °C";
  } else if (any({"t143"})) {
    temperature = "Over 143 °C";
  } else if (any({"t120"})) {
    temperature = "Over 120 °C";
  }
  lv_label_set_text(motor.temperature, temperature);
}
