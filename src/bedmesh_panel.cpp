#include "bedmesh_panel.h"
#include "powerui.h"
#include "state.h"
#include "utils.h"
#include "spdlog/spdlog.h"

#include <vector>
#include <cmath>
#include <algorithm>
#include <string>

LV_IMG_DECLARE(ui_icon_trash);
LV_IMG_DECLARE(ui_icon_grid);
LV_IMG_DECLARE(ui_icon_save);


static lv_color_t color_gradient(double offset);

BedMeshPanel::BedMeshPanel(KWebSocketClient &c, std::mutex &l)
  : NotifyConsumer(l)
  , ws(c)
  , cont(lv_obj_create(lv_scr_act()))
  , prompt(lv_obj_create(lv_scr_act()))
  , msgbox(lv_obj_create(prompt))
  , input(lv_textarea_create(msgbox))
  , kb(lv_keyboard_create(prompt))
{
  lv_obj_move_background(cont);
  
  lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(cont, 0, 0);
  lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);

  // prompt
  lv_obj_set_style_pad_all(prompt, 0, 0);
  lv_obj_set_size(prompt, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(prompt, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
  lv_obj_set_style_bg_opa(prompt, LV_OPA_70, 0);

  lv_textarea_set_one_line(input, true);
  lv_obj_set_width(input, LV_PCT(100));
  
  // lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_flex_flow(msgbox, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_flex_align(msgbox, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(msgbox, 25, 0);
  
  lv_obj_clear_flag(msgbox, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_set_size(msgbox, LV_PCT(60), LV_PCT(40));
  lv_obj_set_style_border_width(msgbox, 2, 0);
  lv_obj_set_style_bg_color(msgbox, lv_color_hex(powerui::COLOR_MAT_GREY_DARK), 0);
  lv_obj_align(msgbox, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t * label = NULL;

  label = lv_label_create(msgbox);
  lv_obj_set_width(label, LV_PCT(100));
  lv_label_set_text(label, "Saving the profile will restart the printer.");

  lv_obj_t *prompt_save_btn = lv_btn_create(msgbox);
  lv_obj_t *prompt_cancel_btn = lv_btn_create(msgbox);

  label = lv_label_create(prompt_save_btn);
  lv_label_set_text(label, "Save");

  label = lv_label_create(prompt_cancel_btn);
  lv_label_set_text(label, "Cancel");
  lv_obj_center(label);

  lv_obj_add_event_cb(prompt_save_btn, &BedMeshPanel::_handle_prompt_save, LV_EVENT_CLICKED, this);

  lv_obj_add_event_cb(prompt_cancel_btn, &BedMeshPanel::_handle_prompt_cancel, LV_EVENT_CLICKED, this);

  lv_obj_add_event_cb(input, &BedMeshPanel::_handle_kb_input, LV_EVENT_ALL, this);
  lv_keyboard_set_textarea(kb, input);

  lv_obj_move_background(prompt);

  // PowerUI layout for the overlay area (736 x 440): heat map on the left, profiles and actions on the right.
  using namespace powerui;
  const lv_color_t fg = lv_color_hex(COLOR_FG);
  const lv_color_t muted = lv_color_hex(COLOR_MUTED);
  lv_obj_set_style_radius(cont, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_color(cont, lv_color_hex(COLOR_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(cont, 0, LV_PART_MAIN);

  lv_obj_t *mesh_card = card(cont, 12, 12, 400, 416);
  lv_obj_set_style_pad_all(mesh_card, 0, 0);
  mesh_title = powerui::label(mesh_card, "Bed mesh", &lv_font_montserrat_16, fg);
  lv_label_set_long_mode(mesh_title, LV_LABEL_LONG_DOT);
  lv_obj_set_size(mesh_title, px(220), px(22));
  lv_obj_set_pos(mesh_title, px(16), px(16));
  range_badge = badge(mesh_card, "", lv_color_hex(COLOR_WARNING));
  lv_obj_align(range_badge, LV_ALIGN_TOP_RIGHT, -px(14), px(12));

  mesh_table = lv_table_create(mesh_card);
  lv_obj_align(mesh_table, LV_ALIGN_TOP_MID, 0, px(50));
  lv_obj_clear_flag(mesh_table, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_text_font(mesh_table, &lv_font_montserrat_14, LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(mesh_table, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(mesh_table, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(mesh_table, 0, LV_PART_ITEMS);
  lv_obj_set_style_border_width(mesh_table, 0, LV_PART_ITEMS);
  lv_obj_set_style_text_color(mesh_table, fg, LV_PART_ITEMS);
  lv_obj_set_style_pad_hor(mesh_table, 0, LV_PART_ITEMS);
  lv_obj_add_event_cb(mesh_table, &BedMeshPanel::_mesh_draw_cb, LV_EVENT_DRAW_PART_BEGIN, this);

  mesh_hint = powerui::label(mesh_card, "No mesh loaded", &lv_font_montserrat_16, muted);
  lv_obj_set_style_text_align(mesh_hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(mesh_hint, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_pos(powerui::label(mesh_card, "Blue = low \u2022 grey = average \u2022 red = high", &lv_font_montserrat_14, muted), px(16), px(346));
  mesh_stats_label = powerui::label(mesh_card, "", &lv_font_montserrat_14, fg);
  lv_obj_set_pos(mesh_stats_label, px(16), px(376));

  lv_obj_t *profile_card = card(cont, 424, 12, 300, 236);
  lv_obj_set_style_pad_all(profile_card, 0, 0);
  lv_obj_set_pos(powerui::label(profile_card, "Profiles", &lv_font_montserrat_16, fg), px(16), px(14));
  profile_list = plain(profile_card);
  lv_obj_set_size(profile_list, px(276), px(130));
  lv_obj_set_pos(profile_list, px(11), px(42));
  lv_obj_add_flag(profile_list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(profile_list, LV_DIR_VER);
  lv_obj_set_flex_flow(profile_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(profile_list, px(6), 0);
  profile_info = powerui::label(profile_card, "", &lv_font_montserrat_14, muted);
  lv_obj_set_pos(profile_info, px(16), px(184));

  calibrate_btn = action_button(cont, &ui_icon_grid, "Calibrate", ActionKind::Primary, 424, 260, 300, 60,
                                &BedMeshPanel::_handle_callback, this);
  lv_obj_t *hint = powerui::label(cont, "Homes all axes, then probes the bed.", &lv_font_montserrat_12, muted);
  lv_obj_align(hint, LV_ALIGN_TOP_MID, px(206), px(327));
  save_btn = action_button(cont, &ui_icon_save, "Save as...", ActionKind::Outline, 424, 356, 144, 72,
                           &BedMeshPanel::_handle_callback, this);
  clear_btn = action_button(cont, &ui_icon_trash, "Clear", ActionKind::Destructive, 580, 356, 144, 72,
                            &BedMeshPanel::_handle_callback, this);

  ws.register_notify_update(this);
  ws.register_method_callback("notify_gcode_response", "BedMeshPanel", [this](json &j) { handle_gcode_response(j); });
}

BedMeshPanel::~BedMeshPanel() {
  if (cont != NULL) {
    lv_obj_del(cont);
    cont = NULL;
  }

  if (prompt != NULL) {
    lv_obj_del(prompt);
    prompt = NULL;
  }
}

void BedMeshPanel::consume(json &j) {
  auto bm = j["/params/0/bed_mesh"_json_pointer];
  if (!bm.is_null()) {
    spdlog::trace("bedmesh panel consume {}",  bm["/profiles"_json_pointer].dump());
    refresh_views_with_lock(bm);
  }
}

void BedMeshPanel::refresh_views_with_lock(json &bm) {
  std::lock_guard<std::mutex> lock(lv_lock); // more grandular?
  refresh_views(bm);
}

// `bm` may carry only the fields that changed: the rest is read from the merged state.
void BedMeshPanel::refresh_views(json &bm) {
  if (bm.is_null()) {
    return;
  }
  const json merged = State::get_instance()->get_data("/printer_state/bed_mesh"_json_pointer);
  auto field = [&bm, &merged](const char *key) -> json {
    if (bm.contains(key) && !bm[key].is_null()) {
      return bm[key];
    }
    return merged.is_object() && merged.contains(key) ? merged[key] : json();
  };

  const json name = field("profile_name");
  active_profile = name.is_string() ? name.get<std::string>() : "";
  const json matrix = field("probed_matrix");
  mesh.clear();
  if (!active_profile.empty() && matrix.is_array()) {
    mesh = matrix.get<std::vector<std::vector<double>>>();
  }
  refresh_mesh();
  refresh_profiles(field("profiles"));
}

void BedMeshPanel::refresh_mesh() {
  const bool loaded = !calibrating && !mesh.empty() && !mesh[0].empty();
  for (lv_obj_t *obj : {mesh_table, range_badge, mesh_stats_label}) {
    if (loaded) {
      lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (!loaded) {
    lv_label_set_text(mesh_title, "Bed mesh");
    std::string hint = calibrating ? "Measuring the bed..." : "No mesh loaded";
    if (calibrating && !probed_points.empty()) {
      hint += total_points > 0 ? fmt::format("\n{} / {}", probed_points.size(), total_points)
                               : fmt::format("\n{} points", probed_points.size());
    }
    lv_label_set_text(mesh_hint, hint.c_str());
    lv_obj_clear_flag(mesh_hint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(save_btn, LV_STATE_DISABLED);
    return;
  }
  lv_obj_add_flag(mesh_hint, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_state(save_btn, LV_STATE_DISABLED);

  double lowest = 1e9, highest = -1e9, sum = 0;
  size_t count = 0;
  for (const auto &row : mesh) {
    for (double value : row) {
      lowest = std::min(lowest, value);
      highest = std::max(highest, value);
      sum += value;
      count++;
    }
  }
  mesh_average = sum / count;
  lv_label_set_text(mesh_title, ("Bed mesh \u2022 " + active_profile).c_str());
  powerui::badge_set(range_badge, fmt::format("Range {:.2f}", highest - lowest).c_str(),
                     lv_color_hex(highest - lowest > 0.3 ? powerui::COLOR_WARNING : powerui::COLOR_ACCENT));
  lv_obj_align(range_badge, LV_ALIGN_TOP_RIGHT, -powerui::px(14), powerui::px(12));
  lv_label_set_text(mesh_stats_label,
                    fmt::format("Min {:.3f}    Avg {:.3f}    Max {:.3f} mm", lowest, mesh_average, highest).c_str());

  const size_t rows = mesh.size(), cols = mesh[0].size();
  const int row_height = std::max(8, (int)(powerui::px(284) / rows));
  const int cell_pad = std::max(1, (row_height - 17) / 2);
  lv_obj_set_style_pad_top(mesh_table, cell_pad, LV_PART_ITEMS | LV_STATE_DEFAULT);
  lv_obj_set_style_pad_bottom(mesh_table, cell_pad, LV_PART_ITEMS | LV_STATE_DEFAULT);
  lv_table_set_col_cnt(mesh_table, cols);
  lv_table_set_row_cnt(mesh_table, rows);
  for (size_t col = 0; col < cols; col++) {
    lv_table_set_col_width(mesh_table, col, std::max(4, (int)(powerui::px(372) / cols)));
  }
  // The first row of the mesh is the front of the bed: it goes at the bottom.
  const bool with_numbers = rows < 6 && cols < 6;
  for (size_t row = 0; row < rows; row++) {
    const auto &values = mesh[rows - 1 - row];
    for (size_t col = 0; col < values.size(); col++) {
      lv_table_set_cell_value(mesh_table, row, col, with_numbers ? fmt::format("{:.2f}", values[col]).c_str() : "");
    }
  }
}

void BedMeshPanel::refresh_profiles(const json &profiles) {
  using namespace powerui;
  lv_obj_clean(profile_list);
  profile_names.clear();
  lv_label_set_text(profile_info, "");
  if (!profiles.is_object() || profiles.empty()) {
    powerui::label(profile_list, "No saved profiles", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED));
    return;
  }

  for (const auto &el : profiles.items()) {
    const bool active = el.key() == active_profile;
    profile_names.push_back(el.key());
    // Row: touching it loads the profile. Children: name, state, delete button.
    lv_obj_t *row = plain(profile_list);
    lv_obj_set_size(row, LV_PCT(100), px(56));
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(row, px(10), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_SECONDARY), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(COLOR_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(active ? COLOR_ACCENT : COLOR_WHITE), 0);
    lv_obj_set_style_border_opa(row, active ? LV_OPA_50 : LV_OPA_10, 0);
    lv_obj_t *name = powerui::label(row, el.key().c_str(), &lv_font_montserrat_16, lv_color_hex(active ? COLOR_ACCENT : COLOR_FG));
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_size(name, px(120), px(20));
    lv_obj_align(name, LV_ALIGN_LEFT_MID, px(14), 0);
    lv_obj_align(powerui::label(row, active ? "loaded" : "load", &lv_font_montserrat_14, lv_color_hex(COLOR_MUTED)),
                 LV_ALIGN_RIGHT_MID, -px(66), 0);
    lv_obj_t *remove = action_button(row, &ui_icon_trash, "", ActionKind::Destructive, 0, 0, 50, 44,
                                     &BedMeshPanel::_handle_profile, this);
    lv_obj_set_style_pad_column(remove, 0, 0);
    lv_obj_align(remove, LV_ALIGN_RIGHT_MID, -px(6), 0);
    lv_obj_add_event_cb(row, &BedMeshPanel::_handle_profile, LV_EVENT_CLICKED, this);

    auto params = el.value().find("mesh_params");
    if (active && params != el.value().end() && params->is_object()) {
      auto number = [&params](const char *key) {
        auto it = params->find(key);
        return it != params->end() && it->is_number() ? (int)std::lround(it->get<double>()) : 0;
      };
      lv_label_set_text(profile_info,
                        fmt::format("{} x {} points \u2022 {}\nX {}-{} \u2022 Y {}-{} mm", number("x_count"), number("y_count"),
                                    params->value("algo", ""), number("min_x"), number("max_x"), number("min_y"),
                                    number("max_y")).c_str());
    }
  }
}

void BedMeshPanel::foreground() {
  auto bm = State::get_instance()->get_data("/printer_state/bed_mesh"_json_pointer);
  spdlog::trace("bm {}", bm.dump());
  refresh_views(bm);
  
  lv_obj_move_foreground(cont);
  powerui::overlay_open("Bed Mesh", [this]() { lv_obj_move_background(cont); });
}

void BedMeshPanel::start_calibration() {
  const json count = State::get_instance()->get_data("/printer_state/configfile/settings/bed_mesh/probe_count"_json_pointer);
  const bool known = count.is_array() && !count.empty() && count.front().is_number() && count.back().is_number();
  total_points = known ? count.front().get<int>() * count.back().get<int>() : 0;
  probed_points.clear();
  calibrating = true;
  lv_obj_add_state(calibrate_btn, LV_STATE_DISABLED);
  refresh_mesh();

  const json cmd = {{ "script", "G28 X Y Z\nBED_MESH_CALIBRATE" }};
  const int sent = ws.send_jsonrpc("printer.gcode.script", cmd, [this](json &j) {
    std::lock_guard<std::mutex> lock(lv_lock);
    if (!calibrating) {
      return;
    }
    end_calibration();
    if (j.contains("error")) {
      powerui::confirm_dialog("Bed mesh failed", "The bed was not measured. Open the Console to see the error.",
                              "OK", powerui::ActionKind::Outline, []() {});
    }
  });
  if (sent < 0) {
    end_calibration();
  }
}

void BedMeshPanel::end_calibration() {
  calibrating = false;
  lv_obj_clear_state(calibrate_btn, LV_STATE_DISABLED);
  refresh_mesh();
}

// Klipper tells every point: "// probe at 1.000,1.000 is z=0.032437". The K1C repeats the line of each point.
void BedMeshPanel::handle_gcode_response(json &j) {
  const json &line = j["/params/0"_json_pointer];
  if (!line.is_string()) {
    return;
  }
  const std::string text = line.get<std::string>();
  const std::string prefix = "// probe at ";
  if (text.rfind(prefix, 0) != 0) {
    return;
  }
  std::lock_guard<std::mutex> lock(lv_lock);
  if (calibrating && probed_points.insert(text.substr(prefix.size(), text.find(" is ") - prefix.size())).second) {
    refresh_mesh();
  }
}

// Klipper queues the commands: a tap while it measures would run later, and another calibration clears the new mesh.
bool BedMeshPanel::blocked_by_calibration() {
  if (calibrating) {
    powerui::confirm_dialog("Measuring the bed", "Wait until the calibration finishes.", "OK",
                            powerui::ActionKind::Outline, []() {});
  }
  return calibrating;
}

void BedMeshPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (blocked_by_calibration()) {
    return;
  }
  if (btn == save_btn) {
    spdlog::trace("mesh save pressed");
    if (KUtils::blocked_by_print("Saving a profile")) {  // it restarts Klipper
      return;
    }
    lv_obj_clear_flag(prompt, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);

    if (active_profile.length() > 0) {
      lv_textarea_set_text(input, active_profile.c_str());
    }
    
    lv_obj_move_foreground(prompt);
    
  } else if (btn == clear_btn) {
    spdlog::trace("mesh clear pressed");
    ws.gcode_script("BED_MESH_CLEAR");
    
  } else if (btn == calibrate_btn) {
    spdlog::trace("mesh calibrate pressed");
    if (KUtils::blocked_by_print("Bed mesh calibration")) {
      return;
    }
    start_calibration();
  }
}

void BedMeshPanel::handle_profile(lv_event_t *e) {
  lv_obj_t *target = lv_event_get_current_target(e);
  const bool is_row = lv_obj_get_parent(target) == profile_list;
  const uint32_t index = lv_obj_get_index(is_row ? target : lv_obj_get_parent(target));
  if (index >= profile_names.size()) {
    return;
  }
  if (blocked_by_calibration()) {
    return;
  }
  const std::string name = profile_names[index];
  if (is_row) {
    if (name != active_profile) {
      ws.gcode_script(fmt::format("BED_MESH_PROFILE LOAD=\"{}\"", name));
    }
    return;
  }
  if (KUtils::blocked_by_print("Deleting a profile")) {  // it restarts Klipper
    return;
  }
  powerui::confirm_dialog("Delete profile?",
                          fmt::format("\"{}\" will be deleted and Klipper will restart. This cannot be undone.", name).c_str(),
                          "Delete", powerui::ActionKind::Destructive, [this, name]() {
    ws.gcode_script(fmt::format("BED_MESH_PROFILE REMOVE=\"{}\"\nSAVE_CONFIG", name));
  });
}

void BedMeshPanel::handle_prompt_save(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_CLICKED) {
    const char *profile_name = lv_textarea_get_text(input);
    if (profile_name == NULL || strlen(profile_name) == 0) {
      return;
    }

    ws.gcode_script(fmt::format("BED_MESH_PROFILE SAVE=\"{}\"\nSAVE_CONFIG", profile_name));

    lv_textarea_set_text(input, "");
    lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
    lv_obj_move_background(prompt);
  }  
}

void BedMeshPanel::handle_prompt_cancel(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_CLICKED) {
    lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
    lv_obj_move_background(prompt);
  }
}


void BedMeshPanel::handle_kb_input(lv_event_t *e)
{
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_READY) {
    const char *profile_name = lv_textarea_get_text(input);
    if (profile_name == NULL || strlen(profile_name) == 0) {
      return;
    }

    ws.gcode_script(fmt::format("BED_MESH_PROFILE SAVE=\"{}\"\nSAVE_CONFIG", profile_name));

    lv_textarea_set_text(input, "");
    lv_obj_add_flag(prompt, LV_OBJ_FLAG_HIDDEN);  
    lv_obj_move_background(prompt);
  }
}

void BedMeshPanel::mesh_draw_cb(lv_event_t * e)
{
  lv_obj_t * obj = lv_event_get_target(e);
  lv_obj_draw_part_dsc_t * dsc = lv_event_get_draw_part_dsc(e);
  if(dsc->part == LV_PART_ITEMS && !mesh.empty()) {
    uint32_t row = dsc->id /  lv_table_get_col_cnt(obj);
    uint32_t col = dsc->id - row * lv_table_get_col_cnt(obj);

    dsc->label_dsc->align = LV_TEXT_ALIGN_CENTER;
    dsc->label_dsc->color = lv_color_hex(powerui::COLOR_FG);
    
    // rows of the mesh is reversed
    int32_t reversed_row_idx = mesh.size() - row - 1;
    if (reversed_row_idx < 0 || col >= mesh[reversed_row_idx].size()) {
      return;
    }
    double offset = mesh[reversed_row_idx][col];
    lv_color_t color = color_gradient(offset - mesh_average);

    dsc->rect_dsc->bg_color = color;
    dsc->rect_dsc->bg_opa = LV_OPA_COVER;
  }
}

static lv_color_t color_gradient(double offset)
{
  const double full_scale = 0.2;  // mm away from the average that reach the full color
  const double t = std::min(1.0, std::abs(offset) / full_scale);
  const lv_color_t neutral = lv_color_hex(powerui::COLOR_NEUTRAL);
  const lv_color_t target = offset > 0 ? lv_color_hex(powerui::COLOR_EXTRUDER) : lv_color_hex(powerui::COLOR_CHAMBER);
  return lv_color_mix(target, neutral, static_cast<uint8_t>(t * 255));
}
