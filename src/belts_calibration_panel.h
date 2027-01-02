#ifndef __BELTS_CALIBRATION_PANEL_H__
#define __BELTS_CALIBRATION_PANEL_H__

#include "websocket_client.h"
#include "button_container.h"
#include "lvgl/lvgl.h"

#include <ctime>
#include <mutex>
#include <string>
#include <vector>

class BeltsCalibrationPanel {
 public:
  BeltsCalibrationPanel(KWebSocketClient &c, std::mutex &l);
  ~BeltsCalibrationPanel();

  void foreground();
  void handle_callback(lv_event_t *event);
  void handle_image_clicked(lv_event_t *event);
  void handle_macro_response(json &j);
  void handle_update_slider(lv_event_t *event);
  // Call with the LVGL lock held. Also used after a lost connection: the answer never arrives.
  void end_test();

  static void _handle_callback(lv_event_t *event) {
    BeltsCalibrationPanel *panel = (BeltsCalibrationPanel*)event->user_data;
    panel->handle_callback(event);
  };
  
  static void _handle_image_clicked(lv_event_t *event) {
    BeltsCalibrationPanel *panel = (BeltsCalibrationPanel*)event->user_data;
    panel->handle_image_clicked(event);
  };

  static void _handle_update_slider(lv_event_t *event) {
    BeltsCalibrationPanel *panel = (BeltsCalibrationPanel*)event->user_data;
    panel->handle_update_slider(event);
  };

 private:
  KWebSocketClient &ws;
  std::mutex &lv_lock;
  lv_obj_t *cont;
  lv_obj_t *graph_cont;
  lv_obj_t *graph;
  lv_obj_t *spinner;
  lv_obj_t *excite_control;
  lv_obj_t *excite_slider;
  lv_obj_t *excite_label;
  lv_obj_t *excite_minus;
  lv_obj_t *excite_plus;
  lv_obj_t *excite_dd;
  lv_obj_t *graph_hint;     // placeholder while there is no graph
  lv_obj_t *calibrate_btn;
  lv_obj_t *excite_btn;
  lv_obj_t *stop_btn;
  ButtonContainer emergency_btn;  // hidden: keeps the "Do you want to emergency stop?" confirmation
  bool image_fullsized;
  lv_obj_t *running_btn = NULL;  // button of the running test (Shake Belts or Excite), NULL when idle
  time_t old_graph_time = 0;     // date of the graph before the test: the same date after it means it failed

  void start_test(lv_obj_t *btn, const std::string &script);
  void fail_test();
  void fit_graph();
  void show_frequency();
  void emergency_stop();

  static std::vector<std::string> axes;

};

#endif // __BELTS_CALIBRATION_PANEL_H__
