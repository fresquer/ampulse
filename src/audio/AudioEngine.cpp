#include "AudioEngine.hpp"
#include "NAM/dsp.h"
#include <stdexcept>
#include <algorithm>
#include <cmath>
#include <string>

static inline float db_to_linear(float db) {
    return std::pow(10.f, db / 20.f);
}

AudioEngine::AudioEngine(AppState& state) : state_(state) {
    client_ = jack_client_open("ampulse", JackNullOption, nullptr);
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

    // Peak input (before any processing)
    float pi = 0.f;
    for (jack_nframes_t i = 0; i < nframes; ++i)
        pi = std::max(pi, std::abs(in[i]));
    e->state_.peak_in.store(pi, std::memory_order_relaxed);

    // Bypass: passthrough sin tocar nada
    if (e->state_.bypassed.load(std::memory_order_relaxed)) {
        std::copy(in, in + nframes, out);
        e->state_.peak_out.store(pi, std::memory_order_relaxed);
        return 0;
    }

    // Input gain
    float in_gain = db_to_linear(e->state_.input_gain_db.load(std::memory_order_relaxed));
    for (jack_nframes_t i = 0; i < nframes; ++i)
        e->work_buf_[i] = in[i] * in_gain;

    // NAM
    if (auto* model = e->state_.current_model.load(std::memory_order_acquire)) {
        NAM_SAMPLE* in_ch[]  = { e->work_buf_.data() };
        NAM_SAMPLE* out_ch[] = { e->work_buf_.data() };
        model->process(in_ch, out_ch, static_cast<int>(nframes));
    }

    // IR convolution or passthrough
    if (e->state_.ir_enabled.load(std::memory_order_relaxed) && e->ir_engine_.is_loaded())
        e->ir_engine_.process(e->work_buf_.data(), out, static_cast<int>(nframes));
    else
        std::copy(e->work_buf_.begin(), e->work_buf_.begin() + nframes, out);

    // Output gain
    float out_gain = db_to_linear(e->state_.output_gain_db.load(std::memory_order_relaxed));
    for (jack_nframes_t i = 0; i < nframes; ++i)
        out[i] *= out_gain;

    // Peak output
    float po = 0.f;
    for (jack_nframes_t i = 0; i < nframes; ++i)
        po = std::max(po, std::abs(out[i]));
    e->state_.peak_out.store(po, std::memory_order_relaxed);

    return 0;
}

// ── Port management ───────────────────────────────────────────────────────────

static std::vector<std::string> to_vec(const char** pp) {
    std::vector<std::string> v;
    if (!pp) return v;
    for (int i = 0; pp[i]; ++i) v.emplace_back(pp[i]);
    jack_free((void*)pp);
    return v;
}

std::vector<std::string> AudioEngine::available_sources() const {
    // Ports that output audio — i.e. can feed our input
    auto v = to_vec(jack_get_ports(client_, nullptr, nullptr, JackPortIsOutput));
    std::string own = jack_port_name(port_out_);
    v.erase(std::remove(v.begin(), v.end(), own), v.end());
    return v;
}

std::vector<std::string> AudioEngine::available_sinks() const {
    // Ports that accept audio — i.e. can receive our output
    auto v = to_vec(jack_get_ports(client_, nullptr, nullptr, JackPortIsInput));
    std::string own = jack_port_name(port_in_);
    v.erase(std::remove(v.begin(), v.end(), own), v.end());
    return v;
}

std::vector<std::string> AudioEngine::connected_sources() const {
    return to_vec(jack_port_get_connections(port_in_));
}

std::vector<std::string> AudioEngine::connected_sinks() const {
    return to_vec(jack_port_get_connections(port_out_));
}

void AudioEngine::connect_source(const std::string& port, bool do_connect) {
    std::string our_in = jack_port_name(port_in_);
    if (do_connect) jack_connect   (client_, port.c_str(), our_in.c_str());
    else            jack_disconnect(client_, port.c_str(), our_in.c_str());
}

void AudioEngine::connect_sink(const std::string& port, bool do_connect) {
    std::string our_out = jack_port_name(port_out_);
    if (do_connect) jack_connect   (client_, our_out.c_str(), port.c_str());
    else            jack_disconnect(client_, our_out.c_str(), port.c_str());
}

void AudioEngine::restore_connections(const std::vector<std::string>& sources,
                                       const std::vector<std::string>& sinks) {
    for (const auto& s : sources) connect_source(s, true);
    for (const auto& s : sinks)   connect_sink  (s, true);
}
