#include "NAMProcessor.hpp"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include <stdexcept>

NAMProcessor::~NAMProcessor() {
    if (worker_.joinable())
        worker_.join();
    nam::DSP* p = pending_.exchange(nullptr, std::memory_order_acq_rel);
    delete p;
}

void NAMProcessor::load_async(const std::string& path, double sample_rate) {
    if (worker_.joinable())
        worker_.join();

    has_error_.store(false, std::memory_order_relaxed);
    loading_.store(true, std::memory_order_release);

    worker_ = std::thread([this, path, sample_rate]() {
        nam::DSP* model = nullptr;
        std::string err;
        try {
            auto uptr = nam::get_dsp(std::filesystem::path(path));
            uptr->Reset(sample_rate, 4096);
            uptr->prewarm();
            model = uptr.release();
        } catch (const std::exception& e) {
            err = e.what();
        } catch (...) {
            err = "error desconocido al cargar el modelo";
        }

        if (!err.empty()) {
            std::lock_guard<std::mutex> g(err_mutex_);
            last_error_ = err;
            has_error_.store(true, std::memory_order_release);
        }

        nam::DSP* old = pending_.exchange(model, std::memory_order_acq_rel);
        delete old;

        loading_.store(false, std::memory_order_release);
    });
}

bool NAMProcessor::swap_pending(std::atomic<nam::DSP*>& dst) {
    nam::DSP* next = pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (!next) return false;

    nam::DSP* old = dst.exchange(next, std::memory_order_acq_rel);
    delete old; // GUI thread — safe
    return true;
}
