#include "init_panel.h"
#include "utils.h"
#include "state.h"
#include "config.h"
#include "powerui.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace {
// Written by the firmware during a print, to continue it after a power loss.
const char *UNFINISHED_PRINT_FILE = "/usr/data/creality/userdata/config/print_file_name.json";
const char *UNFINISHED_LAYER_FILE = "/usr/data/creality/userdata/config/gcode_layer.json";

json read_json(const char *path) {
  std::ifstream in(path);
  return json::parse(in, nullptr, false);
}
}  // namespace

InitPanel::InitPanel(MainPanel &mp, BedMeshPanel &bmp, std::mutex& l)
  : cont(lv_obj_create(lv_scr_act()))
  , spinner(NULL)
  , label(NULL)
  , main_panel(mp)
  , bedmesh_panel(bmp)
  , lv_lock(l)
{
  using namespace powerui;

  // PowerUI notice: a card with a green spinner and the message, centered at the top.
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(cont, LV_SIZE_CONTENT, px(52));
  lv_obj_align(cont, LV_ALIGN_TOP_MID, 0, px(14));
  lv_obj_set_style_bg_color(cont, lv_color_hex(COLOR_CARD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(cont, px(12), LV_PART_MAIN);
  lv_obj_set_style_border_width(cont, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(cont, lv_color_hex(COLOR_WHITE), LV_PART_MAIN);
  lv_obj_set_style_border_opa(cont, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(cont, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(cont, px(20), LV_PART_MAIN);
  lv_obj_set_style_pad_ver(cont, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_column(cont, px(14), LV_PART_MAIN);
  lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  Config *conf = Config::get_instance();
  bool waiting = !conf->get_json("/default_printer").is_null();

  if (waiting) {
    spinner = lv_spinner_create(cont, 1000, 60);
    lv_obj_set_size(spinner, px(22), px(22));
    lv_obj_set_style_arc_width(spinner, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(COLOR_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_clear_flag(spinner, LV_OBJ_FLAG_CLICKABLE);
  }

  label = powerui::label(cont, waiting ? "Waiting for printer to initialize..."
                                       : "Welcome to PowerScreen. Use the Setting Panel to add your printers.",
                         &lv_font_montserrat_16, lv_color_hex(COLOR_FG));
  build_error_card();
}

void InitPanel::build_error_card() {
  using namespace powerui;
  const int w = 600, h = 260;
  error_card = card(lv_scr_act(), 0, 0, w, h);
  lv_obj_align(error_card, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(error_card, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_border_color(error_card, lv_color_hex(COLOR_DESTRUCTIVE), 0);
  lv_obj_set_style_border_opa(error_card, LV_OPA_40, 0);
  lv_obj_set_pos(powerui::label(error_card, "Klipper stopped", &lv_font_montserrat_20, lv_color_hex(COLOR_DESTRUCTIVE)),
                 px(24), px(20));

  // The reason can be long (a configuration error): it scrolls.
  lv_obj_t *box = plain(error_card);
  lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_scroll_dir(box, LV_DIR_VER);
  lv_obj_set_pos(box, px(24), px(56));
  lv_obj_set_size(box, px(w - 48), px(h - 56 - 86));
  error_text = powerui::label(box, "", &lv_font_montserrat_16, lv_color_hex(COLOR_FG));
  lv_label_set_long_mode(error_text, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(error_text, px(w - 48));

  lv_event_cb_t cb = [](lv_event_t *e) { ((InitPanel *)e->user_data)->handle_error_button(e); };
  close_btn = action_button(error_card, NULL, "Close", ActionKind::Outline, 24, h - 70, 176, 50, cb, this);
  restart_btn = action_button(error_card, NULL, "Restart Klipper", ActionKind::Outline, 212, h - 70, 176, 50, cb, this);
  firmware_btn = action_button(error_card, NULL, "Restart Firmware", ActionKind::Primary, 400, h - 70, 176, 50, cb, this);
}

void InitPanel::handle_error_button(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  lv_obj_add_flag(error_card, LV_OBJ_FLAG_HIDDEN);
  if (btn == close_btn) {
    return;
  }
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(cont);
  ws->send_jsonrpc(btn == restart_btn ? "printer.restart" : "printer.firmware_restart");
}

void InitPanel::watch_klipper(KWebSocketClient &client) {
  ws = &client;
  // Klipper tells every failed command with a "!!" line, whoever sent it.
  client.register_method_callback("notify_gcode_response", "InitPanel", [this](json &j) {
    const json &line = j["/params/0"_json_pointer];
    if (line.is_string() && line.get<std::string>().rfind("!!", 0) == 0) {
      std::lock_guard<std::mutex> lock(lv_lock);
      powerui::error_notice(KUtils::klipper_error_text(line.get<std::string>().substr(2)));
    }
  });
  client.register_method_callback("notify_klippy_shutdown", "InitPanel", [this](json &) { ask_klipper_state(); });
  // Moonraker does not tell when Klipper fails to start: ask while the notice is on the screen.
  lv_timer_create([](lv_timer_t *t) {
    InitPanel *panel = (InitPanel *)t->user_data;
    if (panel->ws->is_online() && !lv_obj_has_flag(panel->cont, LV_OBJ_FLAG_HIDDEN)) {
      panel->ask_klipper_state();
    }
  }, 3000, this);
}

void InitPanel::ask_klipper_state() {
  ws->send_jsonrpc("printer.info", [this](json &j) { show_klipper_state(j["/result"_json_pointer]); });
}

// `info` has the state of Klipper and its reason. Only an error or a shutdown is shown.
void InitPanel::show_klipper_state(const json &info) {
  const std::string state = info.is_object() ? info.value("state", "") : "";
  if (state != "error" && state != "shutdown") {
    return;
  }
  const std::string reason = KUtils::klipper_error_text(info.value("state_message", ""));
  spdlog::warn("klipper {}: {}", state, reason);
  std::lock_guard<std::mutex> lock(lv_lock);
  lv_label_set_text(error_text, reason.c_str());
  lv_obj_add_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(error_card, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(error_card);
}

// The firmware knows if a print was cut. Ask only when idle: during a print the same question deletes its list of
// excluded objects.
void InitPanel::check_unfinished_print() {
  const json klipper = State::get_instance()->get_data("/printer_state/webhooks/state"_json_pointer);
  const json state = State::get_instance()->get_data("/printer_state/print_stats/state"_json_pointer);
  if (asking_unfinished || klipper != "ready" || state != "standby") {
    return;
  }
  ws->send_jsonrpc("printer.pause_resume.check_continue_print_state", [this](json &j) {
    if (j["/result/file_state"_json_pointer] == true && j["/result/eeprom_state"_json_pointer] == true) {
      ask_unfinished_print();
    }
  });
}

void InitPanel::ask_unfinished_print() {
  const json info = read_json(UNFINISHED_PRINT_FILE);
  const std::string path = info.is_object() ? info.value("file_path", "") : "";
  const std::string root = "/gcodes/";
  const size_t at = path.find(root);
  if (asking_unfinished || at == std::string::npos) {
    return;
  }
  std::string file = path.substr(at + root.size());
  const std::string name = KUtils::clean_file_name(file);
  for (size_t quote = file.find('"'); quote != std::string::npos; quote = file.find('"', quote + 2)) {
    file.insert(quote, "\\");
  }
  const json layer = read_json(UNFINISHED_LAYER_FILE);
  const int number = layer.is_object() ? layer.value("layer", 0) : 0;

  std::lock_guard<std::mutex> lock(lv_lock);
  asking_unfinished = true;
  powerui::confirm_dialog(
      "Print interrupted",
      fmt::format("{}{}\nContinue only if the part is still in place and the bed has not moved.", name, number > 0 ? fmt::format(", layer {}", number) : "").c_str(),
      "Continue print", powerui::ActionKind::Primary,
      [this, file]() {
        asking_unfinished = false;
        ws->gcode_script(fmt::format("SDCARD_PRINT_FILE FILENAME=\"{}\" ISCONTINUEPRINT=True", file));
      },
      "Discard",
      [this]() {
        asking_unfinished = false;
        if (!KUtils::is_print_active()) {  // one started from Fluidd meanwhile keeps its own data
          ws->send_jsonrpc("printer.pause_resume.cancel_continue_print");
        }
      });
}

InitPanel::~InitPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }
}

void InitPanel::connected(KWebSocketClient &ws) {
  spdlog::debug("init panel connected");
  State *state = State::get_instance();
  state->reset();

  ws.send_jsonrpc("printer.objects.list", [this, &ws](json& d) {
    State *state = State::get_instance();
	state->set_data("printer_objs", d, "/result");

	ws.send_jsonrpc("server.files.roots",
			[](json& j) { State::get_instance()->set_data("roots", j, "/result"); });

	ws.send_jsonrpc("printer.info",
			[](json& j) { State::get_instance()->set_data("printer_info", j, "/result"); });
	
	json h = {
	  { "namespace", "fluidd" },
	  { "key", "console" }
	};
	ws.send_jsonrpc("server.database.get_item", h,
			[](json& j) { State::get_instance()->set_data("console", j, "/result/value"); });

	h = {
	  { "namespace", "powerscreen" }
	};
	ws.send_jsonrpc("server.database.get_item", h,
			[](json& j) { State::get_instance()->set_data("powerscreensettings", j, "/result/value"); });

	// console
	this->main_panel.subscribe();

	// spoolman
	ws.send_jsonrpc("server.info", [this](json &j) {
	  spdlog::debug("server_info {}", j.dump());
	  State::get_instance()->set_data("server_info", j, "/result");
	  
	  auto &components = j["/result/components"_json_pointer];
	  if (!components.is_null()) {
	    const auto &has_spoolman = components.template get<std::vector<std::string>>();
	    if (std::find(has_spoolman.begin(), has_spoolman.end(), "spoolman") != has_spoolman.end()) {
	      this->main_panel.enable_spoolman();
	    }
	  }
	});

	auto display_sensors = state->get_display_sensors();
	this->main_panel.create_sensors(display_sensors);

	auto display_fans = state->get_display_fans();
	this->main_panel.create_fans(display_fans);

	auto display_leds = state->get_display_leds();
	this->main_panel.create_leds(display_leds);

	// subscribe to all objects except gcode_macro
	auto objs = d["/result/objects"_json_pointer];
	if (!objs.is_null()) {
	  json sub_objs;
	  for (auto &obj : objs) {
	    std::string obj_name = obj.template get<std::string>();
	    if (obj_name.rfind("gcode_macro ", 0 ) != 0) {
	      sub_objs[obj_name] = nullptr;
	    }
	  }

	  sub_objs["tmcstatus"] = nullptr;

	  json subs = {{ "objects", sub_objs }};
	  spdlog::debug("subcribing to {}", subs.dump());
	  ws.send_jsonrpc("printer.objects.subscribe", subs,
			  [this](json &data) {
			    State::get_instance()->set_data("printer_state",
							    data, "/result/status");
			    this->main_panel.init(data);
			    this->bedmesh_panel.refresh_views_with_lock(
									data["/result/status/bed_mesh"_json_pointer]);
			    spdlog::debug("done init");
			    {
			      std::lock_guard<std::mutex> lock(this->lv_lock);
			      lv_obj_add_flag(this->cont, LV_OBJ_FLAG_HIDDEN);
			      lv_obj_move_background(this->cont);
			      lv_obj_add_flag(this->error_card, LV_OBJ_FLAG_HIDDEN);
			    }
			    // It also answers when Klipper is already stopped.
			    show_klipper_state(data["/result/status/webhooks"_json_pointer]);
			    check_unfinished_print();
			  });
	}
  });

  ws.send_jsonrpc("machine.device_power.devices", [this](json& j) {
    main_panel.get_tune_panel().set_power_devices(j);
  });
}

void InitPanel::disconnected(KWebSocketClient &ws) {
  spdlog::debug("init panel disconnected");
  KUtils::reset_filament_move();
  std::lock_guard<std::mutex> lock(lv_lock);
  main_panel.get_tune_panel().end_calibrations();
  lv_obj_add_flag(error_card, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(cont);
}

void InitPanel::set_message(const char *message) {
	lv_label_set_text(label, message);
}
