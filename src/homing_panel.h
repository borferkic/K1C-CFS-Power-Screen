#ifndef __HOMING_PANEL_H__
#define __HOMING_PANEL_H__

#include "lvgl/lvgl.h"
#include "button_container.h"
#include "websocket_client.h"
#include "selector.h"
#include "notify_consumer.h"

#include <mutex>
#include <string>
#include <ctime>

class HomingPanel : public NotifyConsumer {
 public:
  HomingPanel(KWebSocketClient &ws, std::mutex &);
  ~HomingPanel();

  void consume(json &data);
  lv_obj_t * get_container();
  void foreground();
  void handle_callback(lv_event_t *event);
  void handle_selector_cb(lv_event_t *event);
  
  static void _handle_callback(lv_event_t *event) {
    HomingPanel *panel = (HomingPanel*)event->user_data;
    panel->handle_callback(event);
  };

  static void _handle_selector_cb(lv_event_t *event) {
    HomingPanel *panel = (HomingPanel*)event->user_data;
    panel->handle_selector_cb(event);
  };

 private:
  KWebSocketClient &ws;
  lv_obj_t *homing_cont;
  lv_obj_t *title_bar;
  lv_obj_t *title_label;
  lv_obj_t *time_label;
  lv_timer_t *clock_timer;
  lv_obj_t *motion_cont;
  lv_obj_t *motion_top_cont;
  lv_obj_t *motion_bottom_cont;
  lv_obj_t *safety_cont;
  ButtonContainer home_all_btn;
  ButtonContainer y_up_btn;
  ButtonContainer z_down_btn;
  ButtonContainer home_z_btn;
  ButtonContainer x_down_btn;
  ButtonContainer y_down_btn;
  ButtonContainer x_up_btn;
  ButtonContainer z_up_btn;
  ButtonContainer emergency_btn;
  ButtonContainer motoroff_btn;
  Selector distance_selector;
  lv_obj_t *map;                // bed map: a touch sends the nozzle there
  lv_obj_t *map_hint;
  lv_obj_t *nozzle_dot;
  lv_obj_t *center_btn;
  lv_obj_t *front_btn;
  lv_obj_t *position_title;
  lv_obj_t *position_labels[3];
  double position[3];
  std::string homed_axes;
  std::string print_state;

  void update_clock();
  void read_state(const json &status);
  void refresh();
  bool map_ready();
  void move_to(double x, double y);

  static void _update_clock_cb(lv_timer_t *timer) {
    HomingPanel *panel = static_cast<HomingPanel *>(timer->user_data);
    panel->update_clock();
  }
};

#endif // __HOMING_PANEL_H__
