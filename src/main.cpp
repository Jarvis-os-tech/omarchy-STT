#include "daemon.hpp"
#include "overlay.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    std::string cmd = (argc >= 2) ? argv[1] : "toggle";

    if (cmd == "-h" || cmd == "--help" || cmd == "help") {
        std::cout << "Usage: whistle-dictate <start|stop|cancel|toggle|status|daemon|overlay|quit>\n";
        return 0;
    }
    if (cmd == "daemon") {
        return whistle::run_daemon();
    }
    if (cmd == "overlay") {
        return whistle::run_overlay_process();
    }
    if (cmd == "start" || cmd == "stop" || cmd == "cancel" || cmd == "toggle" || cmd == "status" || cmd == "quit") {
        return whistle::run_client_command(cmd);
    }

    std::cerr << "Unknown command: " << cmd << "\n"
              << "Usage: whistle-dictate <start|stop|cancel|toggle|status|daemon|overlay|quit>\n";
    return 1;
}
