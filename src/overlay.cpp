#include "overlay.hpp"

#include <algorithm>
#include <cairo.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <gtk/gtk.h>
#include <gtk4-layer-shell.h>
#include <signal.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace whistle {

namespace {

enum class OverlayState {
    Idle,
    Listening,
    Transcribing,
};

struct OverlayApp {
    GtkWindow* window = nullptr;
    GtkDrawingArea* area = nullptr;
    OverlayState state = OverlayState::Idle;
    float target_alpha = 0.0f;
    float current_alpha = 0.0f;
    float audio_level = 0.0f;
    float smooth_level = 0.0f;
    guint tick_id = 0;
    std::string line_buf;
};

void set_click_through(GtkWidget* widget, gpointer) {
    GdkSurface* surface = gtk_native_get_surface(GTK_NATIVE(widget));
    if (!surface) return;
    cairo_region_t* empty = cairo_region_create();
    gdk_surface_set_input_region(surface, empty);
    cairo_region_destroy(empty);
}

void draw_edge_glow(cairo_t* cr, int width, int height,
                    double r, double g, double b,
                    double alpha, double depth) {
    auto add_stops = [&](cairo_pattern_t* pat) {
        cairo_pattern_add_color_stop_rgba(pat, 0.00, r, g, b, alpha * 0.90);
        cairo_pattern_add_color_stop_rgba(pat, 0.12, r, g, b, alpha * 0.55);
        cairo_pattern_add_color_stop_rgba(pat, 0.40, r, g, b, alpha * 0.22);
        cairo_pattern_add_color_stop_rgba(pat, 0.75, r, g, b, alpha * 0.06);
        cairo_pattern_add_color_stop_rgba(pat, 1.00, r, g, b, 0.0);
    };

    // Top edge
    {
        cairo_pattern_t* pat = cairo_pattern_create_linear(0, 0, 0, depth);
        add_stops(pat);
        cairo_set_source(cr, pat);
        cairo_rectangle(cr, 0, 0, width, depth);
        cairo_fill(cr);
        cairo_pattern_destroy(pat);
    }

    // Bottom edge
    {
        cairo_pattern_t* pat = cairo_pattern_create_linear(0, height, 0, height - depth);
        add_stops(pat);
        cairo_set_source(cr, pat);
        cairo_rectangle(cr, 0, height - depth, width, depth);
        cairo_fill(cr);
        cairo_pattern_destroy(pat);
    }

    // Left edge
    {
        cairo_pattern_t* pat = cairo_pattern_create_linear(0, 0, depth, 0);
        add_stops(pat);
        cairo_set_source(cr, pat);
        cairo_rectangle(cr, 0, 0, depth, height);
        cairo_fill(cr);
        cairo_pattern_destroy(pat);
    }

    // Right edge
    {
        cairo_pattern_t* pat = cairo_pattern_create_linear(width, 0, width - depth, 0);
        add_stops(pat);
        cairo_set_source(cr, pat);
        cairo_rectangle(cr, width - depth, 0, depth, height);
        cairo_fill(cr);
        cairo_pattern_destroy(pat);
    }
}

void on_draw(GtkDrawingArea*, cairo_t* cr, int width, int height, gpointer user_data) {
    auto* app = static_cast<OverlayApp*>(user_data);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);

    if (app->current_alpha <= 0.005f) return;

    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    double t = static_cast<double>(g_get_monotonic_time()) / 1e6;
    double pulse = 0.5 + 0.5 * std::sin(t * 3.2);

    double r = 1.0, g = 0.25, b = 0.36;
    double base_depth = 34.0;
    double alpha = app->current_alpha;

    if (app->state == OverlayState::Listening) {
        // Superwhisper-style vibrant crimson/coral border glow, breathing with voice level.
        r = 1.0;
        g = 0.24 + 0.08 * pulse;
        b = 0.36 + 0.10 * app->smooth_level;
        base_depth = 30.0 + 10.0 * pulse + 22.0 * app->smooth_level;
        alpha *= (0.62 + 0.16 * pulse + 0.22 * app->smooth_level);
    } else if (app->state == OverlayState::Transcribing) {
        // Smooth amber/gold glow while transcribing.
        r = 0.98;
        g = 0.66 + 0.10 * pulse;
        b = 0.14;
        base_depth = 28.0 + 8.0 * pulse;
        alpha *= (0.58 + 0.18 * pulse);
    }

    draw_edge_glow(cr, width, height, r, g, b, std::clamp(alpha, 0.0, 1.0), base_depth);
}

gboolean on_tick(gpointer user_data) {
    auto* app = static_cast<OverlayApp*>(user_data);
    app->current_alpha += (app->target_alpha - app->current_alpha) * 0.22f;
    app->smooth_level += (app->audio_level - app->smooth_level) * 0.25f;

    if (app->state == OverlayState::Idle && app->current_alpha < 0.01f) {
        app->current_alpha = 0.0f;
        gtk_widget_set_visible(GTK_WIDGET(app->window), FALSE);
        app->tick_id = 0;
        return G_SOURCE_REMOVE;
    }

    gtk_widget_queue_draw(GTK_WIDGET(app->area));
    return G_SOURCE_CONTINUE;
}

void ensure_tick_running(OverlayApp* app) {
    if (app->tick_id == 0) {
        app->tick_id = g_timeout_add(16, on_tick, app);  // ~60fps smooth glow
    }
}

void handle_command(OverlayApp* app, const std::string& line) {
    if (line == "listening") {
        app->state = OverlayState::Listening;
        app->target_alpha = 1.0f;
        gtk_widget_set_visible(GTK_WIDGET(app->window), TRUE);
        gtk_window_present(app->window);
        ensure_tick_running(app);
    } else if (line == "transcribing") {
        app->state = OverlayState::Transcribing;
        app->target_alpha = 1.0f;
        app->audio_level = 0.0f;
        gtk_widget_set_visible(GTK_WIDGET(app->window), TRUE);
        gtk_window_present(app->window);
        ensure_tick_running(app);
    } else if (line == "idle") {
        app->state = OverlayState::Idle;
        app->target_alpha = 0.0f;
        app->audio_level = 0.0f;
        ensure_tick_running(app);
    } else if (line.rfind("level ", 0) == 0) {
        try {
            app->audio_level = std::clamp(std::stof(line.substr(6)), 0.0f, 1.0f);
        } catch (...) {
        }
    }
}

gboolean on_stdin_ready(GIOChannel* source, GIOCondition cond, gpointer user_data) {
    auto* app = static_cast<OverlayApp*>(user_data);
    if (cond & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        g_main_loop_quit(static_cast<GMainLoop*>(g_object_get_data(G_OBJECT(app->window), "loop")));
        return G_SOURCE_REMOVE;
    }

    char buf[512];
    gsize bytes_read = 0;
    GError* err = nullptr;
    GIOStatus status = g_io_channel_read_chars(source, buf, sizeof(buf), &bytes_read, &err);
    if (err) g_error_free(err);

    if (status == G_IO_STATUS_EOF || bytes_read == 0) {
        g_main_loop_quit(static_cast<GMainLoop*>(g_object_get_data(G_OBJECT(app->window), "loop")));
        return G_SOURCE_REMOVE;
    }

    app->line_buf.append(buf, bytes_read);
    size_t nl;
    while ((nl = app->line_buf.find('\n')) != std::string::npos) {
        std::string cmd = app->line_buf.substr(0, nl);
        app->line_buf.erase(0, nl + 1);
        if (!cmd.empty() && cmd.back() == '\r') cmd.pop_back();
        if (!cmd.empty()) handle_command(app, cmd);
    }
    return G_SOURCE_CONTINUE;
}

}  // namespace

int run_overlay_process() {
    gtk_init();

    GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
    OverlayApp app;

    app.window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_decorated(app.window, FALSE);
    gtk_window_set_resizable(app.window, TRUE);
    gtk_window_set_default_size(app.window, 0, 0);
    gtk_widget_set_can_focus(GTK_WIDGET(app.window), FALSE);
    g_object_set_data(G_OBJECT(app.window), "loop", loop);

    gtk_layer_init_for_window(app.window);
    gtk_layer_set_namespace(app.window, "whistle-dictate-glow");
    gtk_layer_set_layer(app.window, GTK_LAYER_SHELL_LAYER_OVERLAY);
    gtk_layer_set_anchor(app.window, GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_anchor(app.window, GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_anchor(app.window, GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
    gtk_layer_set_anchor(app.window, GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
    gtk_layer_set_exclusive_zone(app.window, -1);
    gtk_layer_set_keyboard_mode(app.window, GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);

    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, "window { background: transparent; }");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    app.area = GTK_DRAWING_AREA(gtk_drawing_area_new());
    gtk_widget_set_hexpand(GTK_WIDGET(app.area), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(app.area), TRUE);
    gtk_drawing_area_set_draw_func(app.area, on_draw, &app, nullptr);
    gtk_window_set_child(app.window, GTK_WIDGET(app.area));

    g_signal_connect(app.window, "realize", G_CALLBACK(set_click_through), nullptr);

    GIOChannel* ch = g_io_channel_unix_new(STDIN_FILENO);
    g_io_channel_set_encoding(ch, nullptr, nullptr);
    g_io_channel_set_buffered(ch, FALSE);
    g_io_channel_set_flags(ch, G_IO_FLAG_NONBLOCK, nullptr);
    g_io_add_watch(ch, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR), on_stdin_ready, &app);

    g_main_loop_run(loop);

    g_io_channel_unref(ch);
    if (app.tick_id != 0) g_source_remove(app.tick_id);
    gtk_window_destroy(app.window);
    g_main_loop_unref(loop);
    return 0;
}

OverlayController::~OverlayController() {
    shutdown();
}

void OverlayController::set_enabled(bool enabled) {
    enabled_ = enabled;
    if (!enabled_) shutdown();
}

void OverlayController::ensure_started() {
    if (!enabled_) return;
    if (child_pid_ > 0) {
        int status = 0;
        if (waitpid(child_pid_, &status, WNOHANG) == 0) {
            return;  // still alive
        }
        child_pid_ = -1;
        if (write_fd_ >= 0) {
            close(write_fd_);
            write_fd_ = -1;
        }
    }

    int pipefd[2];
    if (pipe(pipefd) != 0) return;

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }

    if (pid == 0) {
        close(pipefd[1]);
        dup2(pipefd[0], STDIN_FILENO);
        close(pipefd[0]);
        const char* exe = "/proc/self/exe";
        const char* argv[] = {"whistle-dictate", "overlay", nullptr};
        execv(exe, const_cast<char* const*>(argv));
        _exit(127);
    }

    close(pipefd[0]);
    child_pid_ = pid;
    write_fd_ = pipefd[1];
}

void OverlayController::send_line(const std::string& line) {
    if (!enabled_) return;
    ensure_started();
    if (write_fd_ < 0) return;
    std::string msg = line + "\n";
    ssize_t n = write(write_fd_, msg.data(), msg.size());
    if (n < 0) {
        close(write_fd_);
        write_fd_ = -1;
    }
}

void OverlayController::set_state(const std::string& state) {
    send_line(state);
}

void OverlayController::set_level(float level) {
    char buf[32];
    snprintf(buf, sizeof(buf), "level %.3f", level);
    send_line(buf);
}

void OverlayController::shutdown() {
    if (write_fd_ >= 0) {
        close(write_fd_);
        write_fd_ = -1;
    }
    if (child_pid_ > 0) {
        kill(child_pid_, SIGTERM);
        waitpid(child_pid_, nullptr, 0);
        child_pid_ = -1;
    }
}

}  // namespace whistle
