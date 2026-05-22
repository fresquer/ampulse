#pragma once
#include <jack/jack.h>
#include <string>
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

    // Port management (safe to call from any thread)
    std::vector<std::string> available_sources() const;
    std::vector<std::string> available_sinks()   const;
    std::vector<std::string> connected_sources() const;
    std::vector<std::string> connected_sinks()   const;
    void connect_source(const std::string& port, bool do_connect);
    void connect_sink  (const std::string& port, bool do_connect);
    void restore_connections(const std::vector<std::string>& sources,
                             const std::vector<std::string>& sinks);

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
