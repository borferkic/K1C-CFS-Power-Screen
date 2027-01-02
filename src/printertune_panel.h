#ifndef __PRINTERTUNE_PANEL_H__
#define __PRINTERTUNE_PANEL_H__

#include "finetune_panel.h"
#include "limits_panel.h"
#include "bedmesh_panel.h"
#include "inputshaper_panel.h"
#include "belts_calibration_panel.h"
#include "tmc_tune_panel.h"
#include "tmc_status_panel.h"
#include "power_panel.h"
#include "pid_tune_panel.h"
#include "square_button.h"
#include "lvgl/lvgl.h"

#include <functional>
#include <mutex>
class PrinterTunePanel {
 public:
  PrinterTunePanel(KWebSocketClient &c, std::mutex &l, lv_obj_t *parent, FineTunePanel &);
  ~PrinterTunePanel();

  lv_obj_t *get_container();
  BedMeshPanel &get_bedmesh_panel();
  PowerPanel &get_power_panel();
  void init(json &j);
  // After a lost connection, with the LVGL lock held: the answers to the running calibrations never arrive.
  void end_calibrations();
  // Receives the machine.device_power.devices response (websocket thread).
  void set_power_devices(json &j);
  void handle_callback(lv_event_t *event);
  void set_console_callback(std::function<void()> callback) { console_callback = callback; }

  static void _handle_callback(lv_event_t *event) {
    PrinterTunePanel *panel = (PrinterTunePanel*)event->user_data;
    panel->handle_callback(event);
  };

 private:
  KWebSocketClient &ws;
  lv_obj_t *cont;
  std::mutex &lv_lock;
  bool tmc_tune_available;
  bool tmc_status_available;
  bool power_devices_available;
  // How "Nozzle Clean" runs: 0 = not available, 1 = BOX_NOZZLE_CLEAN (CFS), 2 = Power Script brush macro.
  int nozzle_clean_mode;
  BedMeshPanel bedmesh_panel;
  FineTunePanel &finetune_panel;
  LimitsPanel limits_panel;
  InputShaperPanel inputshaper_panel;
  BeltsCalibrationPanel belts_calibration_panel;
  TmcTunePanel tmc_tune_panel;
  TmcStatusPanel tmc_status_panel;
  PowerPanel power_panel;
  PidTunePanel pid_tune_panel;
  SquareButton bedmesh_btn;
  SquareButton finetune_btn;
  SquareButton inputshaper_btn;
  SquareButton belts_calibration_btn;
  SquareButton limits_btn;
  SquareButton tmc_tune_btn;
  SquareButton tmc_status_btn;
  SquareButton power_devices_btn;
  SquareButton console_btn;
  SquareButton pid_tune_btn;
  SquareButton nozzle_clean_btn;
  std::function<void()> console_callback;

  lv_obj_t *group_labels[3];
  // Three groups by use (print quality, calibrate, advanced), only with the buttons the printer supports.
  void relayout();
  void clean_nozzle();
  
};

#endif // __PRINTERTUNE_PANEL_H__
