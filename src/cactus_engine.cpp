#include "cactus_engine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace whistle {

namespace {

std::string find_latest_file(const fs::path& root, const std::string& filename) {
    std::error_code ec;
    if (!fs::exists(root, ec)) return "";
    std::string best;
    fs::file_time_type best_time;
    bool has_best = false;
    for (const auto& entry : fs::recursive_directory_iterator(root, ec)) {
        if (entry.is_regular_file(ec) && entry.path().filename() == filename) {
            auto mtime = entry.last_write_time(ec);
            if (!has_best || mtime > best_time) {
                best = entry.path().string();
                best_time = mtime;
                has_best = true;
            }
        }
    }
    return best;
}

std::string resolve_cactus_lib(const Config& cfg) {
    if (!cfg.cactus_lib_path.empty()) return cfg.cactus_lib_path;
    if (const char* env = std::getenv("CACTUS_LIB_PATH"); env && *env) return env;
    const char* home = std::getenv("HOME");
    if (!home) return "";
    return find_latest_file(fs::path(home) / ".cache" / "cactus" / "engine", "libcactus.so");
}

std::string resolve_weights_path(const Config& cfg) {
    if (!cfg.weights_path.empty()) return cfg.weights_path;
    if (const char* env = std::getenv("CACTUS_WHISTLE_WEIGHTS"); env && *env) return env;
    const char* home = std::getenv("HOME");
    if (!home) return "";
    return find_latest_file(fs::path(home) / ".cache" / "cactus" / "models" / "whistle", "whistle.cact");
}

const std::set<std::string>& silence_hallucinations() {
    static const std::set<std::string> kHallucinations = {
        "thank you",
        "thanks for watching",
        "thank you for watching",
        "you",
        "bye",
        "subtitles by",
        "please subscribe",
        "subscribe",
        "watching",
        "amara org",
        "thank you very much",
    };
    return kHallucinations;
}

}  // namespace

float compute_mean_abs_energy(const float* samples, size_t count) {
    if (!samples || count == 0) return 0.0f;
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i) {
        sum += std::fabs(static_cast<double>(samples[i]));
    }
    return static_cast<float>(sum / static_cast<double>(count));
}

std::string extract_json_text_field(const std::string& json) {
    // Locate "text" key in JSON object.
    size_t pos = 0;
    while ((pos = json.find("\"text\"", pos)) != std::string::npos) {
        size_t colon = json.find(':', pos + 6);
        if (colon == std::string::npos) return "";
        size_t q = json.find_first_not_of(" \t\r\n", colon + 1);
        if (q == std::string::npos || json[q] != '"') {
            pos += 6;
            continue;
        }
        std::string out;
        bool esc = false;
        for (size_t i = q + 1; i < json.size(); ++i) {
            char c = json[i];
            if (esc) {
                switch (c) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    default: out.push_back(c); break;
                }
                esc = false;
            } else if (c == '\\') {
                esc = true;
            } else if (c == '"') {
                return out;
            } else {
                out.push_back(c);
            }
        }
        return out;
    }
    return "";
}

std::string filter_transcript(const std::string& raw_text, float energy, float hallucination_energy) {
    // Collapse newlines/control whitespace to single spaces.
    std::string cleaned;
    cleaned.reserve(raw_text.size());
    bool prev_space = true;
    for (unsigned char c : raw_text) {
        if (c == '\r' || c == '\n' || c == '\v' || c == '\f' || c == '\t' || c == ' ') {
            if (!prev_space) {
                cleaned.push_back(' ');
                prev_space = true;
            }
        } else {
            cleaned.push_back(static_cast<char>(c));
            prev_space = false;
        }
    }
    if (!cleaned.empty() && cleaned.back() == ' ') {
        cleaned.pop_back();
    }

    bool has_word_char = false;
    std::string norm;
    bool norm_prev_space = true;
    for (unsigned char c : cleaned) {
        if (std::isalnum(c) || c == '_' || c >= 0x80) {
            has_word_char = true;
            norm.push_back(static_cast<char>(std::tolower(c)));
            norm_prev_space = false;
        } else if (std::isspace(c) && !norm_prev_space) {
            norm.push_back(' ');
            norm_prev_space = true;
        }
    }
    if (!norm.empty() && norm.back() == ' ') {
        norm.pop_back();
    }

    if (!has_word_char) return "";
    if (energy < hallucination_energy && (norm.empty() || silence_hallucinations().count(norm) > 0)) {
        return "";
    }
    return cleaned;
}

CactusEngine::CactusEngine(const Config& cfg) : cfg_(cfg) {}

CactusEngine::~CactusEngine() {
    std::lock_guard<std::mutex> lock(mu_);
    if (dl_handle_) {
        dlclose(dl_handle_);
        dl_handle_ = nullptr;
    }
}

bool CactusEngine::is_loaded() const {
    std::lock_guard<std::mutex> lock(mu_);
    return loaded_;
}

bool CactusEngine::ensure_loaded(std::string* err_out) {
    std::lock_guard<std::mutex> lock(mu_);
    if (loaded_) return true;

    setenv("CACTUS_TELEMETRY", "0", 1);

    std::string lib_path = resolve_cactus_lib(cfg_);
    if (lib_path.empty()) {
        if (err_out) *err_out = "Could not find libcactus.so in ~/.cache/cactus/engine";
        return false;
    }

    std::string weights = resolve_weights_path(cfg_);
    if (weights.empty()) {
        if (err_out) *err_out = "Could not find whistle.cact in ~/.cache/cactus/models/whistle";
        return false;
    }

    dl_handle_ = dlopen(lib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!dl_handle_) {
        if (err_out) *err_out = std::string("dlopen failed: ") + dlerror();
        return false;
    }

    fn_load_ = reinterpret_cast<LoadFn>(dlsym(dl_handle_, "cactus_load"));
    fn_last_error_ = reinterpret_cast<LastErrorFn>(dlsym(dl_handle_, "cactus_last_error"));
    fn_set_threads_ = reinterpret_cast<SetThreadsFn>(dlsym(dl_handle_, "cactus_set_threads"));
    fn_transcribe_ = reinterpret_cast<TranscribeFn>(dlsym(dl_handle_, "cactus_transcribe"));

    if (!fn_load_ || !fn_last_error_ || !fn_transcribe_) {
        if (err_out) *err_out = "Missing required cactus_* symbols in libcactus.so";
        dlclose(dl_handle_);
        dl_handle_ = nullptr;
        return false;
    }

    std::ifstream wf(weights, std::ios::binary | std::ios::ate);
    if (!wf) {
        if (err_out) *err_out = "Failed to open weights: " + weights;
        return false;
    }
    auto size = static_cast<size_t>(wf.tellg());
    wf.seekg(0, std::ios::beg);
    std::vector<char> data(size);
    if (!wf.read(data.data(), static_cast<std::streamsize>(size))) {
        if (err_out) *err_out = "Failed to read weights: " + weights;
        return false;
    }

    if (fn_load_(data.data(), static_cast<unsigned long long>(size)) < 0) {
        const char* err = fn_last_error_();
        if (err_out) *err_out = std::string("cactus_load failed: ") + (err ? err : "unknown");
        return false;
    }

    if (fn_set_threads_ && cfg_.threads > 0) {
        fn_set_threads_(cfg_.threads);
    }

    loaded_ = true;
    return true;
}

std::string CactusEngine::transcribe(const std::vector<float>& samples, std::string* err_out) {
    if (samples.size() < static_cast<size_t>(cfg_.sample_rate / 10)) {
        return "";
    }
    float energy = compute_mean_abs_energy(samples.data(), samples.size());
    if (energy < cfg_.min_energy) {
        return "";
    }

    if (!ensure_loaded(err_out)) {
        return "";
    }

    std::lock_guard<std::mutex> lock(mu_);
    std::string kw_joined;
    for (size_t i = 0; i < cfg_.keywords.size(); ++i) {
        if (i > 0) kw_joined.push_back('\n');
        kw_joined += cfg_.keywords[i];
    }

    const char* lang_ptr = (cfg_.language.empty() || cfg_.language == "auto")
                               ? nullptr
                               : cfg_.language.c_str();
    const char* kw_ptr = kw_joined.empty() ? nullptr : kw_joined.c_str();

    size_t buf_size = std::max<size_t>(1 << 18, (samples.size() / cfg_.sample_rate + 4) * 4096);
    std::vector<char> out_buf(buf_size, '\0');

    int rc = fn_transcribe_(
        samples.data(),
        static_cast<int>(samples.size()),
        lang_ptr,
        kw_ptr,
        0,
        out_buf.data(),
        static_cast<int>(out_buf.size()));

    if (rc < 0) {
        const char* err = fn_last_error_();
        if (err_out) *err_out = std::string("cactus_transcribe failed: ") + (err ? err : "unknown");
        return "";
    }

    std::string json_str(out_buf.data());
    std::string raw_text = extract_json_text_field(json_str);
    return filter_transcript(raw_text, energy, cfg_.hallucination_energy);
}

}  // namespace whistle
