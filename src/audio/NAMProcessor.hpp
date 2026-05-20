#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace nam { class DSP; }

// Owns NAM model loading. Thread-safe swap pattern:
//   worker thread loads -> stores in pending_ ->
//   GUI calls swap_pending() -> audio reads current_model in AppState
class NAMProcessor {
public:
    NAMProcessor() = default;
    ~NAMProcessor();

    // Start async load; returns immediately. Call swap_pending() to apply.
    void load_async(const std::string& path, double sample_rate);

    // If a freshly loaded model is waiting, swap it into dst and return old.
    // Call from GUI thread only. Returns the retired model (delete it).
    nam::DSP* swap_pending(std::atomic<nam::DSP*>& dst);

    bool is_loading() const { return loading_.load(std::memory_order_relaxed); }

private:
    std::atomic<nam::DSP*> pending_{nullptr};
    std::atomic<bool>      loading_{false};
    std::thread            worker_;
};
