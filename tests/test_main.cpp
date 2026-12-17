#include "cactus_engine.hpp"
#include "config.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

void test_config_parsing() {
    std::string raw = R"(
# comment
language = de
max_duration_sec = 45
type_threshold = 200
min_energy = 0.002
hallucination_energy = 0.004
threads = 4
show_overlay = false
show_notifications = true
keywords = Hyprland, C++, Omarchy
)";
    whistle::Config cfg = whistle::parse_config_string(raw);
    assert(cfg.language == "de");
    assert(cfg.max_duration_sec == 45);
    assert(cfg.type_threshold == 200);
    assert(std::fabs(cfg.min_energy - 0.002f) < 1e-6f);
    assert(std::fabs(cfg.hallucination_energy - 0.004f) < 1e-6f);
    assert(cfg.threads == 4);
    assert(cfg.show_overlay == false);
    assert(cfg.show_notifications == true);
    assert(cfg.keywords.size() == 3);
    assert(cfg.keywords[0] == "Hyprland");
    assert(cfg.keywords[1] == "C++");
    assert(cfg.keywords[2] == "Omarchy");
    std::cout << "[PASS] test_config_parsing\n";
}

void test_json_text_extraction() {
    assert(whistle::extract_json_text_field(R"({"text": "hello world", "language": "en"})") == "hello world");
    assert(whistle::extract_json_text_field(R"({"language": "en", "text": "line1\n\"quoted\""})") == "line1\n\"quoted\"");
    assert(whistle::extract_json_text_field(R"({"language": "en"})").empty());
    std::cout << "[PASS] test_json_text_extraction\n";
}

void test_energy_and_filtering() {
    std::vector<float> silent(1600, 0.0f);
    assert(whistle::compute_mean_abs_energy(silent.data(), silent.size()) == 0.0f);

    std::vector<float> loud = {-0.5f, 0.5f, -0.5f, 0.5f};
    assert(std::fabs(whistle::compute_mean_abs_energy(loud.data(), loud.size()) - 0.5f) < 1e-6f);

    // Silence hallucination suppressed at low energy
    assert(whistle::filter_transcript("Thank you.", 0.0001f, 0.0005f).empty());
    // Real speech kept at normal energy
    assert(whistle::filter_transcript("Thank you.", 0.01f, 0.0005f) == "Thank you.");
    // Punctuation-only suppressed
    assert(whistle::filter_transcript("... ! ?", 0.05f, 0.0005f).empty());
    // Whitespace collapsed
    assert(whistle::filter_transcript("  hello\n\tworld  ", 0.05f, 0.0005f) == "hello world");
    std::cout << "[PASS] test_energy_and_filtering\n";
}

}  // namespace

int main() {
    test_config_parsing();
    test_json_text_extraction();
    test_energy_and_filtering();
    std::cout << "All unit tests passed.\n";
    return 0;
}
