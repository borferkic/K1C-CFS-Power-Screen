#include "hv/requests.h"
#include "hv/hurl.h"
#include "utils.h"
#include "config.h"
#include "state.h"
#include "powerui.h"
#include "websocket_client.h"
#include "spdlog/spdlog.h"
#include "wpa_ctrl.h"

#include <atomic>
#include <cmath>
#include <time.h>
#include <sstream>
#include <iomanip>
#include <sys/ioctl.h>
#include <linux/if.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <experimental/filesystem>
#include <regex>

namespace fs = std::experimental::filesystem;

namespace KUtils {

  bool is_homed() {
    auto v = State::get_instance()
      ->get_data("/printer_state/toolhead/homed_axes"_json_pointer);
    if (!v.is_null()) {
      std::string homed_axes = v.template get<std::string>();
      return homed_axes.find("x") != std::string::npos
	&& homed_axes.find("y") != std::string::npos
	&& homed_axes.find("z") != std::string::npos;
    }
    return false;
  }

  bool is_running_local() {
    Config *conf = Config::get_instance();
    std::string df_host = conf->get<std::string>(conf->df() + "moonraker_host");
    return df_host == "localhost" || df_host == "127.0.0.1";
  }

  std::string get_root_path(const std::string root_name) {
    auto roots = State::get_instance()->get_data("/roots"_json_pointer);
    json filtered;
    std::copy_if(roots.begin(), roots.end(),
		 std::back_inserter(filtered), [&root_name](const json& item) {
		   return item.contains("name") && item["name"] == root_name;
		 });

    spdlog::trace("roots {}, filtered {}", roots.dump(), filtered.dump());
    if (!filtered.empty()) {
      return filtered["/0/path"_json_pointer];
    }

    return "";
  }

  std::pair<std::string, size_t> get_thumbnail(const std::string &gcode_file, json &j, double scale) {
    auto &thumbs = j["/result/thumbnails"_json_pointer];
    if (!thumbs.is_null() && !thumbs.empty()) {
      // assume square, look for closest to 300x300
      auto scaled_width = scale * 300;
      spdlog::debug("using thumb at scaled width {}", scaled_width);
      uint32_t closest_index = 0;
      auto width = thumbs.at(0)["width"].is_number()
	? thumbs.at(0)["width"].template get<int>()
	: std::stoi(thumbs.at(0)["width"].template get<std::string>());
      int closest = std::abs(scaled_width - width);
      size_t thumb_width = width;
      for (int i = 0; i < thumbs.size(); i++) {
	width = thumbs.at(i)["width"].is_number()
	  ? thumbs.at(i)["width"].template get<int>()
	  : std::stoi(thumbs.at(i)["width"].template get<std::string>());
	int cur_diff = std::abs(scaled_width - width);
	if (cur_diff < closest) {
	  closest = cur_diff;
	  closest_index = i;
	  thumb_width = width;
	}
      }

      auto &thumb = thumbs.at(closest_index);
      spdlog::debug("using thumb at index {}, {}", closest_index, thumbs.dump());

      // metadata thumbnail paths are relative to the current gcode file directory
      std::string relative_path = thumb["relative_path"].template get<std::string>();
      size_t found = gcode_file.find_last_of("/\\");
      if (found != std::string::npos) {
	relative_path = gcode_file.substr(0, found + 1) + relative_path;
      }

      Config *conf = Config::get_instance();
      std::string df_host = conf->get<std::string>(conf->df() + "moonraker_host");
      std::string fname = relative_path.substr(relative_path.find_last_of("/\\") + 1);
      std::string fullpath = fmt::format("{}/{}", conf->get<std::string>("/thumbnail_path"), fname);
    
      // download thumbnail
      if (is_running_local()) {
	spdlog::debug("running locally, skipping thumbnail downloads");
	auto gcode_root = get_root_path("gcodes");
	fullpath = fmt::format("{}/{}", gcode_root, relative_path);
      } else {
	std::string thumb_url = fmt::format("http://{}:{}/server/files/gcodes/{}",
					    df_host,
					    conf->get<uint32_t>(conf->df() + "moonraker_port"),
					    HUrl::escape(relative_path));


	// threadpool this
	spdlog::debug("thumb url {}", thumb_url);
	auto size = requests::downloadFile(thumb_url.c_str(), fullpath.c_str());
	spdlog::trace("downloaded size {}", size);
      }

      return std::make_pair(fullpath, thumb_width);
    }

    return std::make_pair("", 0);
  }

  std::string download_file(const std::string &root,
			    const std::string &fname,
			    const std::string &dest) {

    auto filename = fs::path(fname).filename();
    auto dest_fullpath = fs::path(dest) / filename;

    spdlog::trace("root {}, fname {}, base filename {}, dest_fp {}", root, fname,
		  filename.string(), dest_fullpath.string());
    Config *conf = Config::get_instance();
    std::string df_host = conf->get<std::string>(conf->df() + "moonraker_host");

    std::string file_url = fmt::format("http://{}:{}/server/files/{}/{}",
					df_host,
					conf->get<uint32_t>(conf->df() + "moonraker_port"),
					root,
					HUrl::escape(fname));
    // threadpool this
    spdlog::debug("file url {}", file_url);
    auto size = requests::downloadFile(file_url.c_str(), dest_fullpath.c_str());
    spdlog::trace("downloaded file size {}", size);

    return dest_fullpath.string();
  }

  std::vector<std::string> get_interfaces() {
    std::vector<std::string> ifaces;
    struct ifaddrs *addrs;
    getifaddrs(&addrs);
    for (struct ifaddrs *addr = addrs; addr != nullptr; addr = addr->ifa_next) {
        if (addr->ifa_addr && addr->ifa_addr->sa_family == AF_PACKET) {
	  ifaces.push_back(addr->ifa_name);
        }
    }

    freeifaddrs(addrs);
    return ifaces;
  }

  std::string interface_ip(const std::string &interface) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);

    struct ifreq ifr{};
    strcpy(ifr.ifr_name, interface.c_str());
    ioctl(fd, SIOCGIFADDR, &ifr);
    close(fd);

    char ip[INET_ADDRSTRLEN];
    strcpy(ip, inet_ntoa(((sockaddr_in *) &ifr.ifr_addr)->sin_addr));
    return ip;
  }

  std::string get_wifi_interface() {
    std::string wpa_socket = Config::get_instance()->get<std::string>("/wpa_supplicant");
    if (fs::is_directory(fs::status(wpa_socket))) {
      for (const auto &e : fs::directory_iterator(wpa_socket)) {
        if (fs::is_socket(e.path()) && e.path().string().find("p2p") == std::string::npos) {
          return e.path().filename().string();
        }
      }
    }

    return "";
  }

  std::string get_wifi_network() {
    const std::string wpa_directory = Config::get_instance()->get<std::string>("/wpa_supplicant");
    if (!fs::is_directory(fs::status(wpa_directory))) {
      return "";
    }

    for (const auto &entry : fs::directory_iterator(wpa_directory)) {
      if (!fs::is_socket(entry.path()) || entry.path().string().find("p2p") != std::string::npos) {
        continue;
      }

      struct wpa_ctrl *control = wpa_ctrl_open(entry.path().c_str());
      if (control == nullptr) {
        continue;
      }

      char response[4096] = {};
      size_t response_length = sizeof(response) - 1;
      const int result = wpa_ctrl_request(control,
                                          "LIST_NETWORKS",
                                          strlen("LIST_NETWORKS"),
                                          response,
                                          &response_length,
                                          nullptr);
      wpa_ctrl_close(control);

      if (result != 0) {
        continue;
      }

      std::istringstream networks(std::string(response, response_length));
      std::string line;
      while (std::getline(networks, line)) {
        const auto parts = split(line, '\t');
        if (parts.size() == 4 && line.find("[CURRENT]") != std::string::npos) {
          return parts[1];
        }
      }
    }

    return "";
  }

  template <typename Out>
  void split(const std::string &s, char delim, Out result) {
    std::istringstream iss(s);
    std::string item;
    while (std::getline(iss, item, delim)) {
        *result++ = item;
    }
  }

  std::vector<std::string> split(const std::string &s, char delim) {
    std::vector<std::string> elems;
    split(s, delim, std::back_inserter(elems));
    return elems;
  }

  std::string get_obj_name(const std::string &id) {
    size_t pos = id.find_last_of(' ');
    return id.substr(pos + 1);
  }

  std::string clean_file_name(const std::string &path) {
    static const std::regex timelapse(R"(^k1_(.+)\.gcode_\d+-\d+-\d+_\d+h\d+$)");
    static const std::regex time_suffix(R"(_(?:\d+h\d+m|\d+m\d+s)$)");
    static const std::regex suffix(
      R"(_(?:[^_]* )?(?:PLA|PETG|PET|ABS|ASA|TPU|PA|PC|PVA|HIPS|PPS|PP)(?:[ +\-\d][^_]*)?(?:_(?:\d+[dhms])+)?$)");
    const size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    for (const char *extension : {".gcode", ".mp4", ".jpg"}) {
      const size_t length = strlen(extension);
      if (name.size() > length && name.compare(name.size() - length, length, extension) == 0) {
        name.erase(name.size() - length);
        break;
      }
    }
    name = std::regex_replace(name, timelapse, "$1");
    const std::string clean = std::regex_replace(std::regex_replace(name, suffix, ""), time_suffix, "");
    return clean.empty() ? name : clean;
  }

  static std::string print_state() {
    const json state = State::get_instance()->get_data("/printer_state/print_stats/state"_json_pointer);
    return state.is_string() ? state.get<std::string>() : "";
  }

  bool is_printing() {
    return print_state() == "printing";
  }

  bool is_print_active() {
    const std::string state = print_state();
    return state == "printing" || state == "paused";
  }

  bool blocked_by_print(const char *action) {
    if (!is_print_active()) {
      return false;
    }
    powerui::confirm_dialog("Printing in progress", fmt::format("{} is not available while printing.", action).c_str(),
                            "OK", powerui::ActionKind::Outline, []() {});
    return true;
  }

  static bool filament_missing() {
    const json sensor = State::get_instance()->get_data("/printer_state/filament_switch_sensor filament_sensor_2"_json_pointer);
    return sensor.is_object() && sensor.value("enabled", false) && !sensor.value("filament_detected", true);
  }

  void load_with_filament(std::function<void()> load) {
    if (!filament_missing()) {
      load();
      return;
    }
    powerui::confirm_dialog("No filament detected", "Insert the filament until it stops at the extruder, then load it.",
                            "Load anyway", powerui::ActionKind::Primary, std::move(load));
  }

  void resume_with_filament(std::function<void()> resume) {
    if (!is_print_active() || !filament_missing()) {
      resume();
      return;
    }
    powerui::confirm_dialog("No filament detected", "The print would continue without filament. Load it in Filament before you resume.",
                            "Resume anyway", powerui::ActionKind::Primary, std::move(resume));
  }

  // True from the moment a load or unload is sent until Moonraker answers that it ended or failed.
  static std::atomic_bool filament_move_running(false);

  static void send_filament_move(KWebSocketClient &ws, const std::string &script) {
    json cmd = {{ "script", script }};
    filament_move_running = true;
    if (ws.send_jsonrpc("printer.gcode.script", cmd, [](json &) { filament_move_running = false; }) < 0) {
      filament_move_running = false;
    }
  }

  void reset_filament_move() {
    filament_move_running = false;
  }

  void run_homed(KWebSocketClient &ws, const std::string &script, const std::string &action) {
    // Klipper queues the scripts: a second tap would repeat the whole load or unload.
    if (filament_move_running) {
      powerui::confirm_dialog("Filament is moving", "Wait until the current load or unload finishes.",
                              "OK", powerui::ActionKind::Outline, []() {});
      return;
    }
    if (is_homed()) {
      send_filament_move(ws, script);
      return;
    }
    powerui::confirm_dialog("Homing required",
                            "The printer is not homed. Remove any part from the bed, then home all axes and continue.",
                            ("Home & " + action).c_str(), powerui::ActionKind::Primary,
                            [&ws, script]() { send_filament_move(ws, "G28\n" + script); });
  }

  std::string klipper_error_text(const std::string &raw) {
    // Not a JSON parser on purpose: the text may have line breaks inside, or come without its end.
    const auto field = [&raw](const std::string &name) {
      const size_t key = raw.find("\"" + name + "\"");
      const size_t colon = key == std::string::npos ? key : raw.find(':', key);
      const size_t start = colon == std::string::npos ? colon : raw.find('"', colon);
      return start == std::string::npos ? start : start + 1;
    };
    const auto trim = [](std::string &s, const char *chars) {
      s.erase(0, std::min(s.find_first_not_of(chars), s.size()));
      s.erase(s.find_last_not_of(chars) + 1);
    };
    std::string text = raw;
    std::string code;
    const size_t msg = field("msg");
    if (raw.find('{') != std::string::npos && msg != std::string::npos) {
      const size_t values = raw.find("\"values\"", msg);
      text = raw.substr(msg, values == std::string::npos ? values : values - msg);
      trim(text, " \n,}");
      if (!text.empty() && text.back() == '"') {
        text.pop_back();
      }
      const size_t start = field("code");
      if (start != std::string::npos) {
        code = raw.substr(start, raw.find('"', start) - start);
      }
    }
    for (const auto &escape : {std::make_pair("\\n", "\n"), std::make_pair("\\\"", "\"")}) {
      for (size_t at = text.find(escape.first); at != std::string::npos; at = text.find(escape.first, at + 1)) {
        text.replace(at, 2, escape.second);
      }
    }
    // Klipper's advice to type RESTART or FIRMWARE_RESTART: the screen has buttons for that.
    text = text.substr(0, text.find("Once the underlying issue"));
    trim(text, " \n");
    return code.empty() ? text : fmt::format("{} ({})", text, code);
  }

  std::string to_title(std::string s) {
    bool last = true;
    for (char& c : s) {
      c = last ? std::toupper(c) : std::tolower(c);
      if (c == '_') {
	c = ' ';
      }

      last = std::isspace(c);
    }
    return s;
  }


  std::string eta_string(int64_t s) {
    time_t seconds (s);
    tm p;
    gmtime_r (&seconds, &p);

    std::ostringstream os;

    if (p.tm_yday > 0)
      os << p.tm_yday << "d ";

    if (p.tm_hour > 0)
      os << p.tm_hour << "h ";

    if (p.tm_min > 0)
      os << p.tm_min << "m ";

    os << p.tm_sec << "s";
    
    return os.str();
  }

  size_t bytes_to_mb(size_t s) {
    return s / 1024 / 1024;
  }

  std::map<std::string, std::map<std::string, std::string>> parse_macros(json &m) {
    std::map<std::string, std::map<std::string, std::string>> macros;

    std::regex param_regex(R"(params\.(\w+)(.*))", std::regex_constants::icase);
    std::regex default_value_regex(R"(\|\s*default\s*\(\s*((["'])(?:\\.|[^\x02])*\2|-?[0-9][^,)]*))",
                                   std::regex_constants::icase);
    for (auto &el : m.items()) {
      std::string key = el.key();
      if (key.rfind("gcode_macro ", 0) == 0) {
        auto &gcode = el.value()["/gcode"_json_pointer];
        if (!gcode.is_null()) {
          auto macro_split = split(el.key(), ' ');
          if (macro_split.size() > 1 && macro_split[1].rfind("_", 0) != 0) {
            std::string macro_name = macro_split[1];

            const auto &gcode_str = gcode.template get<std::string>();
            auto param_begin =
                std::sregex_iterator(gcode_str.begin(), gcode_str.end(), param_regex);
            auto param_end = std::sregex_iterator();

            std::map<std::string, std::string> macro_params;
            for (std::sregex_iterator i = param_begin; i != param_end; ++i) {
              std::smatch match = *i;
              std::string param_name = match.str(1);
              std::string rest = match.str(2);
              std::smatch matches;
              std::string default_value = "";

              spdlog::trace("macro: {}, param; {}, rest: {}", macro_name, param_name, rest);

              if (std::regex_search(rest, matches, default_value_regex)) {
                default_value = matches.str(1);
              }

              macro_params.insert({param_name, default_value});
            }
            macros.insert({macro_name, macro_params});
          }
        }
      }
    }

    return macros;
  }
  }  // namespace KUtils
