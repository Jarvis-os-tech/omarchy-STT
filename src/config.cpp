#include "config.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace whistle {

namespace {

std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

bool parse_bool(const std::string& val, bool fallback) {
    std::string lower;
    for (char c : val) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") return true;
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") return false;
    return fallback;
}

std::vector<std::string> split_csv(const std::string& val) {
    std::vector<std::string> out;
    std::stringstream ss(val);
    std::string item;
    while (std::getline(ss, item, ',')) {
        std::string t = trim(item);
        if (!t.empty()) out.push_back(t);
    }
    return out;
}

}  // namespace

std::string config_dir() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::string base = (xdg && *xdg) ? xdg : (std::string(std::getenv("HOME") ? std::getenv("HOME") : "/tmp") + "/.config");
    return base + "/whistle-dictate";
}

std::string config_file_path() {
    return config_dir() + "/config.ini";
}

std::string runtime_dir() {
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    if (xdg && *xdg) {
        return std::string(xdg) + "/whistle-dictate";
    }
    return "/run/user/" + std::to_string(getuid()) + "/whistle-dictate";
}

std::string socket_path() { return runtime_dir() + "/daemon.sock"; }
std::string lock_path() { return runtime_dir() + "/daemon.lock"; }
std::string state_path() { return runtime_dir() + "/whistle_state"; }

Config default_config() {
    Config cfg;
    cfg.keywords = {
        "Hyprland", "Quickshell", "Omarchy", "Jarvis", "Wayland",
        "GitHub", "API", "Python", "TypeScript", "Linux",
        "Docker", "Kubernetes", "Terraform", "Ansible",
        "Neovim", "VSCode", "JavaScript", "Rust", "Go",
        "C++", "CMake", "Makefile", "systemd", "systemctl",
        "journalctl", "pipewire", "wireplumber", "pulseaudio",
        "wtype", "wl-copy", "wl-paste", "hyprctl",
    };
    return cfg;
}

Config parse_config_string(const std::string& content) {
    Config cfg = default_config();
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;
        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(t.substr(0, eq));
        std::string val = trim(t.substr(eq + 1));

        try {
            if (key == "language") cfg.language = val;
            else if (key == "max_duration_sec") cfg.max_duration_sec = std::max(5, std::stoi(val));
            else if (key == "type_threshold") cfg.type_threshold = std::max(0, std::stoi(val));
            else if (key == "min_energy") cfg.min_energy = std::max(0.0f, std::stof(val));
            else if (key == "hallucination_energy") cfg.hallucination_energy = std::max(0.0f, std::stof(val));
            else if (key == "threads") cfg.threads = std::max(0, std::stoi(val));
            else if (key == "show_overlay") cfg.show_overlay = parse_bool(val, cfg.show_overlay);
            else if (key == "show_notifications") cfg.show_notifications = parse_bool(val, cfg.show_notifications);
            else if (key == "keywords") cfg.keywords = split_csv(val);
            else if (key == "cactus_lib_path") cfg.cactus_lib_path = val;
            else if (key == "weights_path") cfg.weights_path = val;
        } catch (...) {
            // Ignore malformed numeric values and keep defaults.
        }
    }
    return cfg;
}

void ensure_default_config_file() {
    std::string dir = config_dir();
    std::string path = config_file_path();
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (fs::exists(path, ec)) return;

    std::ofstream out(path);
    if (!out) return;
    out << "# Whistle Dictate configuration\n"
        << "language = en\n"
        << "max_duration_sec = 60\n"
        << "type_threshold = 500\n"
        << "min_energy = 0.0001\n"
        << "hallucination_energy = 0.0005\n"
        << "threads = 0\n"
        << "show_overlay = true\n"
        << "show_notifications = false\n"
        << "keywords = Hyprland, Quickshell, Omarchy, Jarvis, Wayland, GitHub, API, Python, TypeScript, Linux, Docker, Kubernetes, C++, CMake, systemd, pipewire, wtype, wl-copy, hyprctl\n";
}

Config load_config() {
    ensure_default_config_file();
    std::ifstream in(config_file_path());
    if (!in) return default_config();
    std::ostringstream ss;
    ss << in.rdbuf();
    return parse_config_string(ss.str());
}

}  // namespace whistle
