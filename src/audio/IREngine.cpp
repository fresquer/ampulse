#include "IREngine.hpp"
#include <zita-convolver.h>
#include <sndfile.h>
#include <vector>
#include <algorithm>
#include <cstring>

IREngine::~IREngine() {
    cleanup();
}

void IREngine::cleanup() {
    if (convproc_) {
        convproc_->stop_process();
        convproc_->cleanup();
        delete convproc_;
        convproc_ = nullptr;
    }
    loaded_ = false;
}

bool IREngine::load(const std::string& path, int sample_rate, int buffer_size) {
    SF_INFO info{};
    SNDFILE* f = sf_open(path.c_str(), SFM_READ, &info);
    if (!f) return false;

    // Only mono IRs for now (take first channel if stereo)
    std::vector<float> raw(info.frames * info.channels);
    sf_readf_float(f, raw.data(), info.frames);
    sf_close(f);

    // Downmix to mono if needed
    std::vector<float> ir(info.frames);
    if (info.channels == 1) {
        ir = raw;
    } else {
        for (sf_count_t i = 0; i < info.frames; ++i) {
            float sum = 0.f;
            for (int ch = 0; ch < info.channels; ++ch)
                sum += raw[i * info.channels + ch];
            ir[i] = sum / static_cast<float>(info.channels);
        }
    }

    // TODO: resample if info.samplerate != sample_rate

    cleanup();
    convproc_ = new Convproc();

    // configure(ninp, nout, maxsize, quantum, minpart, maxpart, density)
    int ret = convproc_->configure(
        1, 1,
        static_cast<uint32_t>(ir.size()),
        static_cast<uint32_t>(buffer_size),
        static_cast<uint32_t>(buffer_size),
        Convproc::MAXPART,
        0.f);

    if (ret != 0) {
        delete convproc_;
        convproc_ = nullptr;
        return false;
    }

    convproc_->impdata_create(0, 0, 1, ir.data(), 0, static_cast<int32_t>(ir.size()));
    convproc_->start_process(SCHED_FIFO, 70);
    loaded_ = true;
    return true;
}

void IREngine::process(const float* in, float* out, int n) {
    float* inp = convproc_->inpdata(0);
    std::copy(in, in + n, inp);
    convproc_->process(false);
    const float* outp = convproc_->outdata(0);
    std::copy(outp, outp + n, out);
}
