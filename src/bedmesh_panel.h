#ifndef __BEDMESH_PANEL_H__
#define __BEDMESH_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "lvgl/lvgl.h"

#include <mutex>
#include <set>
#include <string>
#include <vector>

class BedMeshPanel : public NotifyConsumer {
 public:
  BedMeshPanel(KWebSocketClient &c, std::mutex &l);
  ~BedMeshPanel();

  void consume(json &j);
  void foreground();
  void refresh_views_with_lock(json &);
  void refresh_views(json &);
  void handle_callback(lv_event_t *event);
  void handle_profile(lv_event_t *event);
  void handle_prompt_save(lv_event_t *event);
  void handle_prompt_cancel(lv_event_t *event);
  void handle_kb_input(lv_event_t *e);
  void mesh_draw_cb(lv_event_t *e);
  // Call with the LVGL lock held. Also used after a lost connection: the answer to the calibration never arrives.
  void end_calibration();

  static void _handle_callback(lv_event_t *event) {
    BedMeshPanel *panel = (BedMeshPanel*)event->user_data;
    panel->handle_callback(event);
  };

  static void _handle_profile(lv_event_t *event) {
    BedMeshPanel *panel = (BedMeshPanel*)event->user_data;
    panel->handle_profile(event);
  };
  
  static void _handle_prompt_save(lv_event_t *event) {
    BedMeshPanel *panel = (BedMeshPanel*)event->user_data;
    panel->handle_prompt_save(event);
  };
  
  static void _handle_prompt_cancel(lv_event_t *event) {
    BedMeshPanel *panel = (BedMeshPanel*)event->user_data;
    panel->handle_prompt_cancel(event);
  };

  static void _handle_kb_input(lv_event_t *e) {
    BedMeshPanel *panel = (BedMeshPanel*)e->user_data;
    panel->handle_kb_input(e);
  };

  static void _mesh_draw_cb(lv_event_t *e) {
    BedMeshPanel *panel = (BedMeshPanel*)e->user_data;
    panel->mesh_draw_cb(e);
  };

 private:
  void start_calibration();
  void handle_gcode_response(json &j);
  bool blocked_by_calibration();
  void refresh_mesh();
  void refresh_profiles(const json &profiles);

  KWebSocketClient &ws;
  lv_obj_t *cont;
  lv_obj_t *prompt;
  lv_obj_t *mesh_title;
  lv_obj_t *range_badge;
  lv_obj_t *mesh_table;
  lv_obj_t *mesh_hint;     // shown while no profile is loaded or the bed is being measured
  lv_obj_t *mesh_stats_label;
  lv_obj_t *profile_list;
  lv_obj_t *profile_info;
  lv_obj_t *calibrate_btn;
  lv_obj_t *save_btn;
  lv_obj_t *clear_btn;
  lv_obj_t *msgbox;
  lv_obj_t *input;
  lv_obj_t *kb;
  std::vector<std::string> profile_names;  // one per row of the list
  bool calibrating = false;            // from the tap until Moonraker answers that it ended or failed
  std::set<std::string> probed_points;  // positions measured so far by the running calibration
  int total_points = 0;                // 0 when the configuration does not tell
  double mesh_average = 0;
  std::string active_profile;
  std::vector<std::vector<double>> mesh;
};

#endif // __BEDMESH_PANEL_H__
