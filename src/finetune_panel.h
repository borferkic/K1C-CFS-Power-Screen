#ifndef __FINETINE_PANEL_H__
#define __FINETINE_PANEL_H__

#include "lvgl/lvgl.h"
#include "websocket_client.h"
#include "notify_consumer.h"

#include <mutex>

// Z offset, pressure advance, speed and flow: one row each, with its own step.
class FineTunePanel : public NotifyConsumer {
 public:
  FineTunePanel(KWebSocketClient &, std::mutex &);
  ~FineTunePanel();
  void foreground();
  void consume(json &j);

 private:
  enum Metric { Z_OFFSET, PRESSURE_ADVANCE, SPEED, FLOW, METRICS };
  struct Row {
    lv_obj_t *value;
    lv_obj_t *steps;
    lv_obj_t *down;
    lv_obj_t *up;
    lv_obj_t *reset;
  };

  void show_values(const json &status);
  void handle_button(lv_event_t *event);
  void adjust(int metric, double step);
  void reset(int metric);

  KWebSocketClient &ws;
  lv_obj_t *panel_cont;
  Row rows[METRICS];
};

#endif  // __FINETINE_PANEL_H__
