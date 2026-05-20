#pragma once
#include <string>
#include "../app/AppState.hpp"
#include "../audio/NAMProcessor.hpp"

struct GLFWwindow;
class AudioEngine;

class MainWindow {
public:
    MainWindow(AppState& state, AudioEngine& engine);
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool should_close() const;
    void render_frame();

private:
    void draw_ui();
    void tick_model_swap();

    AppState&     state_;
    AudioEngine&  engine_;
    NAMProcessor  nam_proc_;
    GLFWwindow*   window_ = nullptr;

    std::string   nam_path_;
    std::string   ir_path_;
    char          status_[256]{};
};
