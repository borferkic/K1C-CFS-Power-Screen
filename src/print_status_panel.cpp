#include "print_status_panel.h"
#include "powerui.h"
#include "finetune_panel.h"
#include "state.h"
#include "utils.h"
#include "config.h"
#include "spdlog/spdlog.h"

#include <algorithm>
#include <cmath>
#include <ctime>


LV_IMG_DECLARE(ui_icon_pause);
LV_IMG_DECLARE(ui_icon_play);
LV_IMG_DECLARE(ui_icon_tune);
LV_IMG_DECLARE(ui_icon_exclude);
LV_IMG_DECLARE(ui_icon_estop);
LV_IMG_DECLARE(ui_icon_reset);
LV_IMG_DECLARE(extruder);
LV_IMG_DECLARE(speed_up_img);
LV_IMG_DECLARE(extrude);
LV_IMG_DECLARE(clock_img);
LV_IMG_DECLARE(hourglass);
LV_IMG_DECLARE(bed);
LV_IMG_DECLARE(home_z);
LV_IMG_DECLARE(fan);
LV_IMG_DECLARE(layers_img);
LV_IMG_DECLARE(sd_img);

LV_IMG_DECLARE(fine_tune_img);
LV_IMG_DECLARE(pause_img);
LV_IMG_DECLARE(resume);
LV_IMG_DECLARE(cancel);
LV_IMG_DECLARE(emergency);

namespace {
constexpr lv_coord_t THUMBNAIL_CONTAINER_SIZE = 245;
constexpr lv_coord_t PREVIEW_AREA_EXTRA_HEIGHT = 5;
// Job card (PowerUI): the thumbnail box is as tall as the card allows, so the name, the status, the percentage and the
// bar sit right above Pause and Cancel. Design pixels, like the rest of that layout.
constexpr int JOB_THUMB_HEIGHT = 212;
constexpr lv_coord_t PROGRESS_WIDTH = 311;
constexpr lv_coord_t PAUSE_CANCEL_BUTTON_WIDTH = 152;
constexpr lv_coord_t PAUSE_CANCEL_SIDE_PAD = 10;
constexpr lv_coord_t PAUSE_CANCEL_GAP = 8;
constexpr lv_coord_t SECONDARY_BUTTON_WIDTH = 141;
constexpr lv_coord_t TUNE_BACK_BUTTON_WIDTH = 131;
constexpr lv_coord_t ACTION_BUTTON_GAP = 12;
constexpr lv_coord_t BUTTON_VERTICAL_PAD = 6;
constexpr lv_coord_t PROGRESS_LABEL_GAP = 2;

lv_color_t system_background_color() {
  return lv_color_hex(powerui::COLOR_BG);
}

void style_detail_item(lv_obj_t *item) {
  lv_obj_set_width(item, LV_PCT(48));
  lv_obj_set_height(item, LV_PCT(18));
}

void style_action_button(lv_obj_t *button, uint32_t border_color, bool show_border) {
  lv_obj_set_style_radius(button, 12, LV_PART_MAIN);
  lv_obj_set_style_clip_corner(button, true, LV_PART_MAIN);
  if (show_border) {
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(border_color), LV_PART_MAIN);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, LV_PART_MAIN);
  }
}
}

double pi() { return std::atan(1)*4; }

namespace {
// "3h 41m 20s" -> "3h 41m": the seconds only add noise once there are hours or minutes.
std::string without_seconds(const std::string &text) {
  const size_t space = text.find_last_of(' ');
  if (space != std::string::npos && !text.empty() && text.back() == 's' && text.find_first_of("hm") != std::string::npos) {
    return text.substr(0, space);
  }
  return text;
}

double number_or(const json &j, const char *key, double fallback) {
  return j.is_object() && j.contains(key) && j[key].is_number() ? j[key].get<double>() : fallback;
}

std::string text_or(const json &j, const char *key, const char *fallback) {
  return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : fallback;
}

// The print refreshes several times per second: only a text that changed is drawn again.
void set_text(lv_obj_t *label, const std::string &text) {
  if (text != lv_label_get_text(label)) {
    lv_label_set_text(label, text.c_str());
  }
}

std::string format_time(std::time_t when, const char *format) {
  char text[24] = {};
  std::strftime(text, sizeof(text), format, std::localtime(&when));
  return text;
}

// "210 / 210°", or "33° / off" when the heater has no target.
std::string heater_text(const json &heater) {
  const int temperature = static_cast<int>(number_or(heater, "temperature", 0));
  const int target = static_cast<int>(number_or(heater, "target", 0));
  return target > 0 ? fmt::format("{} / {}\xC2\xB0", temperature, target) : fmt::format("{}\xC2\xB0 / off", temperature);
}

// "6.4 m • 19 g": the weight is the one of the file, in proportion to the filament that was used.
std::string filament_text(double used_mm, const json &metadata) {
  std::string text = fmt::format("{:.1f} m", used_mm / 1000.0);
  const double total_mm = number_or(metadata, "filament_total", 0);
  const double total_g = number_or(metadata, "filament_weight_total", 0);
  if (total_mm > 0 && total_g > 0) {
    text += fmt::format(" \xE2\x80\xA2 {:.0f} g", total_g * used_mm / total_mm);
  }
  return text;
}
}

PrintStatusPanel::PrintStatusPanel(KWebSocketClient &websocket_client,
				   std::mutex &lock,
				   lv_obj_t *mini_parent)
  : NotifyConsumer(lock)
  , ws(websocket_client)
  , finetune_panel(websocket_client, lock)
  , mini_print_status(mini_parent, &PrintStatusPanel::_handle_callback, this)
  , status_cont(lv_obj_create(lv_scr_act()))
  , title_bar(lv_obj_create(status_cont))
  , title_label(lv_label_create(title_bar))
  , time_label(lv_label_create(title_bar))
  , clock_timer(NULL)
  , buttons_cont(lv_obj_create(status_cont))
  , pause_cancel_group(lv_obj_create(buttons_cont))
  , secondary_buttons_group(lv_obj_create(buttons_cont))
  , finetune_btn(secondary_buttons_group, &fine_tune_img, "Tune", &PrintStatusPanel::_handle_callback, this)
  , pause_btn(pause_cancel_group, &pause_img, "Pause", &PrintStatusPanel::_handle_callback, this)
  , resume_btn(pause_cancel_group, &resume, "Resume", &PrintStatusPanel::_handle_callback, this)
  , cancel_btn(pause_cancel_group, &cancel, "Cancel", &PrintStatusPanel::_handle_callback, this,
	       "Do you want to cancel the print?",
	       [&websocket_client]() {
		 spdlog::debug("cancel print prompt");
		 websocket_client.send_jsonrpc("printer.print.cancel");
	       })
  , emergency_btn(secondary_buttons_group, &emergency, "Emergency Stop", &PrintStatusPanel::_handle_callback, this,
		  "Do you want to emergency stop?",
		  [&websocket_client]() {
		    spdlog::debug("emergency stop pressed");
		    websocket_client.send_jsonrpc("printer.emergency_stop");
		  })
  , pbar_cont(lv_obj_create(status_cont))
  , progress_bar(lv_bar_create(pbar_cont))
  , progress_label(lv_label_create(pbar_cont))
  , status_label(lv_label_create(pbar_cont))
  , thumbnail_cont(lv_obj_create(status_cont))
  , file_cont(lv_obj_create(status_cont))
  , file_icon(lv_img_create(file_cont))
  , file_label(lv_label_create(file_cont))
  , thumbnail(lv_img_create(thumbnail_cont))
  , detail_cont(lv_obj_create(status_cont))
  , extruder_temp(detail_cont, &extruder, 100, "20")
  , bed_temp(detail_cont, &bed, 100, "21")
  , print_speed(detail_cont, &speed_up_img, 100, "0 mm/s")
  , z_offset(detail_cont, &home_z, 100, "0.0 mm")
  , flow_rate(detail_cont, &extrude, 100, "0.0 mm3/s")
  , layers(detail_cont, &layers_img, 100, "...")
  , fan0(detail_cont, &fan, 100, "0%")
  , elapsed(detail_cont, &clock_img, 100, "0s")
  , time_left(detail_cont, &hourglass, 100, "...")
  , estimated_time_s(0)
  , filament_diameter(1.75) // XXX: check config
{
  mini_print_status.set_actions(
    [this]() { ws.send_jsonrpc("printer.print.pause"); },
    [this]() { ws.gcode_script("PS_RESUME_PRINT"); },
    [this]() { confirm_cancel(); });
  mini_print_status.set_speed_action([this](int percent) { ws.gcode_script(fmt::format("M220 S{}", percent)); });

  lv_obj_move_background(status_cont);
  lv_obj_clear_flag(status_cont, LV_OBJ_FLAG_SCROLLABLE);  
  lv_obj_set_size(status_cont, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_pad_all(status_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_color(status_cont, system_background_color(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(status_cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(status_cont, 0, LV_PART_MAIN);

  // Match the Home title bar while keeping this overlay self-contained.
  lv_obj_add_flag(title_bar, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_clear_flag(title_bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(title_bar, LV_PCT(100), 32);
  lv_obj_set_pos(title_bar, 0, 0);
  lv_obj_set_style_pad_all(title_bar, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_color(title_bar, lv_color_hex(powerui::COLOR_CARD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(title_bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(title_bar, 0, LV_PART_MAIN);

  lv_label_set_text(title_label, "PRINT STATUS");
  lv_obj_set_width(title_label, LV_PCT(100));
  lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(title_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_set_style_text_color(title_label, lv_color_hex(powerui::COLOR_WHITE), LV_PART_MAIN);
  lv_obj_set_style_text_font(title_label, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_align(title_label, LV_ALIGN_CENTER, 0, 0);

  lv_obj_set_width(time_label, LV_SIZE_CONTENT);
  lv_obj_set_style_text_color(time_label, lv_color_hex(powerui::COLOR_WHITE), LV_PART_MAIN);
  lv_obj_set_style_text_font(time_label, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_align(time_label, LV_ALIGN_RIGHT_MID, -10, 0);
  update_clock();
  clock_timer = lv_timer_create(&PrintStatusPanel::_update_clock_cb, 1000, this);

  static lv_coord_t grid_main_row_dsc_detail[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
    LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static lv_coord_t grid_main_col_dsc_detail[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(detail_cont, grid_main_col_dsc_detail, grid_main_row_dsc_detail);

  lv_obj_clear_flag(detail_cont, LV_OBJ_FLAG_SCROLLABLE);  
  lv_obj_set_size(detail_cont, LV_PCT(100), LV_PCT(100));
  // Keep 5 px extra in the row shared by the thumbnail and the info.
  lv_obj_set_style_min_height(detail_cont,
                              THUMBNAIL_CONTAINER_SIZE + PREVIEW_AREA_EXTRA_HEIGHT,
                              LV_PART_MAIN);
  lv_obj_set_style_bg_color(detail_cont, system_background_color(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(detail_cont, LV_OPA_COVER, LV_PART_MAIN);
  style_detail_item(extruder_temp.get_container());
  style_detail_item(bed_temp.get_container());
  style_detail_item(print_speed.get_container());
  style_detail_item(z_offset.get_container());
  style_detail_item(flow_rate.get_container());
  style_detail_item(layers.get_container());
  style_detail_item(fan0.get_container());
  style_detail_item(elapsed.get_container());
  style_detail_item(time_left.get_container());

  //detail containter row 1
  lv_obj_set_grid_cell(extruder_temp.get_container(), LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_START, 0, 1);
  lv_obj_set_grid_cell(bed_temp.get_container(), LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_START, 0, 1);  

  //detail containter row 2
  lv_obj_set_grid_cell(print_speed.get_container(), LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_START, 1, 1);
  lv_obj_set_grid_cell(z_offset.get_container(), LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_START, 1, 1);  

  //detail containter row 3
  lv_obj_set_grid_cell(flow_rate.get_container(), LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_START, 2, 1);
  lv_obj_set_grid_cell(layers.get_container(), LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_START, 2, 1);

  //detail containter row 4
  lv_obj_set_grid_cell(elapsed.get_container(), LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_START, 3, 1);
  lv_obj_set_grid_cell(fan0.get_container(), LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_START, 3, 1);

  //detail containter row 5
  lv_obj_set_grid_cell(time_left.get_container(), LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_START, 4, 1);
  // lv_obj_set_grid_cell(fan2.get_container(), LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_START, 4, 1);  
  
  auto hscale = powerui::overlay_height_scale();
  auto progress_height = static_cast<lv_coord_t>(20 * hscale);
  auto status_height = lv_font_get_line_height(&lv_font_montserrat_20);
  auto progress_area_height = progress_height + status_height + PROGRESS_LABEL_GAP;

  static lv_coord_t grid_main_row_dsc[] = {
    32, LV_GRID_FR(1), LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST
  };
  static lv_coord_t grid_main_col_dsc[] = {
    LV_GRID_FR(5), LV_GRID_FR(7), LV_GRID_TEMPLATE_LAST
  };

  lv_obj_set_grid_dsc_array(status_cont, grid_main_col_dsc, grid_main_row_dsc);

  lv_obj_set_size(buttons_cont, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_clear_flag(buttons_cont, LV_OBJ_FLAG_SCROLLABLE);  
  lv_obj_set_style_pad_all(buttons_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_top(buttons_cont, BUTTON_VERTICAL_PAD, LV_PART_MAIN);
  lv_obj_set_style_pad_bottom(buttons_cont, BUTTON_VERTICAL_PAD, LV_PART_MAIN);
  lv_obj_set_style_bg_color(buttons_cont, system_background_color(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(buttons_cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(buttons_cont, 0, LV_PART_MAIN);

  static lv_coord_t action_buttons_row_dsc[] = {LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
  static lv_coord_t action_buttons_col_dsc[] = {LV_GRID_FR(5), LV_GRID_FR(7), LV_GRID_TEMPLATE_LAST};
  lv_obj_set_grid_dsc_array(buttons_cont, action_buttons_col_dsc, action_buttons_row_dsc);

  lv_obj_clear_flag(pause_cancel_group, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(pause_cancel_group, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(pause_cancel_group, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(pause_cancel_group, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(pause_cancel_group, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_left(pause_cancel_group, PAUSE_CANCEL_SIDE_PAD, LV_PART_MAIN);
  lv_obj_set_style_pad_right(pause_cancel_group, PAUSE_CANCEL_SIDE_PAD, LV_PART_MAIN);
  lv_obj_set_style_pad_column(pause_cancel_group, PAUSE_CANCEL_GAP, LV_PART_MAIN);
  lv_obj_set_flex_flow(pause_cancel_group, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pause_cancel_group, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_clear_flag(secondary_buttons_group, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(secondary_buttons_group, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(secondary_buttons_group, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(secondary_buttons_group, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(secondary_buttons_group, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_column(secondary_buttons_group, ACTION_BUTTON_GAP, LV_PART_MAIN);
  lv_obj_set_flex_flow(secondary_buttons_group, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(secondary_buttons_group, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_set_width(finetune_btn.get_container(), TUNE_BACK_BUTTON_WIDTH);
  lv_obj_set_width(pause_btn.get_container(), PAUSE_CANCEL_BUTTON_WIDTH);
  lv_obj_set_width(resume_btn.get_container(), PAUSE_CANCEL_BUTTON_WIDTH);
  lv_obj_set_width(cancel_btn.get_container(), PAUSE_CANCEL_BUTTON_WIDTH);
  lv_obj_set_width(emergency_btn.get_container(), SECONDARY_BUTTON_WIDTH);
  style_action_button(pause_btn.get_container(), powerui::COLOR_ACCENT, true);
  style_action_button(resume_btn.get_container(), powerui::COLOR_ACCENT, true);
  style_action_button(cancel_btn.get_container(), powerui::COLOR_ACCENT, true);
  style_action_button(finetune_btn.get_container(), 0, false);
  style_action_button(emergency_btn.get_container(), powerui::COLOR_DANGER, true);

  lv_obj_clear_flag(file_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(file_cont, 417, 37);
  lv_obj_set_style_border_width(file_cont, 2, LV_PART_MAIN);
  lv_obj_set_style_radius(file_cont, 4, LV_PART_MAIN);
  lv_obj_set_style_pad_all(file_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_left(file_cont, 5, LV_PART_MAIN);
  lv_obj_set_style_pad_right(file_cont, 5, LV_PART_MAIN);

  lv_img_set_src(file_icon, &sd_img);
  lv_img_set_size_mode(file_icon, LV_IMG_SIZE_MODE_REAL);
  lv_img_set_zoom(file_icon, 100);
  lv_obj_set_style_img_recolor(file_icon, lv_color_hex(powerui::COLOR_ACCENT), LV_PART_MAIN);
  lv_obj_set_style_img_recolor_opa(file_icon, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_align(file_icon, LV_ALIGN_LEFT_MID, 5, 0);

  lv_obj_set_width(file_label, LV_PCT(100));
  lv_obj_set_height(file_label, LV_SIZE_CONTENT);
  lv_obj_add_flag(file_cont, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_long_mode(file_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_style_text_align(file_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  lv_obj_set_style_pad_left(file_label, 34, LV_PART_MAIN);
  lv_obj_set_style_pad_right(file_label, 5, LV_PART_MAIN);
  lv_obj_set_style_text_color(file_label, lv_color_hex(powerui::COLOR_WHITE), LV_PART_MAIN);
  lv_obj_set_style_text_font(file_label, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_align(file_label, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_set_width(status_label, PROGRESS_WIDTH);
  lv_obj_set_height(status_label, status_height);
  lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_set_style_text_color(status_label, lv_color_hex(powerui::COLOR_ACCENT), LV_PART_MAIN);
  lv_obj_set_style_text_font(status_label, &lv_font_montserrat_20, LV_PART_MAIN);

  lv_obj_set_style_border_width(thumbnail, 2, LV_PART_MAIN);
  lv_obj_set_style_border_color(thumbnail, lv_color_hex(powerui::COLOR_ACCENT), LV_PART_MAIN);
  lv_obj_set_style_border_opa(thumbnail, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(thumbnail, 12, LV_PART_MAIN);
  lv_obj_set_style_clip_corner(thumbnail, true, LV_PART_MAIN);

  lv_obj_set_style_pad_all(pbar_cont, 0, 0);
  lv_obj_clear_flag(pbar_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(pbar_cont, system_background_color(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(pbar_cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(pbar_cont, 0, LV_PART_MAIN);
  // lv_obj_set_style_border_width(pbar_cont, 2, 0);
  // lv_obj_set_style_border_width(thumbnail_cont, 2, 0);

  lv_obj_set_size(pbar_cont, PROGRESS_WIDTH, progress_area_height);
  lv_obj_set_size(progress_bar, PROGRESS_WIDTH, progress_height);
  lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);
  lv_obj_align(progress_bar, LV_ALIGN_BOTTOM_MID, 0, 0);

  lv_label_set_text(progress_label, "0%");
  lv_obj_set_width(progress_label, PROGRESS_WIDTH);
  lv_obj_set_height(progress_label, progress_height);
  lv_obj_set_style_text_font(progress_label, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_set_style_text_align(progress_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_align(progress_label, LV_ALIGN_BOTTOM_MID, 0, 0);

  lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 0);

  lv_obj_set_flex_flow(thumbnail_cont, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(thumbnail_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_size(thumbnail_cont, THUMBNAIL_CONTAINER_SIZE, THUMBNAIL_CONTAINER_SIZE);
  lv_obj_clear_flag(thumbnail_cont, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(thumbnail_cont, system_background_color(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(thumbnail_cont, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(thumbnail_cont, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(thumbnail_cont, 0, 0);
  lv_obj_set_style_pad_row(thumbnail_cont, 0, 0);

  // row 1
  lv_obj_set_grid_cell(thumbnail_cont, LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_START, 1, 1);
  lv_obj_set_grid_cell(detail_cont, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);

  // row 2
  lv_obj_set_grid_cell(pbar_cont, LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_CENTER, 2, 1);
  lv_obj_set_grid_cell(file_cont, LV_GRID_ALIGN_CENTER, 1, 1, LV_GRID_ALIGN_CENTER, 2, 1);

  // row 3
  lv_obj_set_grid_cell(buttons_cont, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_CENTER, 3, 1);
  lv_obj_set_grid_cell(pause_cancel_group, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
  lv_obj_set_grid_cell(secondary_buttons_group, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
  
  // ---- PowerUI layout: the job card on the left (thumbnail, name, status, progress, Pause and Cancel); on the right
  // Progress (large text), Temperature and cooling next to Motion, and Tune / Exclude objects / Emergency Stop below.
  {
    using namespace powerui;
    lv_obj_add_flag(title_bar, LV_OBJ_FLAG_HIDDEN);  // the main title bar shows "Print Status"
    lv_obj_set_layout(status_cont, 0);                // drop the old grid
    lv_obj_set_layout(detail_cont, 0);
    lv_obj_set_style_bg_color(status_cont, lv_color_hex(powerui::COLOR_BG), LV_PART_MAIN);
    lv_obj_add_flag(detail_cont, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(buttons_cont, LV_OBJ_FLAG_HIDDEN);  // old icon-over-text buttons (kept for their prompts)

    // Left card: 272 x 416.
    lv_obj_t *left = card(status_cont, 12, 12, 272, 416);
    lv_obj_move_to_index(left, 0);
    lv_obj_set_parent(thumbnail_cont, left);
    lv_obj_set_size(thumbnail_cont, px(248), px(JOB_THUMB_HEIGHT));
    lv_obj_set_pos(thumbnail_cont, px(11), px(11));
    lv_obj_set_style_bg_color(thumbnail_cont, lv_color_hex(powerui::COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_radius(thumbnail_cont, px(10), LV_PART_MAIN);
    lv_obj_set_style_border_width(thumbnail_cont, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(thumbnail_cont, lv_color_hex(powerui::COLOR_WHITE), LV_PART_MAIN);
    lv_obj_set_style_border_opa(thumbnail_cont, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(thumbnail, 0, LV_PART_MAIN);

    // File name on its own (the SD card icon overlapped it).
    lv_obj_set_parent(file_cont, left);
    lv_obj_set_size(file_cont, px(248), px(28));
    lv_obj_set_pos(file_cont, px(11), px(11 + JOB_THUMB_HEIGHT + 9));
    lv_obj_set_style_bg_opa(file_cont, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(file_cont, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(file_cont, 0, LV_PART_MAIN);
    lv_obj_add_flag(file_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(file_label, px(248));
    lv_label_set_long_mode(file_label, LV_LABEL_LONG_DOT);
    lv_obj_align(file_label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_text_font(file_label, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(file_label, lv_color_hex(powerui::COLOR_FG), LV_PART_MAIN);

    lv_obj_set_parent(pbar_cont, left);
    lv_obj_set_size(pbar_cont, px(248), px(78));
    lv_obj_set_pos(pbar_cont, px(11), px(11 + JOB_THUMB_HEIGHT + 9 + 28 - 1));
    lv_obj_set_style_bg_opa(pbar_cont, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(pbar_cont, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(pbar_cont, 0, LV_PART_MAIN);
    // Large percentage on the left and the state on its right; while preparing, the state and when it started instead.
    lv_obj_set_width(status_label, LV_SIZE_CONTENT);
    lv_obj_set_width(progress_label, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(progress_label, &lv_font_montserrat_40, LV_PART_MAIN);
    lv_obj_set_height(progress_label, LV_SIZE_CONTENT);
    lv_obj_align(progress_label, LV_ALIGN_TOP_LEFT, 0, px(6));
    started_label = label(pbar_cont, "", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
    lv_obj_align(started_label, LV_ALIGN_TOP_LEFT, 0, px(38));
    lv_obj_set_size(progress_bar, px(248), px(10));
    lv_obj_align(progress_bar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(progress_bar, lv_color_hex(powerui::COLOR_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(progress_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(progress_bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress_bar, lv_color_hex(powerui::COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(progress_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(progress_bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);

    // Pause / Resume (one visible at a time) and Cancel inside the job card.
    act_pause = action_button(left, &ui_icon_pause, "Pause", ActionKind::Outline, 12, 356, 120, 48, &PrintStatusPanel::_handle_action, this);
    act_resume = action_button(left, &ui_icon_play, "Resume", ActionKind::Primary, 12, 356, 120, 48, &PrintStatusPanel::_handle_action, this);
    lv_obj_add_flag(act_resume, LV_OBJ_FLAG_HIDDEN);
    act_cancel = action_button(left, NULL, "Cancel print", ActionKind::Destructive, 140, 356, 120, 48, &PrintStatusPanel::_handle_action, this);
    act_again = action_button(left, &ui_icon_reset, "Print again", ActionKind::Outline, 12, 356, 248, 48, &PrintStatusPanel::_handle_action, this);

    // Right column. Progress, four lines: title; Layer with its value on the same line; the Elapsed and Remaining
    // titles; their values. A four-digit layer count fits on its own line and never meets the times.
    lv_obj_t *progress_card = card(status_cont, 296, 12, 428, 160);
    lv_obj_move_to_index(progress_card, 0);
    progress_title = label(progress_card, "Progress", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
    lv_obj_set_pos(progress_title, px(14), px(10));
    struct Stat { ImageLabel *item; const char *name; };
    Stat stats[3] = {{&layers, "Layer"}, {&elapsed, "Elapsed"}, {&time_left, "Remaining"}};
    const int column = (428 - 28) / 2;
    for (int i = 0; i < 3; ++i) {
      const bool layer_row = (i == 0);
      lv_obj_t *cell = stats[i].item->get_container();
      lv_obj_set_parent(cell, progress_card);
      lv_obj_set_size(cell, layer_row ? px(400) : px(i == 1 ? column - 6 : column + 8), layer_row ? px(28) : px(62));
      lv_obj_set_pos(cell, layer_row ? px(14) : px(14 + (i - 1) * column), layer_row ? px(40) : px(88));
      lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_border_width(cell, 0, LV_PART_MAIN);
      lv_obj_set_style_pad_all(cell, 0, LV_PART_MAIN);
      lv_obj_t *cell_icon = lv_obj_get_child(cell, 0);
      if (cell_icon != NULL) {
        lv_img_set_zoom(cell_icon, 80);
        lv_obj_align(cell_icon, LV_ALIGN_TOP_LEFT, 0, layer_row ? px(2) : 0);
      }
      lv_obj_t *cell_name = label(cell, stats[i].name, &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
      lv_obj_align(cell_name, LV_ALIGN_TOP_LEFT, px(28), layer_row ? px(6) : px(2));
      if (i == 1) {
        elapsed_name = cell_name;
      } else if (i == 2) {
        remaining_name = cell_name;
        end_label = label(cell, "", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
      }
      lv_obj_t *cell_value = lv_obj_get_child(cell, 1);
      if (cell_value != NULL) {
        lv_label_set_long_mode(cell_value, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_text_color(cell_value, lv_color_hex(powerui::COLOR_FG), LV_PART_MAIN);
        if (layer_row) {
          lv_obj_set_width(cell_value, px(280));
          lv_obj_set_style_text_font(cell_value, &lv_font_montserrat_24, LV_PART_MAIN);
          lv_obj_align(cell_value, LV_ALIGN_TOP_LEFT, px(96), px(1));
        } else {
          lv_obj_set_width(cell_value, LV_SIZE_CONTENT);
          lv_obj_set_style_text_font(cell_value, &lv_font_montserrat_24, LV_PART_MAIN);
          lv_obj_align(cell_value, LV_ALIGN_TOP_LEFT, 0, px(26));
        }
      }
    }

    // Temperatures and fans | Motion: two list cards side by side.
    struct Row { ImageLabel *item; const char *name; };
    struct Category { int x; Row rows[3]; };
    Category categories[2] = {
      {296, {{&extruder_temp, "Nozzle"}, {&bed_temp, "Bed"}, {&fan0, "Fans %"}}},
      {514, {{&print_speed, "Speed"}, {&flow_rate, "Flow"}, {&z_offset, "Z offset"}}},
    };
    const int list_top = 12 + 160 + 12;
    const int list_height = 160;
    const int list_width = (428 - 8) / 2;
    const int row_step = 48;
    for (const auto &category : categories) {
      lv_obj_t *category_card = card(status_cont, category.x, list_top, list_width, list_height);
      lv_obj_move_to_index(category_card, 0);
      motion_card = category_card;  // the last one
      for (int i = 0; i < 3; ++i) {
        lv_obj_t *row = category.rows[i].item->get_container();
        lv_obj_set_parent(row, category_card);
        lv_obj_set_size(row, px(list_width - 28), px(row_step));
        lv_obj_set_pos(row, px(14), px(7 + i * row_step));
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
        lv_obj_t *row_icon = lv_obj_get_child(row, 0);
        if (row_icon != NULL) {
          lv_img_set_zoom(row_icon, 80);
          lv_obj_align(row_icon, LV_ALIGN_LEFT_MID, 0, 0);
        }
        lv_obj_t *value = lv_obj_get_child(row, 1);
        if (value != NULL) {
          lv_obj_set_style_text_font(value, &lv_font_montserrat_16, LV_PART_MAIN);
          lv_obj_set_style_text_color(value, lv_color_hex(powerui::COLOR_FG), LV_PART_MAIN);
        }
        lv_obj_t *name = label(row, category.rows[i].name, &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED));
        lv_obj_align(name, LV_ALIGN_LEFT_MID, px(30), 0);
      }
    }

    lv_obj_set_style_text_font(lv_obj_get_child(fan0.get_container(), 1), &lv_font_montserrat_14, LV_PART_MAIN);  // three values

    // Finished print: this card replaces Motion.
    summary_card = card(status_cont, 514, list_top, list_width, list_height);
    lv_obj_set_pos(label(summary_card, "Filament used", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED)), px(14), px(16));
    filament_value = label(summary_card, "", &lv_font_montserrat_18, lv_color_hex(powerui::COLOR_FG));
    lv_obj_set_pos(filament_value, px(14), px(37));
    lv_obj_set_pos(label(summary_card, "Z offset in use", &lv_font_montserrat_14, lv_color_hex(powerui::COLOR_MUTED)), px(14), px(85));
    z_used_value = label(summary_card, "", &lv_font_montserrat_18, lv_color_hex(powerui::COLOR_FG));
    lv_obj_set_pos(z_used_value, px(14), px(106));

    // Bottom actions of the right column (apply_layout() gives Tune the width that Objects leaves).
    act_tune = action_button(status_cont, &ui_icon_tune, "Tune", ActionKind::Outline, 296, 356, 264, 72, &PrintStatusPanel::_handle_action, this);
    act_exclude = action_button(status_cont, &ui_icon_exclude, "Objects", ActionKind::Outline, 434, 356, 126, 72, &PrintStatusPanel::_handle_action, this);
    act_estop = action_button(status_cont, &ui_icon_estop, "E-Stop", ActionKind::Destructive, 572, 356, 152, 72, &PrintStatusPanel::_handle_action, this);
    act_done = action_button(status_cont, NULL, LV_SYMBOL_OK "  Done", ActionKind::Primary, 296, 356, 428, 72, &PrintStatusPanel::_handle_action, this);
    apply_layout(false, false);
  }

  ws.register_method_callback("notify_history_changed", "PrintStatusPanel", [this](json &d) {
    auto job = d["/params/0/job"_json_pointer];
    handle_last_job(job);
  });

  ws.register_notify_update(this);
}

PrintStatusPanel::~PrintStatusPanel() {
  if (clock_timer != NULL) {
    lv_timer_del(clock_timer);
    clock_timer = NULL;
  }

  if (status_cont != NULL) {
    lv_obj_del(status_cont);
    status_cont = NULL;
  }

  ws.unregister_notify_update(this);
}

void PrintStatusPanel::foreground() {
  // populate();
  lv_obj_move_foreground(status_cont);
  powerui::overlay_open("Print Status", [this]() {
    lv_obj_move_background(status_cont);
  });
}

void PrintStatusPanel::background() {
  lv_obj_move_background(status_cont);
}

void PrintStatusPanel::set_back_home_callback(const std::function<void()> &callback) {
  back_home_callback = callback;
}

void PrintStatusPanel::reset() {
  lv_bar_set_value(progress_bar, 0, LV_ANIM_OFF);
  lv_label_set_text(progress_label, "0%");
  print_speed.update_label("0 mm/s");
  flow_rate.update_label("0.0 mm3/s");
  elapsed.update_label("0s");
  time_left.update_label("...");
  estimated_time_s = 0;
  lv_label_set_text(file_label, "No active print");
  lv_obj_add_flag(file_cont, LV_OBJ_FLAG_HIDDEN);
  update_status_label("ready");

  auto v = State::get_instance()
    ->get_data("/printer_state/configfile/config/extruder/filament_diameter"_json_pointer);
  filament_diameter = v.is_null() ? 1.750 : std::stod(v.template get<std::string>());

  // free src
  lv_img_set_src(thumbnail, NULL);
  // hack to color in empty space.
  ((lv_img_t*)thumbnail)->src_type = LV_IMG_SRC_SYMBOL;

  mini_print_status.reset();
}

void PrintStatusPanel::init(json &fans) {
  fan_speeds.clear();
  for (auto &f : fans.items()) {
    fan_speeds.insert({f.key(), 0});
  }
  request_last_job();

  reset();
  populate();
  json &pstat_state = State::get_instance()
    ->get_data("/printer_state/print_stats/state"_json_pointer);
  if (!pstat_state.is_null()) {
    auto pstatus = pstat_state.template get<std::string>();
    if (pstatus != "printing" && pstatus != "paused") {
      mini_print_status.hide();
    }
    mini_print_status.update_status(pstatus);
  } else {
    update_status_label("ready");
    mini_print_status.hide();
  }
  
}

void PrintStatusPanel::populate() {
  State* s = State::get_instance();
  json& printfile = s->get_data("/printer_state/print_stats/filename"_json_pointer);
  if (!printfile.is_null()) {
    const std::string fname = printfile.template get<std::string>();
    if (fname.length() > 0) {
      job_file = fname;
      const std::string display_name = KUtils::clean_file_name(fname);
      lv_label_set_text(file_label, display_name.c_str());
      mini_print_status.update_name(display_name);
      lv_obj_clear_flag(file_cont, LV_OBJ_FLAG_HIDDEN);

      json fname_input = {{"filename", fname }};
      ws.send_jsonrpc("server.files.metadata", fname_input,
		      [fname, this](json &d) { this->handle_metadata(fname, d); });

      mini_print_status.show();
    }
  }

  auto& pstate = s->get_data("/printer_state/print_stats/state"_json_pointer);
  if (!pstate.is_null() && pstate.template get<std::string>() == "paused") {
    lv_obj_clear_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    update_pause_resume(true);
  } else {
    lv_obj_add_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
    update_pause_resume(false);
  }

  update_temperatures();
  update_fans();
  refresh_job();

  auto v = s->get_data(
      "/printer_state/gcode_move/homing_origin/2"_json_pointer);
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.3f} mm", v.template get<double>()).c_str());
  }

  v = s->get_data("/printer_state/gcode_move/speed_factor"_json_pointer);
  if (!v.is_null()) {
    mini_print_status.update_speed(static_cast<int>(std::lround(v.template get<double>() * 100)));
  }

  json &print_info = s->get_data("/printer_state/print_stats/info"_json_pointer);
  update_layers(print_info);
}

void PrintStatusPanel::handle_metadata(const std::string &gcode_file, json &j) {
  auto eta = j["/result/estimated_time"_json_pointer];
  if (!eta.is_null()) {
    estimated_time_s = static_cast<uint32_t>(eta.template get<float>());
    spdlog::trace("updated eta {}", estimated_time_s);
  }

  {
    std::lock_guard<std::mutex> lock(lv_lock);
    current_file = j["/result"_json_pointer];
    refresh_job();
  }

  auto material = j["/result/filament_type"_json_pointer];
  if (material.is_string()) {
    std::lock_guard<std::mutex> lock(lv_lock);
    mini_print_status.update_material(material.template get<std::string>());
  }

  auto width_scale = powerui::overlay_width_scale();
  auto thumb_detail = KUtils::get_thumbnail(gcode_file, j, width_scale);
  std::string fullpath = thumb_detail.first;
  if (fullpath.length() > 0) {
    spdlog::trace("thumb path: {}", fullpath);
    std::lock_guard<std::mutex> lock(lv_lock);
    const std::string img_path = "A:" + fullpath;

    // The image fits the thumbnail box of the job card (its smaller side, less the border) instead of being cropped.
    const lv_coord_t preview_size = powerui::px(JOB_THUMB_HEIGHT) - 2;
    uint32_t normalized_thumb_scale = ((double)preview_size / (double)thumb_detail.second) * 256;
    lv_img_set_src(thumbnail, img_path.c_str());
    lv_img_set_zoom(thumbnail, normalized_thumb_scale);
  }
}


void PrintStatusPanel::consume(json &j) {
  std::lock_guard<std::mutex> lock(lv_lock);

  auto printfile = j["/params/0/print_stats/filename"_json_pointer];
  if (!printfile.is_null()) {
    // filename change indicates a start of a print
    reset();
    populate();
    foreground(); // auto move to front when print is detected
  }

  auto& pstate = j["/params/0/print_stats/state"_json_pointer];
  if (!pstate.is_null()) {
    auto print_status = pstate.template get<std::string>();
    if (print_status != "printing" && print_status != "paused") {
      mini_print_status.hide();
    } else {
      mini_print_status.show();
    }

    mini_print_status.update_status(print_status);
  }

  const json &changes = j["/params/0"_json_pointer];
  if (changes.contains("extruder") || changes.contains("heater_bed")) {
    update_temperatures();
  }
  update_fans();
  if (changes.contains("print_stats") || changes.contains("virtual_sdcard")) {
    refresh_job();
  }

  // speed
  auto speed = j["/params/0/motion_report/live_velocity"_json_pointer];
  if (!speed.is_null()) {
    int s = static_cast<int>(speed.template get<double>());
    print_speed.update_label((std::to_string(s) + " mm/s").c_str());
  }
  
  // zoffset
  auto v = j["/params/0/gcode_move/homing_origin/2"_json_pointer];
  if (!v.is_null()) {
    z_offset.update_label(fmt::format("{:.3f} mm", v.template get<double>()).c_str());
  }

  v = j["/params/0/gcode_move/speed_factor"_json_pointer];
  if (!v.is_null()) {
    mini_print_status.update_speed(static_cast<int>(std::lround(v.template get<double>() * 100)));
  }

  v = j["/params/0/motion_report/live_extruder_velocity"_json_pointer];
  if (!v.is_null()) {
    double flow = pi() / 4 * std::pow(filament_diameter, 2) * v.template get<double>();
    flow_rate.update_label(fmt::format("{:.1f} mm3/s", flow > 0.0 ? flow : 0.0).c_str());
  }

  v = j["/params/0/pause_resume/is_paused"_json_pointer];
  if (!v.is_null()) {
    bool is_paused = v.template get<bool>();
    if (is_paused) {
      resume_btn.enable();
      lv_obj_clear_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
      
      pause_btn.disable();
      lv_obj_add_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
      update_pause_resume(true);

    } else {
      pause_btn.enable();
      lv_obj_clear_flag(pause_btn.get_container(), LV_OBJ_FLAG_HIDDEN);      

      resume_btn.disable();
      lv_obj_add_flag(resume_btn.get_container(), LV_OBJ_FLAG_HIDDEN);
      update_pause_resume(false);
    }
  }

  // layers
  v = j["/params/0/print_stats/info"_json_pointer];
  update_layers(v);
}

void PrintStatusPanel::update_pause_resume(bool paused) {
  if (act_pause == NULL || act_resume == NULL) {
    return;
  }
  lv_obj_clear_state(act_pause, LV_STATE_DISABLED);
  lv_obj_clear_state(act_resume, LV_STATE_DISABLED);
  if (!job_active) {
    lv_obj_add_flag(act_pause, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(act_resume, LV_OBJ_FLAG_HIDDEN);
  } else if (paused) {
    lv_obj_add_flag(act_pause, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(act_resume, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_clear_flag(act_pause, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(act_resume, LV_OBJ_FLAG_HIDDEN);
  }
}

void PrintStatusPanel::set_exclude_count(size_t count) {
  has_objects = count >= 2;
  refresh_job();
}

// Job card, Progress card and buttons of a running print, or of a finished one (nothing left to pause, cancel or stop).
void PrintStatusPanel::apply_layout(bool preparing, bool complete) {
  const int key = (job_active ? 1 : 0) | (has_objects ? 2 : 0) | (job_file.empty() ? 0 : 4) | (preparing ? 8 : 0) |
                  (complete ? 16 : 0);
  if (key == layout_key) {
    return;
  }
  layout_key = key;

  auto show = [](lv_obj_t *obj, bool visible) {
    if (visible) {
      lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
  };
  const json paused = State::get_instance()->get_data("/printer_state/pause_resume/is_paused"_json_pointer);
  update_pause_resume(paused.is_boolean() && paused.get<bool>());
  show(act_cancel, job_active);
  show(act_tune, job_active);
  show(act_estop, job_active);
  show(act_exclude, job_active && has_objects);
  lv_obj_set_width(act_tune, powerui::px(has_objects ? 126 : 264));
  show(motion_card, job_active);
  show(summary_card, !job_active);
  show(act_done, !job_active);
  show(act_again, !job_active && !job_file.empty());

  show(progress_label, !preparing);
  show(started_label, preparing);
  lv_obj_set_style_text_font(status_label, preparing ? &lv_font_montserrat_20 : &lv_font_montserrat_14, LV_PART_MAIN);
  if (preparing) {
    lv_obj_align(status_label, LV_ALIGN_TOP_LEFT, 0, powerui::px(10));
  } else {
    lv_obj_align(status_label, LV_ALIGN_TOP_RIGHT, 0, powerui::px(27));
  }

  lv_label_set_text(progress_title, job_active ? "Progress" : "Summary");
  lv_label_set_text(elapsed_name, job_active ? "Elapsed" : "Print time");
  lv_label_set_text(remaining_name, job_active ? "Remaining" : (complete ? "Finished" : "Stopped"));
  lv_obj_set_style_text_color(lv_obj_get_child(time_left.get_container(), 1),
                              lv_color_hex(preparing || !(job_active || complete) ? powerui::COLOR_FG : powerui::COLOR_ACCENT),
                              LV_PART_MAIN);
}

void PrintStatusPanel::refresh_job() {
  State *s = State::get_instance();
  const json stats = s->get_data("/printer_state/print_stats"_json_pointer);
  const std::string state = text_or(stats, "state", "ready");
  const uint32_t passed = static_cast<uint32_t>(number_or(stats, "print_duration", 0));

  const bool was_active = job_active;
  job_active = state == "printing" || state == "paused";
  if (was_active && !job_active) {
    finished_at = std::time(nullptr);
  }
  const bool complete = state == "complete";
  // print_duration only starts to count with the first extrusion: until then the printer heats, homes and cleans.
  const bool preparing = state == "printing" && passed == 0;
  apply_layout(preparing, complete);
  update_status_label(preparing ? "preparing" : state);

  // The percentage follows the time, like the remaining time; without an estimate, the position in the file.
  int percent = 0;
  if (complete) {
    percent = 100;
  } else if (estimated_time_s > 0) {
    percent = static_cast<int>(std::min<uint64_t>(99, static_cast<uint64_t>(passed) * 100 / estimated_time_s));
  } else {
    percent = static_cast<int>(number_or(s->get_data("/printer_state/virtual_sdcard"_json_pointer), "progress", 0) * 100);
  }
  if (lv_bar_get_value(progress_bar) != percent) {
    lv_bar_set_value(progress_bar, percent, LV_ANIM_OFF);
  }
  set_text(progress_label, fmt::format("{}%", percent));
  mini_print_status.update_progress(percent);

  elapsed.update_label(without_seconds(KUtils::eta_string(passed)).c_str());
  mini_print_status.update_elapsed(passed);

  std::string time_text = "...";
  std::string end_text;
  if (!job_active) {
    time_text = finished_at > 0 ? format_time(finished_at, "%H:%M") : "--:--";
    end_text = finished_at > 0 ? format_time(finished_at, "%b %d") : "";
  } else if (estimated_time_s > passed) {
    const uint32_t remaining = estimated_time_s - passed;
    time_text = without_seconds(KUtils::eta_string(remaining));
    mini_print_status.update_eta(remaining);
    if (preparing) {
      end_text = "after preparing";
    } else if (state == "printing") {
      end_text = "ends " + format_time(std::time(nullptr) + remaining, "%H:%M");
    }
  } else {
    mini_print_status.update_eta_unknown();
  }
  lv_obj_t *time_value = lv_obj_get_child(time_left.get_container(), 1);
  const bool moved = time_text != lv_label_get_text(time_value) || end_text != lv_label_get_text(end_label);
  if (moved) {
    time_left.update_label(time_text.c_str());
    lv_label_set_text(end_label, end_text.c_str());
    lv_obj_align_to(end_label, time_value, LV_ALIGN_OUT_RIGHT_MID, powerui::px(8), 0);
  }

  if (preparing) {
    const uint32_t since = static_cast<uint32_t>(number_or(stats, "total_duration", 0));
    set_text(started_label, "Started " + KUtils::eta_string(since) + " ago");
  }

  set_text(filament_value, filament_text(number_or(stats, "filament_used", 0), current_file));
  // The offset of the print: a finished one keeps the last value it had.
  const json origin = s->get_data("/printer_state/gcode_move/homing_origin/2"_json_pointer);
  if (origin.is_number() && (job_active || *lv_label_get_text(z_used_value) == '\0')) {
    set_text(z_used_value, fmt::format("{:.3f} mm", origin.get<double>()));
  }
}

void PrintStatusPanel::update_temperatures() {
  State *s = State::get_instance();
  extruder_temp.update_label(heater_text(s->get_data("/printer_state/extruder"_json_pointer)).c_str());
  bed_temp.update_label(heater_text(s->get_data("/printer_state/heater_bed"_json_pointer)).c_str());
}

// Percentages of every fan, separated by dots: "100 • 0 • 91".
void PrintStatusPanel::update_fans() {
  std::string text;
  for (auto &f : fan_speeds) {
    const json &fan_state = State::get_instance()->get_data(json::json_pointer("/printer_state/" + f.first));
    f.second = static_cast<int>(std::lround(number_or(fan_state, "speed", number_or(fan_state, "value", 0)) * 100));
    text += (text.empty() ? "" : " \xE2\x80\xA2 ") + std::to_string(f.second);
  }
  fan0.update_label(text.c_str());
}

void PrintStatusPanel::request_last_job() {
  ws.send_jsonrpc("server.history.list", json{{"limit", 1}, {"order", "desc"}}, [this](json &d) {
    auto job = d["/result/jobs/0"_json_pointer];
    handle_last_job(job);
  });
}

// Last job of Moonraker's history: when it ended, and the "Last print" of the Home card.
void PrintStatusPanel::handle_last_job(json &job) {
  const std::string status = text_or(job, "status", "in_progress");
  if (status == "in_progress") {
    return;
  }
  const std::string file = text_or(job, "filename", "");
  const json metadata = job.contains("metadata") ? job["metadata"] : json::object();
  MiniPrintStatus::LastPrint last;
  last.name = KUtils::clean_file_name(file);
  last.completed = status == "completed";
  last.when = format_time(static_cast<std::time_t>(number_or(job, "end_time", 0)), "%b %d %H:%M");
  last.duration = without_seconds(KUtils::eta_string(static_cast<int64_t>(number_or(job, "print_duration", 0))));
  last.filament = filament_text(number_or(job, "filament_used", 0), metadata);
  const size_t weight = last.filament.rfind("\xA2 ");
  if (weight != std::string::npos) {
    last.filament.erase(0, weight + 2);  // only the grams fit there
  }
  const int layer_count = static_cast<int>(number_or(metadata, "layer_count", 0));
  last.layers = layer_count > 0 ? std::to_string(layer_count) : "-";
  json wrapped = {{"result", metadata}};
  const auto thumb = KUtils::get_thumbnail(file, wrapped, powerui::overlay_width_scale());
  last.thumbnail = thumb.first;
  last.thumbnail_width = static_cast<int>(thumb.second);

  std::lock_guard<std::mutex> lock(lv_lock);
  mini_print_status.set_last_print(last);
  if (!job_active && file == job_file) {
    finished_at = static_cast<std::time_t>(number_or(job, "end_time", 0));
    refresh_job();
  }
}

// The same setting the ButtonContainer prompts use: ask before cancelling or stopping.
bool PrintStatusPanel::prompt_enabled() {
  auto prompt = Config::get_instance()->get_json("/prompt_emergency_stop");
  return !prompt.is_null() && prompt.template get<bool>();
}

void PrintStatusPanel::confirm_cancel() {
  std::string message = "The print stops and cannot be resumed.";
  const char *name = file_label != NULL ? lv_label_get_text(file_label) : NULL;
  if (name != NULL && *name != '\0') {
    message = std::string(name) + "\n" + message;
  }
  powerui::confirm_dialog("Cancel the print?", message.c_str(), "Cancel print", powerui::ActionKind::Destructive,
                          [this]() {
                            spdlog::debug("cancel print confirmed");
                            ws.send_jsonrpc("printer.print.cancel");
                          },
                          "Keep printing");
}

void PrintStatusPanel::handle_action(lv_event_t *event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
    return;
  }
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == act_done) {
    if (back_home_callback) {
      back_home_callback();
    }
  } else if (btn == act_again) {
    if (print_again_action) {
      print_again_action(job_file);
    }
  } else if (btn == act_pause) {
    ws.send_jsonrpc("printer.print.pause");
    lv_obj_add_state(act_pause, LV_STATE_DISABLED);
  } else if (btn == act_resume) {
    ws.gcode_script("PS_RESUME_PRINT");
    lv_obj_add_state(act_resume, LV_STATE_DISABLED);
  } else if (btn == act_cancel) {
    if (prompt_enabled()) {
      confirm_cancel();
    } else {
      ws.send_jsonrpc("printer.print.cancel");
    }
  } else if (btn == act_tune) {
    finetune_panel.foreground();
  } else if (btn == act_exclude) {
    if (exclude_action) {
      exclude_action();
    }
  } else if (btn == act_estop) {
    if (prompt_enabled()) {
      emergency_btn.handle_prompt();
    } else {
      ws.send_jsonrpc("printer.emergency_stop");
    }
  }
}

void PrintStatusPanel::handle_callback(lv_event_t *event) {
  lv_obj_t *btn = lv_event_get_current_target(event);
  if (btn == emergency_btn.get_container()) {
    ws.send_jsonrpc("printer.emergency_stop");
  } else if (btn == pause_btn.get_container()) {
    ws.send_jsonrpc("printer.print.pause");
    pause_btn.disable();

  } else if (btn == resume_btn.get_container()) {
    ws.gcode_script("PS_RESUME_PRINT");
    resume_btn.disable();
  } else if (btn == cancel_btn.get_container()) {
    ws.send_jsonrpc("printer.print.cancel");
  } else if (btn == finetune_btn.get_container()) {
    finetune_panel.foreground();
  } else if (btn == mini_print_status.get_container()) {
    foreground();
  }
}

void PrintStatusPanel::update_status_label(const std::string &status) {
  if (status == shown_status) {
    return;
  }
  shown_status = status;
  const char *text = "READY";
  lv_color_t color = lv_color_hex(powerui::COLOR_WHITE);

  if (status == "preparing") {
    text = "PREPARING";
    color = lv_color_hex(powerui::COLOR_WARNING);
  } else if (status == "printing") {
    text = "PRINTING";
    color = lv_color_hex(powerui::COLOR_ACCENT);
  } else if (status == "paused") {
    text = "PAUSED";
    color = lv_color_hex(powerui::COLOR_MAT_ORANGE);
  } else if (status == "complete") {
    text = "COMPLETE";
    color = lv_color_hex(powerui::COLOR_ACCENT);
  } else if (status == "cancelled") {
    text = "CANCELLED";
    color = lv_color_hex(powerui::COLOR_MAT_RED);
  } else if (status == "error") {
    text = "ERROR";
    color = lv_color_hex(powerui::COLOR_MAT_RED);
  }

  lv_label_set_text(status_label, text);
  lv_obj_set_style_text_color(status_label, color, LV_PART_MAIN);
}

void PrintStatusPanel::update_clock() {
  const std::time_t now = std::time(nullptr);
  const std::tm local_time = *std::localtime(&now);
  char time_text[6] = {};
  std::strftime(time_text, sizeof(time_text), "%H:%M", &local_time);
  lv_label_set_text(time_label, time_text);
}

void PrintStatusPanel::update_layers(json &info) {
  const int total = max_layer(info);
  // A finished print is at its last layer, wherever the nozzle is now.
  const json state = State::get_instance()->get_data("/printer_state/print_stats/state"_json_pointer);
  const int layer = state == "complete" ? total : current_layer(info);
  layers.update_label(fmt::format("{} / {}", layer, total).c_str());
  mini_print_status.update_layer(layer, total);
}

int PrintStatusPanel::max_layer(json &info) {
  if (!info.is_null()) {
    auto v = info["/total_layer"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    }
  }

  if (!current_file.is_null()) {
    auto v = current_file["/layer_count"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    } else {
      auto first_layer_height = current_file["/first_layer_height"_json_pointer];
      auto layer_height = current_file["/layer_height"_json_pointer];
      auto object_height = current_file["/object_height"_json_pointer];

      if (!first_layer_height.is_null() && !layer_height.is_null() && !object_height.is_null()) {
        auto layer = static_cast<int>(std::ceil((object_height.template get<double>() - first_layer_height.template get<double>()) / layer_height.template get<double>() + 1));
        return layer > 0 ? layer : 0;
      }
    }
  }
  return 0;
}

int PrintStatusPanel::current_layer(json &info) {
  if (!info.is_null()) {
    auto v = info["/current_layer"_json_pointer];
    if (!v.is_null()) {
      return v.template get<int>();
    }
  }

  if (!current_file.is_null()) {
    State *s = State::get_instance();
    auto pd = s->get_data("/printer_state/print_stats/print_duration"_json_pointer);
    auto zpos = s->get_data("/printer_state/gcode_move/gcode_position/2"_json_pointer);

    auto first_layer_height = current_file["/first_layer_height"_json_pointer];
    auto layer_height = current_file["/layer_height"_json_pointer];

    if (!pd.is_null()
        && pd.template get<int>() > 0
        && !zpos.is_null()
        && !first_layer_height.is_null()
        && !layer_height.is_null()) {
      auto layer = static_cast<int>(std::ceil((zpos.template get<double>() - first_layer_height.template get<double>()) / layer_height.template get<double>() + 1));
      auto total = max_layer(info);
      if (layer > total) {
        return total;
      }

      if (layer > 0) {
        return layer;
      }
    }
  }

  return 0;
}

FineTunePanel &PrintStatusPanel::get_finetune_panel() {
  return finetune_panel;
}
