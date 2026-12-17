#include "daemon.hpp"

#include "audio_capture.hpp"
#include "cactus_engine.hpp"
#include "config.hpp"
#include "overlay.hpp"
#include "typer.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

namespace whistle {

namespace {

volatile sig_atomic_t g_shutdown_requested = 0;

void handle_signal(int) {
    g_shutdown_requested = 1;
}

void write_state_file(const std::string& state) {
    std::error_code ec;
    fs::create_directories(runtime_dir(), ec);
    std::ofstream out(state_path(), std::ios::trunc);
    if (out) out << state << "\n";
}

void set_active_keybinds(bool active) {
    const char* expr = active
        ? "o.bind('Return', 'Commit dictation', 'whistle-dictate stop'); o.bind('Escape', 'Cancel dictation', 'whistle-dictate cancel')"
        : "hl.unbind('Return'); hl.unbind('Escape')";
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        const char* argv[] = {"hyprctl", "eval", expr, nullptr};
        execvp("hyprctl", const_cast<char* const*>(argv));
        _exit(127);
    }
    if (pid > 0) {
        waitpid(pid, nullptr, 0);
    }
}

class DictationServer {
public:
    explicit DictationServer(const Config& cfg)
        : cfg_(cfg), engine_(cfg), audio_(cfg.sample_rate) {
        overlay_.set_enabled(cfg_.show_overlay);
    }

    ~DictationServer() {
        overlay_.shutdown();
    }

    void preload_model_async() {
        preload_thread_ = std::thread([this]() {
            std::string err;
            if (!engine_.ensure_loaded(&err)) {
                std::cerr << "Preload warning: " << err << "\n";
            }
        });
    }

    void join_preload() {
        if (preload_thread_.joinable()) preload_thread_.join();
    }

    std::string state_string() const {
        switch (state_.load()) {
            case State::Idle: return "idle";
            case State::Listening: return "listening";
            case State::Transcribing: return "transcribing";
        }
        return "idle";
    }

    std::string handle_request(const std::string& req, bool* should_quit) {
        if (req == "STATUS") {
            return state_string();
        }
        if (req == "QUIT") {
            *should_quit = true;
            if (state_.load() == State::Listening) {
                audio_.stop();
                set_active_keybinds(false);
            }
            overlay_.set_state("idle");
            write_state_file("idle");
            return "OK quitting";
        }
        if (req == "START") {
            return cmd_start();
        }
        if (req == "STOP") {
            return cmd_stop();
        }
        if (req == "CANCEL") {
            return cmd_cancel();
        }
        if (req == "TOGGLE") {
            State cur = state_.load();
            if (cur == State::Idle) return cmd_start();
            if (cur == State::Listening) return cmd_stop();
            return "BUSY transcribing";
        }
        return "ERR unknown command";
    }

    void check_timeout() {
        if (state_.load() != State::Listening) return;
        auto elapsed = std::chrono::steady_clock::now() - listen_start_;
        if (elapsed >= std::chrono::seconds(cfg_.max_duration_sec)) {
            cmd_stop();
        }
    }

private:
    enum class State { Idle, Listening, Transcribing };

    std::string cmd_start() {
        std::lock_guard<std::mutex> lock(op_mu_);
        if (state_.load() == State::Listening) return "OK listening";
        if (state_.load() == State::Transcribing) return "BUSY transcribing";

        std::string err;
        auto on_level = [this](float level) {
            overlay_.set_level(level);
        };
        if (!audio_.start(on_level, &err)) {
            if (cfg_.show_notifications) {
                send_notification("Whistle Dictate", err, "normal");
            }
            return "ERR " + err;
        }

        listen_start_ = std::chrono::steady_clock::now();
        state_.store(State::Listening);
        write_state_file("listening");
        overlay_.set_state("listening");
        set_active_keybinds(true);
        if (cfg_.show_notifications) {
            send_notification("Whistle", "Listening...");
        }
        return "OK listening";
    }

    std::string cmd_stop() {
        std::lock_guard<std::mutex> lock(op_mu_);
        if (state_.load() == State::Idle) return "OK idle";
        if (state_.load() == State::Transcribing) return "BUSY transcribing";

        set_active_keybinds(false);
        state_.store(State::Transcribing);
        write_state_file("transcribing");
        overlay_.set_state("transcribing");

        std::vector<float> samples = audio_.stop();
        std::string err;
        std::string text = engine_.transcribe(samples, &err);

        if (!text.empty()) {
            type_text(text, cfg_.type_threshold);
        } else if (!err.empty() && cfg_.show_notifications) {
            send_notification("Whistle Error", err, "normal");
        }

        state_.store(State::Idle);
        write_state_file("idle");
        overlay_.set_state("idle");
        return text.empty() ? "OK" : ("OK " + text);
    }

    std::string cmd_cancel() {
        std::lock_guard<std::mutex> lock(op_mu_);
        if (state_.load() == State::Idle) return "OK idle";
        if (state_.load() == State::Transcribing) return "BUSY transcribing";

        set_active_keybinds(false);
        audio_.stop();
        state_.store(State::Idle);
        write_state_file("idle");
        overlay_.set_state("idle");
        return "OK cancelled";
    }

    Config cfg_;
    CactusEngine engine_;
    AudioCapture audio_;
    OverlayController overlay_;
    std::atomic<State> state_{State::Idle};
    std::mutex op_mu_;
    std::chrono::steady_clock::time_point listen_start_;
    std::thread preload_thread_;
};

int connect_socket(const std::string& path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        close(fd);
        return -1;
    }
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);

    if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

bool send_all(int fd, const std::string& data) {
    size_t off = 0;
    while (off < data.size()) {
        ssize_t n = write(fd, data.data() + off, data.size() - off);
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

std::string read_line_or_all(int fd) {
    std::string out;
    char buf[1024];
    while (true) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n <= 0) break;
        out.append(buf, static_cast<size_t>(n));
        if (out.find('\n') != std::string::npos) break;
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    return out;
}

bool spawn_daemon_background() {
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        setsid();
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        const char* argv[] = {"whistle-dictate", "daemon", nullptr};
        execv("/proc/self/exe", const_cast<char* const*>(argv));
        _exit(127);
    }
    return true;
}

}  // namespace

int run_daemon() {
    std::error_code ec;
    fs::create_directories(runtime_dir(), ec);

    int lock_fd = open(lock_path().c_str(), O_CREAT | O_RDWR, 0600);
    if (lock_fd < 0) {
        std::cerr << "Failed to open lock file: " << strerror(errno) << "\n";
        return 1;
    }
    if (flock(lock_fd, LOCK_EX | LOCK_NB) != 0) {
        close(lock_fd);
        std::cerr << "whistle-dictate daemon is already running\n";
        return 1;
    }

    // Ignore SIGCHLD so notification/wtype forks don't zombie if not waited on,
    // wait: waitpid is used in typer.cpp & overlay.cpp! So do NOT set SIG_IGN on SIGCHLD.
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    std::string sock = socket_path();
    unlink(sock.c_str());

    int srv_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv_fd < 0) {
        close(lock_fd);
        return 1;
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sock.c_str(), sizeof(addr.sun_path) - 1);

    if (bind(srv_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0 ||
        listen(srv_fd, 8) < 0) {
        close(srv_fd);
        close(lock_fd);
        return 1;
    }

    // Set 200ms accept timeout so we can check max_duration & signals cleanly.
    timeval tv{0, 200000};
    setsockopt(srv_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    Config cfg = load_config();
    DictationServer server(cfg);
    write_state_file("idle");
    server.preload_model_async();

    bool should_quit = false;
    while (!g_shutdown_requested && !should_quit) {
        int cli_fd = accept(srv_fd, nullptr, nullptr);
        if (cli_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                server.check_timeout();
                continue;
            }
            break;
        }

        std::string req = read_line_or_all(cli_fd);
        std::string resp = server.handle_request(req, &should_quit);
        send_all(cli_fd, resp + "\n");
        close(cli_fd);
    }

    server.join_preload();
    write_state_file("idle");
    close(srv_fd);
    unlink(sock.c_str());
    close(lock_fd);
    return 0;
}

int run_client_command(const std::string& cmd) {
    std::string upper;
    for (char c : cmd) upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));

    int fd = connect_socket(socket_path());
    if (fd < 0) {
        if (upper == "STOP" || upper == "CANCEL" || upper == "QUIT") {
            return 0;
        }
        if (upper == "STATUS") {
            std::cout << "idle\n";
            return 0;
        }
        if (!spawn_daemon_background()) {
            std::cerr << "Failed to start whistle-dictate daemon\n";
            return 1;
        }
        for (int i = 0; i < 40; ++i) {
            usleep(50000);
            fd = connect_socket(socket_path());
            if (fd >= 0) break;
        }
        if (fd < 0) {
            std::cerr << "Timed out waiting for whistle-dictate daemon\n";
            return 1;
        }
    }

    send_all(fd, upper + "\n");
    std::string resp = read_line_or_all(fd);
    close(fd);

    if (upper == "STATUS") {
        std::cout << resp << "\n";
        return 0;
    }
    if (resp.rfind("ERR ", 0) == 0) {
        std::cerr << resp << "\n";
        return 1;
    }
    return 0;
}

}  // namespace whistle
