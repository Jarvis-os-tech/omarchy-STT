#pragma once

#include "config.hpp"

#include <mutex>
#include <string>
#include <vector>

namespace whistle {

float compute_mean_abs_energy(const float* samples, size_t count);
std::string extract_json_text_field(const std::string& json);
std::string filter_transcript(const std::string& raw_text, float energy, float hallucination_energy);

class CactusEngine {
public:
    explicit CactusEngine(const Config& cfg);
    ~CactusEngine();

    CactusEngine(const CactusEngine&) = delete;
    CactusEngine& operator=(const CactusEngine&) = delete;

    // Loads libcactus.so and whistle.cact into memory. Thread-safe, idempotent.
    bool ensure_loaded(std::string* err_out = nullptr);
    bool is_loaded() const;

    // Transcribes 16kHz mono float32 samples in [-1, 1].
    std::string transcribe(const std::vector<float>& samples, std::string* err_out = nullptr);

private:
    using LoadFn = int (*)(const char*, unsigned long long);
    using LastErrorFn = const char* (*)();
    using SetThreadsFn = void (*)(int);
    using TranscribeFn = int (*)(const float*, int, const char*, const char*, int, char*, int);

    Config cfg_;
    mutable std::mutex mu_;
    void* dl_handle_ = nullptr;
    LoadFn fn_load_ = nullptr;
    LastErrorFn fn_last_error_ = nullptr;
    SetThreadsFn fn_set_threads_ = nullptr;
    TranscribeFn fn_transcribe_ = nullptr;
    bool loaded_ = false;
};

}  // namespace whistle
