#ifndef __INIT_PANEL_H__
#define __INIT_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "main_panel.h"
#include "bedmesh_panel.h"
#include "print_status_panel.h"

#include <mutex>

class InitPanel {
 public:
  InitPanel(MainPanel &mp, BedMeshPanel &bmp, std::mutex &l);
  ~InitPanel();

  // Call once, before connecting: errors of the commands and Klipper shutdowns.
  void watch_klipper(KWebSocketClient &ws);
  void connected(KWebSocketClient &ws);
  void disconnected(KWebSocketClient &ws);
  void set_message(const char *message);

  void handle_error_button(lv_event_t *event);

 private:
  void build_error_card();
  void ask_klipper_state();
  void show_klipper_state(const json &info);
  void check_unfinished_print();
  void ask_unfinished_print();

  KWebSocketClient *ws = NULL;
  bool asking_unfinished = false;  // the question stays on the screen when Klipper restarts
  lv_obj_t *error_card = NULL;  // "Klipper stopped": why, and the buttons to restart it
  lv_obj_t *error_text = NULL;
  lv_obj_t *close_btn = NULL;
  lv_obj_t *restart_btn = NULL;
  lv_obj_t *firmware_btn = NULL;
  lv_obj_t *cont;
  lv_obj_t *spinner;
  lv_obj_t *label;
  MainPanel &main_panel;
  BedMeshPanel &bedmesh_panel;
  std::mutex &lv_lock;
};

#endif // __INIT_PANEL_H__
