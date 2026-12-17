#pragma once

#include <string>

namespace whistle {

// Injects transcribed text into the focused Wayland window via wtype / wl-copy.
bool type_text(const std::string& text, int type_threshold = 500);

// Sends a non-blocking desktop notification via notify-send.
void send_notification(const std::string& title, const std::string& body, const std::string& urgency = "low");

}  // namespace whistle
