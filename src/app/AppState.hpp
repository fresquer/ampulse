#pragma once
#include <atomic>

namespace nam { class DSP; }

struct AppState {
    // GUI writes release; audio thread reads acquire
    std::atomic<nam::DSP*> current_model{nullptr};
    std::atomic<bool>      ir_enabled{true};
    std::atomic<bool>      bypassed{false};

    // Gain in dB — GUI writes, audio thread reads
    std::atomic<float> input_gain_db{0.f};
    std::atomic<float> output_gain_db{0.f};

    // Audio thread writes relaxed; GUI reads for VU meters
    std::atomic<float> peak_in{0.f};
    std::atomic<float> peak_out{0.f};
};
