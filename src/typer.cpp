#include "typer.hpp"

#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace whistle {

namespace {

bool run_exec(const std::vector<std::string>& args, const std::string* stdin_data = nullptr) {
    if (args.empty()) return false;

    int pipefd[2] = {-1, -1};
    if (stdin_data && pipe(pipefd) != 0) {
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        if (stdin_data) {
            close(pipefd[0]);
            close(pipefd[1]);
        }
        return false;
    }

    if (pid == 0) {
        if (stdin_data) {
            close(pipefd[1]);
            dup2(pipefd[0], STDIN_FILENO);
            close(pipefd[0]);
        }
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& a : args) {
            argv.push_back(const_cast<char*>(a.c_str()));
        }
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }

    if (stdin_data) {
        close(pipefd[0]);
        size_t offset = 0;
        while (offset < stdin_data->size()) {
            ssize_t n = write(pipefd[1], stdin_data->data() + offset, stdin_data->size() - offset);
            if (n <= 0) break;
            offset += static_cast<size_t>(n);
        }
        close(pipefd[1]);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

std::string trim_whitespace(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

}  // namespace

bool type_text(const std::string& text, int type_threshold) {
    std::string trimmed = trim_whitespace(text);
    if (trimmed.empty()) return true;

    std::string payload = trimmed + " ";

    if (type_threshold <= 0 || static_cast<int>(payload.size()) < type_threshold) {
        return run_exec({"wtype", "--", payload});
    }

    if (!run_exec({"wl-copy"}, &payload)) {
        return false;
    }
    return run_exec({"wtype", "-M", "ctrl", "v", "-m", "ctrl"});
}

void send_notification(const std::string& title, const std::string& body, const std::string& urgency) {
    pid_t pid = fork();
    if (pid == 0) {
        const char* argv[] = {
            "notify-send",
            "-u", urgency.c_str(),
            "-t", "1500",
            title.c_str(),
            body.c_str(),
            nullptr
        };
        execvp("notify-send", const_cast<char* const*>(argv));
        _exit(127);
    }
    // Reap non-blocking or let SIGCHLD=SIG_IGN reap; avoid blocking caller.
}

}  // namespace whistle
