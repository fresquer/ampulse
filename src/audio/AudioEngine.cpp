#include "AudioEngine.hpp"
#include "NAM/dsp.h"
#include <stdexcept>
#include <algorithm>
#include <cmath>

AudioEngine::AudioEngine(AppState& state) : state_(state) {
    client_ = jack_client_open("guitar-hero", JackNullOption, nullptr);
    if (!client_)
        throw std::runtime_error("JACK: no se pudo abrir cliente (¿pipewire-jack activo?)");

    sample_rate_ = static_cast<int>(jack_get_sample_rate(client_));
    buffer_size_ = static_cast<int>(jack_get_buffer_size(client_));
    work_buf_.resize(buffer_size_);

    port_in_  = jack_port_register(client_, "in",  JACK_DEFAULT_AUDIO_TYPE, JackPortIsInput,  0);
    port_out_ = jack_port_register(client_, "out", JACK_DEFAULT_AUDIO_TYPE, JackPortIsOutput, 0);
    if (!port_in_ || !port_out_)
        throw std::runtime_error("JACK: no se pudo registrar puertos");

    jack_set_process_callback(client_, process_callback, this);

    if (jack_activate(client_) != 0)
        throw std::runtime_error("JACK: no se pudo activar cliente");
}

AudioEngine::~AudioEngine() {
    if (client_) {
        jack_deactivate(client_);
        jack_client_close(client_);
    }
}

int AudioEngine::process_callback(jack_nframes_t nframes, void* arg) {
    auto* e = static_cast<AudioEngine*>(arg);

    const float* in  = static_cast<const float*>(jack_port_get_buffer(e->port_in_,  nframes));
    float*       out = static_cast<float*>(jack_port_get_buffer(e->port_out_, nframes));

    // 1. NAM — process direct from JACK in → work_buf (lock-free model swap)
    if (auto* model = e->state_.current_model.load(std::memory_order_acquire)) {
        // NAM_SAMPLE is float (NAM_SAMPLE_FLOAT defined); channel-pointer API
        NAM_SAMPLE* in_ch[]  = { const_cast<NAM_SAMPLE*>(in) };
        NAM_SAMPLE* out_ch[] = { e->work_buf_.data() };
        model->process(in_ch, out_ch, static_cast<int>(nframes));
    } else {
        // No model: passthrough to work_buf
        std::copy(in, in + nframes, e->work_buf_.data());
    }

    // 2. IR convolution or passthrough
    if (e->state_.ir_enabled.load(std::memory_order_relaxed) && e->ir_engine_.is_loaded())
        e->ir_engine_.process(e->work_buf_.data(), out, static_cast<int>(nframes));
    else
        std::copy(e->work_buf_.begin(), e->work_buf_.begin() + nframes, out);

    // 3. Peak meters — relaxed; occasional tear acceptable
    float pi = 0.f, po = 0.f;
    for (jack_nframes_t i = 0; i < nframes; ++i) {
        pi = std::max(pi, std::abs(in[i]));
        po = std::max(po, std::abs(out[i]));
    }
    e->state_.peak_in.store(pi,  std::memory_order_relaxed);
    e->state_.peak_out.store(po, std::memory_order_relaxed);

    return 0;
}
