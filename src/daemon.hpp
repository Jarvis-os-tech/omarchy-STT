#pragma once

#include <string>

namespace whistle {

// Daemon entry point (listens on Unix socket, keeps Cactus model warm).
int run_daemon();

// Client entry point: sends command ("start", "stop", "toggle", "status", "quit")
// Auto-starts daemon for "start" and "toggle" if not running.
int run_client_command(const std::string& cmd);

}  // namespace whistle
