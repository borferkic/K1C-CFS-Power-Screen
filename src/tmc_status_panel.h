#ifndef __TMC_STATUS_PANEL_H__
#define __TMC_STATUS_PANEL_H__

#include "websocket_client.h"
#include "notify_consumer.h"
#include "lvgl/lvgl.h"

#include <mutex>

// TMC Metrics: one read-only card per motor driver with its current, temperature and state. Klipper reports all of
// it by itself in its "tmc2209 <motor>" objects, and reads each driver that is on once per second.
class TmcStatusPanel : public NotifyConsumer {
 public:
  TmcStatusPanel(KWebSocketClient &ws, std::mutex &lv_lock);
  ~TmcStatusPanel();

  void foreground();
  void init(json &j);
  void consume(json &j);

 private:
  struct Motor {
    const char *object;  // name of the Klipper object
    const char *title;
    double run_current;
    double hold_current;
    json driver;  // flags that are set in the driver; null while the motor is off
    lv_obj_t *badge;
    lv_obj_t *current;
    lv_obj_t *running;
    lv_obj_t *holding;
    lv_obj_t *temperature;
  };

  void build_card(Motor &motor, int x, int y);
  void update(json &status);
  void show(const Motor &motor);

  KWebSocketClient &ws;
  lv_obj_t *cont;
  Motor motors[4];
};

#endif // __TMC_STATUS_PANEL_H__
