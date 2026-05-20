#include "NAMProcessor.hpp"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"

NAMProcessor::~NAMProcessor() {
    if (worker_.joinable())
        worker_.join();

    nam::DSP* p = pending_.exchange(nullptr, std::memory_order_acq_rel);
    delete p;
}

void NAMProcessor::load_async(const std::string& path, double sample_rate) {
    if (worker_.joinable())
        worker_.join();

    loading_.store(true, std::memory_order_release);

    worker_ = std::thread([this, path, sample_rate]() {
        nam::DSP* model = nullptr;
        try {
            auto uptr = nam::get_dsp(std::filesystem::path(path));
            uptr->Reset(sample_rate, 4096);
            uptr->prewarm();
            model = uptr.release();
        } catch (...) {
            model = nullptr;
        }

        nam::DSP* old_pending = pending_.exchange(model, std::memory_order_acq_rel);
        delete old_pending;

        loading_.store(false, std::memory_order_release);
    });
}

nam::DSP* NAMProcessor::swap_pending(std::atomic<nam::DSP*>& dst) {
    nam::DSP* next = pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (!next) return nullptr;
    return dst.exchange(next, std::memory_order_acq_rel);
}
