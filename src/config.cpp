#include "config.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <fstream>
#include <utility>
#include <experimental/filesystem>

namespace fs = std::experimental::filesystem;

Config *Config::instance{NULL};

Config::Config() {
}

Config *Config::get_instance() {
  if (instance == NULL) {
    instance = new Config();
  }
  return instance;
}

void Config::init(std::string config_path, const std::string thumbdir) {
  path = config_path;
  struct stat buffer;
  json fans_conf = {
    {
      {"id", "output_pin fan0"},
      {"display_name", "Toolhead Fan"}
    },
    {
      {"id", "output_pin fan1"},
      {"display_name", "Back Fan"}
    },
    {
      {"id", "output_pin fan2"},
      {"display_name", "Side Fan"}
    }
  };

  json sensors_conf = {
    {
      {"id", "extruder"},
      {"display_name", "Extruder"},
      {"controllable", true},
      {"color", "red"}
    },
    {
      {"id", "heater_bed"},
      {"display_name", "Bed"},
      {"controllable", true},
      {"color", "purple"}
    },
    {
      {"id", "temperature_sensor chamber_temp"},
      {"display_name", "Chamber"},
      {"controllable", false},
      {"color", "blue"}
    }
  };

  json cooldown_conf = {{ "cooldown", "SET_HEATER_TEMPERATURE HEATER=extruder TARGET=0\nSET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=0"}};
  json default_macros_conf = {
    {"load_filament", "_PS_LOAD_MATERIAL"},
    {"unload_filament", "_PS_QUIT_MATERIAL"}
  };

  bool loaded = false;
  if (stat(config_path.c_str(), &buffer) == 0) {
    std::ifstream in(config_path);
    data = json::parse(in, nullptr, false);
    loaded = data.is_object();
    if (!loaded) {
      // Empty or cut by a power loss: keep it aside and start with the default settings.
      spdlog::error("{} is not readable, using the default settings", config_path);
      std::rename(config_path.c_str(), (config_path + ".bad").c_str());
    }
  }
  if (!loaded) {
    data = {
#ifdef SIMULATOR
        {"log_path", "/tmp/powerscreen-linux.log"},
        {"thumbnail_path", "/tmp/powerscreen-thumbnails"},
        {"wpa_supplicant", "/tmp/powerscreen-wpa"},
#else
        {"log_path", "/usr/data/printer_data/logs/powerscreen.log"},
        {"thumbnail_path", thumbdir},
        {"wpa_supplicant", "/var/run/wpa_supplicant"},
#endif
        {"display_sleep_sec", -1}
        , {"default_printer", "k1"},
        {"printers", {{"k1", {
                                 {"moonraker_api_key", false},
                                 {"moonraker_host", "127.0.0.1"},
                                 {"moonraker_port", 7125},
                                 {"monitored_sensors", sensors_conf},
                                 {"fans", fans_conf},
                                 {"default_macros", default_macros_conf},
                             }}}
        }
    };
  }

  data["config_path"] = config_path;

  auto df_name = data["/default_printer"_json_pointer];
  if (!df_name.is_null()) {
    default_printer = "/printers/" + df_name.template get<std::string>() + "/";

    auto &monitored_sensors = data[json::json_pointer(df() + "monitored_sensors")];
    if (monitored_sensors.is_null()) {
      data[json::json_pointer(df() + "monitored_sensors")] = sensors_conf;
    }

    auto &fans = data[json::json_pointer(df() + "fans")];
    if (fans.is_null()) {
      data[json::json_pointer(df() + "fans")] = fans_conf;
    }

    auto &default_macros = data[json::json_pointer(df() + "default_macros")];
    if (default_macros.is_null()) {
      default_macros_conf.merge_patch(cooldown_conf);
      data[json::json_pointer(df() + "default_macros")] = default_macros_conf;
    } else {
      if (!default_macros.contains("cooldown")) {
        default_macros.merge_patch(cooldown_conf);
      }

      // Macro names saved by versions that still used the POWERSCREEN_ prefix.
      static const std::pair<const char *, const char *> renamed_macros[] = {
        {"_POWERSCREEN_LOAD_MATERIAL", "_PS_LOAD_MATERIAL"},
        {"_POWERSCREEN_QUIT_MATERIAL", "_PS_QUIT_MATERIAL"},
      };
      for (const char *key : {"load_filament", "unload_filament"}) {
        if (default_macros.contains(key) && default_macros[key].is_string()) {
          for (const auto &renamed : renamed_macros) {
            if (default_macros[key] == renamed.first) {
              default_macros[key] = renamed.second;
            }
          }
        }
      }
    }

    auto &powerscreen_init = data["/powerscreen_init_script"_json_pointer];
    if (powerscreen_init.is_null()) {
      data["/powerscreen_init_script"_json_pointer] = "/etc/init.d/S99powerscreen";
    }

    auto &ll = data[json::json_pointer(df() + "log_level")];
    // "debug" used to be the default and wrote to the flash memory all the time: move it to "info" once. Choosing
    // "debug" in System afterwards is kept.
    if (ll.is_null() || (ll == "debug" && !data.contains("log_level_info_default"))) {
      ll = "info";
    }
    data["log_level_info_default"] = true;
  }
  auto &rotate = data["/display_rotate"_json_pointer];
  if (rotate.is_null()) {
#ifdef POWERSCREEN_ROTATE
    data["/display_rotate"_json_pointer] = 3; // LV_DISP_ROT_270
#else
    data["/display_rotate"_json_pointer] = 0; // LV_DISP_ROT_0
#endif
  }

  auto &touch_calibrated = data["/touch_calibrated"_json_pointer];
  if (touch_calibrated.is_null()) {
#ifdef EVDEV_CALIBRATE
    data["/touch_calibrated"_json_pointer] = true; // EVDEV_CALIBRATE
#else
    data["/touch_calibrated"_json_pointer] = false; // EVDEV_CALIBRATE
#endif
  }

  auto &estop = data["/prompt_emergency_stop"_json_pointer];
  if (estop.is_null()) {
    data["/prompt_emergency_stop"_json_pointer] = true;
  }

  auto &display_sleep = data["/display_sleep_sec"_json_pointer];
  if (display_sleep.is_null()) {
    data["/display_sleep_sec"_json_pointer] = -1;
  }

  // The selectable themes were removed: PowerUI has fixed colors.
  data.erase("theme");
  
  save();
}

std::string& Config::df() {
  return default_printer;
}

std::string Config::get_thumbnail_path() {
  return get<std::string>("/thumbnail_path");
}

std::string Config::get_wifi_interface() {
  return fs::path(get<std::string>("/wpa_supplicant"))
    .filename()
    .string();
}

std::string Config::get_path() {
    return path;
}

json &Config::get_json(const std::string &json_path) {
  return data[json::json_pointer(json_path)];
}

void Config::save() {
  write_file(path, data.dump(2) + "\n");
}

bool Config::write_file(const std::string &file_path, const std::string &content) {
  const std::string tmp_path = file_path + ".tmp";
  const int fd = open(tmp_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) {
    spdlog::error("could not write {}", tmp_path);
    return false;
  }
  const bool written = write(fd, content.data(), content.size()) == static_cast<ssize_t>(content.size()) && fsync(fd) == 0;
  close(fd);
  if (!written || std::rename(tmp_path.c_str(), file_path.c_str()) != 0) {
    spdlog::error("could not write {}", file_path);
    unlink(tmp_path.c_str());
    return false;
  }
  return true;
}
