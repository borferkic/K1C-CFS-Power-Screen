#include "printertune_panel.h"

LV_IMG_DECLARE(ui_console_img);
#include "state.h"
#include "powerui.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cctype>
#include <experimental/filesystem>
#include <utility>
#include <vector>

namespace fs = std::experimental::filesystem;

LV_IMG_DECLARE(bedmesh_img);
LV_IMG_DECLARE(fine_tune_img);
LV_IMG_DECLARE(ui_resonance_img);
LV_IMG_DECLARE(ui_belts_img);
LV_IMG_DECLARE(limit_img);
LV_IMG_DECLARE(motor_img);
LV_IMG_DECLARE(chart_img);

LV_IMG_DECLARE(ui_icon_plug_zap);
LV_IMG_DECLARE(cooldown_img);
LV_IMG_DECLARE(extruder);

PrinterTunePanel::PrinterTunePanel(KWebSocketClient &c, std::mutex &l, lv_obj_t *parent, FineTunePanel &finetune)
  : ws(c)
  , cont(lv_obj_create(parent))
  , lv_lock(l)
  , tmc_tune_available(false)
  , tmc_status_available(false)
  , power_devices_available(false)
  , nozzle_clean_mode(0)
  , bedmesh_panel(c, l)
  , finetune_panel(finetune)
  , limits_panel(c, l)
  , inputshaper_panel(c, l)
  , belts_calibration_panel(c, l)
  , tmc_tune_panel(c)
  , tmc_status_panel(c, l)
  , power_panel(c, l)
  , pid_tune_panel(c, l)
  , bedmesh_btn(cont, &bedmesh_img, "Bed Mesh", &PrinterTunePanel::_handle_callback, this, true)
  , finetune_btn(cont, &fine_tune_img, "Fine Tune", &PrinterTunePanel::_handle_callback, this, true)
  , inputshaper_btn(cont, &ui_resonance_img, "Input Shaper", &PrinterTunePanel::_handle_callback, this, true)
  , belts_calibration_btn(cont, &ui_belts_img, "Belts / Shake", &PrinterTunePanel::_handle_callback, this, true)
  , limits_btn(cont, &limit_img, "Limits", &PrinterTunePanel::_handle_callback, this, true)
  , tmc_tune_btn(cont, &motor_img, "TMC Autotune", &PrinterTunePanel::_handle_callback, this, true)
  , tmc_status_btn(cont, &chart_img, "TMC Metrics", &PrinterTunePanel::_handle_callback, this, true)
  , power_devices_btn(cont, &ui_icon_plug_zap, "Power Devices", &PrinterTunePanel::_handle_callback, this, true)
  , console_btn(cont, &ui_console_img, "Console", &PrinterTunePanel::_handle_callback, this, true)
  , pid_tune_btn(cont, &cooldown_img, "PID Tune", &PrinterTunePanel::_handle_callback, this, true)
  , nozzle_clean_btn(cont, &extruder, "Nozzle Clean", &PrinterTunePanel::_handle_callback, this, true)
{
  bedmesh_btn.set_subtitle("Probe the bed");
  finetune_btn.set_subtitle("Z, speed, flow");
  inputshaper_btn.set_subtitle("Resonance");
  belts_calibration_btn.set_subtitle("Belt tension");
  limits_btn.set_subtitle("Speed, accel");
  tmc_tune_btn.set_subtitle("Motor drivers");
  tmc_status_btn.set_subtitle("Driver stats");
  power_devices_btn.set_subtitle("Power outlets");
  console_btn.set_subtitle("G-code");
  pid_tune_btn.set_subtitle("Hotend and bed");
  nozzle_clean_btn.set_subtitle("Asks first");

  lv_obj_move_background(cont);

  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));

  tmc_tune_btn.disable();

  // Same background as the other screens.
  lv_obj_set_style_bg_color(cont, lv_color_hex(powerui::COLOR_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(cont, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(cont, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(cont, 0, LV_PART_MAIN);
  const char *titles[3] = {"PRINT QUALITY", "CALIBRATE", "ADVANCED"};
  for (int g = 0; g < 3; g++) {
    group_labels[g] = powerui::label(cont, titles[g], &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
  }

  relayout();
}

void PrinterTunePanel::relayout() {
  using powerui::px;
  const std::vector<std::pair<SquareButton *, bool>> groups[3] = {
    {{&finetune_btn, true}, {&bedmesh_btn, true}, {&nozzle_clean_btn, nozzle_clean_mode != 0}},
    {{&inputshaper_btn, true}, {&belts_calibration_btn, true}, {&pid_tune_btn, true}},
    {{&limits_btn, true},
     {&tmc_status_btn, tmc_status_available},
     {&console_btn, true},
     {&tmc_tune_btn, tmc_tune_available},
     {&power_devices_btn, power_devices_available}},
  };

  // Three tiles per row. Three rows fill the panel; with more, it scrolls.
  int slot = 0;
  int y = 10;
  for (int g = 0; g < 3; g++) {
    lv_obj_set_pos(group_labels[g], px(14), px(y));
    y += 22;
    int column = 0;
    for (const auto &entry : groups[g]) {
      lv_obj_t *btn = entry.first->get_button();
      if (!entry.second) {
        lv_obj_add_flag(btn, LV_OBJ_FLAG_HIDDEN);
        continue;
      }
      if (column == 3) {
        column = 0;
        y += 120;
      }
      lv_obj_clear_flag(btn, LV_OBJ_FLAG_HIDDEN);
      lv_obj_set_size(btn, px(228), px(108));
      lv_obj_set_pos(btn, px(12 + column * 240), px(y));
      column++;
      slot++;
    }
    y += 120;
  }
  if (px(y - 12) > powerui::overlay_height_px()) {
    lv_obj_add_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(cont, LV_DIR_VER);
  } else {
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  }
  spdlog::debug("calibrations: {} buttons (tmc_tune={}, tmc_status={}, power={})",
                slot, tmc_tune_available, tmc_status_available, power_devices_available);
}

void PrinterTunePanel::set_power_devices(json &j) {
  power_panel.create_devices(j);

  auto &devices = j["/result/devices"_json_pointer];
  const bool available = devices.is_array() && !devices.empty();
  std::lock_guard<std::mutex> lock(lv_lock);
  if (available != power_devices_available) {
    power_devices_available = available;
    relayout();
  }
}

PrinterTunePanel::~PrinterTunePanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

lv_obj_t *PrinterTunePanel::get_container() {
  return cont;
}

BedMeshPanel& PrinterTunePanel::get_bedmesh_panel() {
  return bedmesh_panel;
}

PowerPanel& PrinterTunePanel::get_power_panel() {
  return power_panel;
}

void PrinterTunePanel::end_calibrations() {
  bedmesh_panel.end_calibration();
  inputshaper_panel.end_calibration();
  belts_calibration_panel.end_test();
  pid_tune_panel.set_tuning(false);
}

void PrinterTunePanel::init(json &j) {
  limits_panel.init(j);
  pid_tune_panel.init(j);

  tmc_status_panel.init(j);

  // TODO: handle remote powerscreen instance
  State *s = State::get_instance();
  tmc_tune_available = false;
  auto kp = s->get_data("/printer_info/klipper_path"_json_pointer);
  if (!kp.is_null()) {
    auto p = fs::path(kp.template get<std::string>()) / "klippy/extras/motor_database.cfg";
    if (fs::exists(p)) {
      tmc_tune_available = true;
      tmc_tune_btn.enable();
      tmc_tune_panel.init(j, p);
    }
  }

  // TMC Metrics needs the powerscreen_module_loader section, which registers the _PS_LOAD_MODULE command
  // (a Python command: it is neither a macro nor a Klipper object), or the tmcstatus module already loaded.
  tmc_status_available = false;
  nozzle_clean_mode = 0;
  auto &printer_config = s->get_data("/printer_state/configfile/config"_json_pointer);
  if (printer_config.is_object() && printer_config.contains("powerscreen_module_loader")) {
    tmc_status_available = true;
  }
  auto &objects = s->get_data("/printer_objs/objects"_json_pointer);
  if (objects.is_array()) {
    for (auto &o : objects) {
      if (!o.is_string()) {
        continue;
      }
      std::string name = o.template get<std::string>();
      std::transform(name.begin(), name.end(), name.begin(), ::tolower);
      if (name == "tmcstatus") {
        tmc_status_available = true;
      }
      if (name == "box") {
        nozzle_clean_mode = 1;
      } else if (name == "gcode_macro ps_nocfs_clean_brush" && nozzle_clean_mode == 0) {
        nozzle_clean_mode = 2;
      }
    }
  }

  relayout();
}

void PrinterTunePanel::handle_callback(lv_event_t *event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
    lv_obj_t *btn = lv_event_get_current_target(event);

    if (btn == finetune_btn.get_button()) {
      spdlog::trace("tune finetune pressed");
      finetune_panel.foreground();
    } else if (btn == bedmesh_btn.get_button()) {
      spdlog::trace("tune bedmesh pressed");
      bedmesh_panel.foreground();
    } else if (btn == inputshaper_btn.get_button()) {
      spdlog::trace("tune inputshaper pressed");
      inputshaper_panel.foreground();
    } else if (btn == belts_calibration_btn.get_button()) {
      spdlog::trace("tune belts pressed");
      belts_calibration_panel.foreground();
    } else if (btn == limits_btn.get_button()) {
      spdlog::trace("limits pressed");
      limits_panel.foreground();
    } else if (btn == tmc_tune_btn.get_button()) {
      spdlog::trace("tmc auto tune pressed");
      tmc_tune_panel.foreground();
    } else if (btn == tmc_status_btn.get_button()) {
      spdlog::trace("tmc metrics pressed");
      tmc_status_panel.foreground();
    } else if (btn == console_btn.get_button()) {
      spdlog::trace("console pressed");
      if (console_callback) {
        console_callback();
      }
    } else if (btn == power_devices_btn.get_button()) {
      spdlog::trace("power devices pressed");
      power_panel.foreground();
    } else if (btn == pid_tune_btn.get_button()) {
      spdlog::trace("pid tune pressed");
      pid_tune_panel.foreground();
    } else if (btn == nozzle_clean_btn.get_button()) {
      spdlog::trace("nozzle clean pressed");
      clean_nozzle();
    }
  }
}

// Wipe the nozzle on the brush: the CFS box command when the printer has it, else the Power Script brush macro.
void PrinterTunePanel::clean_nozzle() {
  if (KUtils::blocked_by_print("Nozzle Clean")) {
    return;
  }

  const int mode = nozzle_clean_mode;
  powerui::confirm_dialog("Clean the nozzle?",
                          "The toolhead moves to the brush and wipes the nozzle. Keep the area around the brush clear.",
                          "Clean", powerui::ActionKind::Primary, [this, mode]() {
    std::string script;
    if (!KUtils::is_homed()) {
      script += "G28\n";
    }
    if (mode == 1) {
      script += "BOX_NOZZLE_CLEAN";
    } else {
      auto z = State::get_instance()->get_data("/printer_state/toolhead/position/2"_json_pointer);
      if (z.is_number() && z.template get<double>() < 30.0) {
        script += "G90\nG1 Z30 F600\n";
      }
      script += "G90\nG0 X148.5 F5000\nG0 Y225 F5000\nPS_NOCFS_CLEAN_BRUSH";
    }
    spdlog::debug("nozzle clean: {}", script);
    ws.gcode_script(script);
  });
}
