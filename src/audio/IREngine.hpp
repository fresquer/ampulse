#pragma once
#include <memory>
#include <string>

class Convproc;

class IREngine {
public:
    IREngine() = default;
    ~IREngine();

    bool load(const std::string& path, int sample_rate, int buffer_size);
    void process(const float* in, float* out, int n);
    bool is_loaded() const { return loaded_; }

private:
    void cleanup();

    Convproc* convproc_ = nullptr;
    bool      loaded_   = false;
};
