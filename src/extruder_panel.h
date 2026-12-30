#ifndef __EXTRUDER_PANEL_H__
#define __EXTRUDER_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include <functional>
#include "selector.h"
#include "button_container.h"
#include "sensor_container.h"
#include "numpad.h"
#include "lvgl/lvgl.h"

#include <ctime>

class ExtruderPanel : public NotifyConsumer {
 public:
  ExtruderPanel(KWebSocketClient &ws, std::mutex &l, Numpad &np);
  ~ExtruderPanel();

  void foreground();
  void consume(json &j);
  void handle_callback(lv_event_t *e);
  void update_clock();
  void set_manual_change_opener(std::function<void()> opener) { manual_change_opener = opener; }

  static void _handle_callback(lv_event_t *event) {
    ExtruderPanel *panel = (ExtruderPanel*)event->user_data;
    panel->handle_callback(event);
  };

  static void _update_clock_cb(lv_timer_t *timer) {
    ExtruderPanel *panel = static_cast<ExtruderPanel *>(timer->user_data);
    panel->update_clock();
  }

 private:
  std::function<void()> manual_change_opener;
  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  lv_obj_t *title_bar;
  lv_obj_t *title_label;
  lv_obj_t *time_label;
  lv_timer_t *clock_timer;
  SensorContainer extruder_temp;
  Selector length_selector;
  Selector speed_selector;
  lv_obj_t *rightside_btns_cont;
  lv_obj_t *leftside_btns_cont;
  ButtonContainer load_btn;
  ButtonContainer unload_btn;
  ButtonContainer cooldown_btn;
  ButtonContainer manual_change_btn;
  ButtonContainer extrude_btn;
  ButtonContainer retract_btn;
  lv_obj_t *material_btns[4];   // PLA, PETG, ABS, Other
  lv_obj_t *target_label;
  lv_obj_t *heat_btn;
  lv_obj_t *status_label;
  lv_obj_t *unload_caption;
  lv_obj_t *extrude_caption;
  lv_obj_t *retract_caption;
  lv_obj_t *extrude_icon;
  Numpad keypad;                // temperature of "Other"
  int selected_temp;
  int nozzle_temp;
  int nozzle_target;
  std::string load_filament_macro;
  std::string unload_filament_macro;
  std::string cooldown_macro;

  void show_manual_filament_change();
  void select_temperature(int temp);
  void pick_temperature(int temp);
  void open_keypad();
  void update_length_captions();
  void update_heat_state();
};

#endif // __EXTRUDER_PANEL_H__
