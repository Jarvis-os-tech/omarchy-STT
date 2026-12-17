#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace whistle {

class AudioCapture {
public:
    explicit AudioCapture(int sample_rate = 16000);
    ~AudioCapture();

    AudioCapture(const AudioCapture&) = delete;
    AudioCapture& operator=(const AudioCapture&) = delete;

    using LevelCallback = std::function<void(float)>;

    bool start(LevelCallback on_level = nullptr, std::string* err_out = nullptr);
    std::vector<float> stop();
    bool is_recording() const;

private:
    void capture_loop();

    int sample_rate_;
    std::atomic<bool> running_{false};
    std::thread worker_;
    std::mutex buf_mu_;
    std::vector<float> samples_;
    LevelCallback level_cb_;
};

}  // namespace whistle
