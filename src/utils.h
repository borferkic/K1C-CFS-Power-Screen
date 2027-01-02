#ifndef __K_UTILS_H__
#define __K_UTILS_H__

#include "hv/json.hpp"
#include <vector>
#include <map>
#include <functional>
#include <algorithm>
#include <utility>

using json = nlohmann::json;

class KWebSocketClient;

namespace KUtils {
  bool is_homed();
  bool is_running_local();
  std::string get_root_path(const std::string root_name);

  // path, width
  std::pair<std::string, size_t> get_thumbnail(const std::string &gcode_file, json &j, double scale);

  std::string download_file(const std::string &root,
			    const std::string &fname,
			    const std::string &dest);

  std::vector<std::string> get_interfaces();
  std::string interface_ip(const std::string &interface);
  std::string get_wifi_interface();

  template <typename Out>
  void split(const std::string &s, char delim, Out result);

  std::vector<std::string> split(const std::string &s, char delim);
  std::string get_wifi_network();

  std::string get_obj_name(const std::string &id);

  // Name shown for a G-code or timelapse file: no folder, no extension and none of the material, print time or
  // recording date that the slicer and the timelapse add at the end ("box_b_PLA_22m34s.gcode" -> "box_b").
  std::string clean_file_name(const std::string &path);

  // State of print_stats. An active print is printing or paused.
  bool is_printing();
  bool is_print_active();
  // True (and tells the user with a dialog) when `action` cannot run because a print is active.
  bool blocked_by_print(const char *action);
  // Runs `load`, asking first when the sensor of the toolhead does not detect any filament.
  void load_with_filament(std::function<void()> load);
  // Runs `resume`, asking first when a print is active and the sensor of the toolhead does not detect any filament.
  void resume_with_filament(std::function<void()> resume);
  // Runs `script`, asking to home first when the printer is not homed. `action` is "Load" or "Unload".
  // It does nothing but tell the user while another load or unload is running.
  void run_homed(KWebSocketClient &ws, const std::string &script, const std::string &action);
  // Allows a new load or unload after a lost connection: the answer to the running one never arrives.
  void reset_filament_move();
  // Readable text of a Klipper error. Creality wraps it: {"code":"key852", "msg":"...", "values": []} -> "... (key852)".
  std::string klipper_error_text(const std::string &raw);
  std::string to_title(std::string s);
  std::string eta_string(int64_t s);
  size_t bytes_to_mb(size_t s);

  template<typename T, typename U> void sort_map_values(std::map<T, U> v,
							std::vector<U> &out_vect,
							std::function<bool(U&, U&)> sorter) {
    for (auto &el : v) {
      out_vect.push_back(el.second);
    }

    std::sort(out_vect.begin(), out_vect.end(), sorter);
  };

  std::map<std::string, std::map<std::string, std::string>> parse_macros(json &m);

};

#endif // __K_UTILS_H__
