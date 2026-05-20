#pragma once
#include <atomic>
#include <string>

namespace nam { class DSP; }

struct AppState {
    // GUI writes release; audio thread reads acquire
    std::atomic<nam::DSP*> current_model{nullptr};
    std::atomic<bool>      ir_enabled{true};

    // Audio thread writes relaxed; GUI reads for VU meters
    std::atomic<float> peak_in{0.f};
    std::atomic<float> peak_out{0.f};
};
