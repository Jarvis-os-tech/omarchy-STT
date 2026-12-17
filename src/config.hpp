#pragma once

#include <string>
#include <vector>

namespace whistle {

struct Config {
    int sample_rate = 16000;
    int max_duration_sec = 60;
    int type_threshold = 500;       // chars: wtype direct if shorter, else wl-copy + Ctrl+V (0 = always wtype)
    float min_energy = 0.0001f;     // mean abs float32 amplitude (~3.3 on int16)
    float hallucination_energy = 0.0005f; // (~16 on int16)
    int threads = 0;                // 0 = auto
    bool show_overlay = true;
    bool show_notifications = false;
    std::string language = "en";    // "auto" or ISO code ("en", "de", "fr", "es", "it", "nl", "pl")
    std::vector<std::string> keywords;
    std::string cactus_lib_path;    // optional override
    std::string weights_path;       // optional override
};

std::string config_dir();
std::string config_file_path();
std::string runtime_dir();
std::string socket_path();
std::string lock_path();
std::string state_path();

Config default_config();
Config parse_config_string(const std::string& content);
Config load_config();
void ensure_default_config_file();

}  // namespace whistle
