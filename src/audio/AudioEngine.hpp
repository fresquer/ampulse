#pragma once
#include <jack/jack.h>
#include <vector>
#include "IREngine.hpp"
#include "../app/AppState.hpp"

class AudioEngine {
public:
    explicit AudioEngine(AppState& state);
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    int sample_rate() const { return sample_rate_; }
    int buffer_size() const { return buffer_size_; }

    IREngine& ir_engine() { return ir_engine_; }

private:
    static int process_callback(jack_nframes_t nframes, void* arg);

    AppState&          state_;
    jack_client_t*     client_   = nullptr;
    jack_port_t*       port_in_  = nullptr;
    jack_port_t*       port_out_ = nullptr;
    int                sample_rate_{48000};
    int                buffer_size_{128};
    std::vector<float> work_buf_;
    IREngine           ir_engine_;
};
