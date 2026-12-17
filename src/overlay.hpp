#pragma once

#include <string>

namespace whistle {

// Runs the GTK4 + gtk4-layer-shell fullscreen click-through glowing border overlay.
// Reads state/level commands from stdin ("listening", "transcribing", "idle", "level <0..1>").
int run_overlay_process();

class OverlayController {
public:
    OverlayController() = default;
    ~OverlayController();

    OverlayController(const OverlayController&) = delete;
    OverlayController& operator=(const OverlayController&) = delete;

    void set_enabled(bool enabled);
    void set_state(const std::string& state);
    void set_level(float level);
    void shutdown();

private:
    void ensure_started();
    void send_line(const std::string& line);

    bool enabled_ = true;
    pid_t child_pid_ = -1;
    int write_fd_ = -1;
};

}  // namespace whistle
