#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace nam { class DSP; }

class NAMProcessor {
public:
    NAMProcessor() = default;
    ~NAMProcessor();

    void load_async(const std::string& path, double sample_rate);

    // Called from GUI thread. Returns true if a new model was swapped in.
    // Deletes any previous model. On failure, sets error string.
    bool swap_pending(std::atomic<nam::DSP*>& dst);

    bool        is_loading()  const { return loading_.load(std::memory_order_relaxed); }
    bool        has_error()   const { return has_error_.load(std::memory_order_relaxed); }
    std::string last_error()  const { std::lock_guard<std::mutex> g(err_mutex_); return last_error_; }

private:
    std::atomic<nam::DSP*> pending_{nullptr};
    std::atomic<bool>      loading_{false};
    std::atomic<bool>      has_error_{false};
    mutable std::mutex     err_mutex_;
    std::string            last_error_;
    std::thread            worker_;
};
