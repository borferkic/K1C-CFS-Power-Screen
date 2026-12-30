#ifndef __EXCLUDE_OBJECT_PANEL_H__
#define __EXCLUDE_OBJECT_PANEL_H__

#include <mutex>

#include "lvgl/lvgl.h"
#include "notify_consumer.h"
#include "websocket_client.h"

#include <functional>
#include <mutex>
#include <string>
#include <vector>

// Exclude Object screen (PowerUI): the objects of the print on the left (with an Exclude button each) and a map of the
// bed on the right. It is fed by Klipper's `exclude_object` module (objects, excluded_objects, current_object) and
// excludes an object with EXCLUDE_OBJECT NAME=<name>. It opens from the Home print card.
class ExcludeObjectPanel : public NotifyConsumer {
 public:
  ExcludeObjectPanel(KWebSocketClient &ws, std::mutex &lock);
  ~ExcludeObjectPanel();

  void foreground();
  void consume(json &j);  // notify_status_update

  // Both are called with the LVGL lock held: the number of labeled objects every time it changes, and whether there is
  // something to exclude (two or more objects: excluding the only one would print nothing).
  void set_count_callback(std::function<void(size_t)> callback) { count_cb = callback; }
  void set_availability_callback(std::function<void(bool)> callback);

  void handle_event(lv_event_t *event);
  static void _handle_event(lv_event_t *event) {
    static_cast<ExcludeObjectPanel *>(event->user_data)->handle_event(event);
  }

 private:
  struct Object {
    std::string name;
    std::vector<std::pair<double, double>> outline;  // on the bed, mm
    bool excluded = false;
  };

  KWebSocketClient &ws;
  lv_obj_t *cont;
  lv_obj_t *list;
  lv_obj_t *map;
  lv_obj_t *empty;
  lv_obj_t *confirm;
  lv_obj_t *confirm_title;
  lv_obj_t *confirm_cancel;
  lv_obj_t *confirm_ok;
  lv_timer_t *sync_timer;
  std::string last_signature;
  bool last_available = false;
  size_t last_count = 0;
  std::vector<lv_obj_t *> exclude_buttons;
  std::vector<std::vector<lv_point_t>> map_lines;  // points of the lines drawn on the map (LVGL does not copy them)

  std::vector<Object> objects;
  std::string current_object;
  double bed_min_x = 0, bed_min_y = 0, bed_max_x = 220, bed_max_y = 220;
  int pending = -1;  // object waiting for the confirmation
  std::function<void(bool)> availability_cb;
  std::function<void(size_t)> count_cb;

  void merge(const json &status);
  void sync_from_state();   // reads the full state (also loads a print that was already running)
  void update_availability();
  std::string signature() const;
  static void _sync_cb(lv_timer_t *timer) { static_cast<ExcludeObjectPanel *>(timer->user_data)->sync_from_state(); }
  void load_bed_size();
  void rebuild();
  void ask(int index);
  void do_exclude();
  size_t remaining_objects() const;  // not excluded yet
  static std::string display_name(const std::string &name);
};

#endif  // __EXCLUDE_OBJECT_PANEL_H__
