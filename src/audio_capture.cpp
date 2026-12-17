#include "audio_capture.hpp"

#include <algorithm>
#include <cmath>
#include <pulse/error.h>
#include <pulse/simple.h>

namespace whistle {

AudioCapture::AudioCapture(int sample_rate) : sample_rate_(sample_rate) {}

AudioCapture::~AudioCapture() {
    if (running_.load()) {
        stop();
    }
}

bool AudioCapture::is_recording() const {
    return running_.load();
}

bool AudioCapture::start(LevelCallback on_level, std::string* err_out) {
    if (running_.load()) return true;

    {
        std::lock_guard<std::mutex> lock(buf_mu_);
        samples_.clear();
        samples_.reserve(static_cast<size_t>(sample_rate_) * 15);
    }
    level_cb_ = std::move(on_level);

    // Probe stream creation synchronously so start() fails fast if audio is unavailable.
    pa_sample_spec spec{};
    spec.format = PA_SAMPLE_FLOAT32LE;
    spec.rate = static_cast<uint32_t>(sample_rate_);
    spec.channels = 1;

    pa_buffer_attr attr{};
    attr.maxlength = static_cast<uint32_t>(-1);
    attr.fragsize = static_cast<uint32_t>(sample_rate_ / 20 * sizeof(float));  // ~50ms chunks

    int pa_err = 0;
    pa_simple* test_s = pa_simple_new(
        nullptr,
        "whistle-dictate",
        PA_STREAM_RECORD,
        nullptr,
        "dictation",
        &spec,
        nullptr,
        &attr,
        &pa_err);
    if (!test_s) {
        if (err_out) *err_out = std::string("PulseAudio/PipeWire error: ") + pa_strerror(pa_err);
        return false;
    }
    pa_simple_free(test_s);

    running_.store(true);
    worker_ = std::thread(&AudioCapture::capture_loop, this);
    return true;
}

void AudioCapture::capture_loop() {
    pa_sample_spec spec{};
    spec.format = PA_SAMPLE_FLOAT32LE;
    spec.rate = static_cast<uint32_t>(sample_rate_);
    spec.channels = 1;

    pa_buffer_attr attr{};
    attr.maxlength = static_cast<uint32_t>(-1);
    attr.fragsize = static_cast<uint32_t>(sample_rate_ / 20 * sizeof(float));

    int pa_err = 0;
    pa_simple* s = pa_simple_new(
        nullptr,
        "whistle-dictate",
        PA_STREAM_RECORD,
        nullptr,
        "dictation",
        &spec,
        nullptr,
        &attr,
        &pa_err);
    if (!s) {
        running_.store(false);
        return;
    }

    const size_t chunk_frames = static_cast<size_t>(sample_rate_ / 20);  // 50ms
    std::vector<float> chunk(chunk_frames);

    while (running_.load()) {
        if (pa_simple_read(s, chunk.data(), chunk.size() * sizeof(float), &pa_err) < 0) {
            break;
        }
        {
            std::lock_guard<std::mutex> lock(buf_mu_);
            samples_.insert(samples_.end(), chunk.begin(), chunk.end());
        }
        if (level_cb_) {
            double sum_sq = 0.0;
            for (float v : chunk) sum_sq += static_cast<double>(v) * v;
            float rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(chunk.size())));
            float normalized = std::clamp(rms * 8.0f, 0.0f, 1.0f);
            level_cb_(normalized);
        }
    }

    pa_simple_free(s);
}

std::vector<float> AudioCapture::stop() {
    running_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    std::lock_guard<std::mutex> lock(buf_mu_);
    std::vector<float> out;
    out.swap(samples_);
    return out;
}

}  // namespace whistle
