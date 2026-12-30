#ifndef __PRINT_STATUS_PANEL_H__
#define __PRINT_STATUS_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "button_container.h"
#include "image_label.h"
#include "finetune_panel.h"
#include "mini_print_status.h"
#include "lvgl/lvgl.h"

#include <mutex>
#include <ctime>
#include <functional>
#include <ctime>
#include <functional>
#include <map>
#include <string>

class PrintStatusPanel : public NotifyConsumer {
 public:
  /* PrintStatusPanel(KWebSocketClient &ws, std::mutex &lock, json &j); */
  PrintStatusPanel(KWebSocketClient &ws, std::mutex &lock, lv_obj_t *mini_parent);
  ~PrintStatusPanel();

  void init(json &fans);
  void reset();
  void populate();
  void foreground();
  void background();
  // "Done" of a finished print: leaves this screen and shows Home.
  void set_back_home_callback(const std::function<void()> &callback);
  // "Print again" of a finished print: receives the path of the file.
  void set_print_again_action(std::function<void(const std::string &)> action) { print_again_action = action; }

  void handle_metadata(const std::string &gcode_file, json &j);
  void handle_callback(lv_event_t *event);
  void handle_action(lv_event_t *event);
  // "Objects" button: shown only when the print has two or more labeled objects.
  void set_exclude_action(std::function<void()> action) { exclude_action = action; }
  void set_exclude_count(size_t count);
  void update_status_label(const std::string &status);
  void update_clock();
  
  static void _handle_action(lv_event_t *event) {
    PrintStatusPanel *panel = (PrintStatusPanel*)event->user_data;
    panel->handle_action(event);
  }

  static void _handle_callback(lv_event_t *event) {
    PrintStatusPanel *panel = (PrintStatusPanel*)event->user_data;
    panel->handle_callback(event);
  };

  static void _update_clock_cb(lv_timer_t *timer) {
    PrintStatusPanel *panel = static_cast<PrintStatusPanel *>(timer->user_data);
    panel->update_clock();
  }

  void consume(json &j);
  void update_layers(json &info);
  int max_layer(json &info);
  int current_layer(json &info);

  FineTunePanel &get_finetune_panel();
  MiniPrintStatus &get_mini_print_status() { return mini_print_status; }

 private:
  KWebSocketClient &ws;
  FineTunePanel finetune_panel;
  MiniPrintStatus mini_print_status;

  // PowerUI action buttons (line icon and text on one line). The ButtonContainers below stay hidden: they keep the
  // confirmation prompts and the state the rest of the code already uses.
  lv_obj_t *act_pause = NULL;
  lv_obj_t *act_resume = NULL;
  lv_obj_t *act_cancel = NULL;
  lv_obj_t *act_tune = NULL;
  lv_obj_t *act_exclude = NULL;
  lv_obj_t *act_estop = NULL;
  // Finished print.
  lv_obj_t *act_again = NULL;
  lv_obj_t *act_done = NULL;
  lv_obj_t *motion_card = NULL;
  lv_obj_t *summary_card = NULL;
  lv_obj_t *filament_value = NULL;
  lv_obj_t *z_used_value = NULL;
  lv_obj_t *progress_title = NULL;
  lv_obj_t *elapsed_name = NULL;
  lv_obj_t *remaining_name = NULL;
  lv_obj_t *end_label = NULL;      // next to the remaining time: "ends 00:14"
  lv_obj_t *started_label = NULL;  // while preparing: "Started 2m 10s ago"
  std::function<void()> exclude_action;
  std::function<void(const std::string &)> print_again_action;
  std::string job_file;       // path of the file being printed, or of the last one printed
  bool job_active = false;    // printing or paused
  bool has_objects = false;   // two or more labeled objects
  int layout_key = -1;        // what apply_layout() drew last
  std::time_t finished_at = 0;
  std::string shown_status;
  // Reads the print from the shared state and updates the progress, the times and the layout. Needs lv_lock.
  void refresh_job();
  void apply_layout(bool preparing, bool complete);
  void update_temperatures();
  void update_fans();
  void request_last_job();
  void handle_last_job(json &job);
  void update_pause_resume(bool paused);
  bool prompt_enabled();
  // Asks "Cancel the print?" with the PowerUI confirmation card; the print is cancelled only if it is confirmed.
  void confirm_cancel();
  lv_obj_t *status_cont;
  lv_obj_t *title_bar;
  lv_obj_t *title_label;
  lv_obj_t *time_label;
  lv_timer_t *clock_timer;
  lv_obj_t *buttons_cont;
  lv_obj_t *pause_cancel_group;
  lv_obj_t *secondary_buttons_group;
  ButtonContainer finetune_btn;
  ButtonContainer pause_btn;
  ButtonContainer resume_btn;
  ButtonContainer cancel_btn;
  ButtonContainer emergency_btn;
  lv_obj_t *pbar_cont;
  lv_obj_t *progress_bar;
  lv_obj_t *progress_label;
  lv_obj_t *status_label;
  lv_obj_t *thumbnail_cont;
  lv_obj_t *file_cont;
  lv_obj_t *file_icon;
  lv_obj_t *file_label;
  lv_obj_t *thumbnail;
  lv_obj_t *detail_cont;
  std::function<void()> back_home_callback;

  ImageLabel extruder_temp;
  ImageLabel bed_temp;
  ImageLabel print_speed;
  ImageLabel z_offset;
  ImageLabel flow_rate;
  ImageLabel layers;
  ImageLabel fan0;
  ImageLabel elapsed;
  /* ImageLabel fan1; */
  ImageLabel time_left;
  /* ImageLabel fan2; */

  uint32_t estimated_time_s;

  double filament_diameter;
  json current_file;

  std::map<std::string, int> fan_speeds;
};

#endif // __PRINT_STATUS_PANEL_H__
