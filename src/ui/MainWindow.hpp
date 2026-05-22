#pragma once
#include <string>
#include <vector>
#include "../app/AppState.hpp"
#include "../audio/NAMProcessor.hpp"
#include "NativeDialog.hpp"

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
    void apply_style();
    void draw_ui();
    void draw_audio_config();
    void tick_model_swap();
    void tick_dialogs();
    void tick_keyboard();

    void scan_folder(const std::string& dir, const std::string& ext,
                     std::vector<std::string>& out_files);
    void load_nam(int idx);
    void load_ir(int idx);
    void refresh_port_lists();
    void save_config() const;

    AppState&    state_;
    AudioEngine& engine_;
    NAMProcessor nam_proc_;
    GLFWwindow*  window_ = nullptr;

    // NAM
    std::string              nam_folder_;
    std::vector<std::string> nam_files_;
    int                      nam_sel_ = -1;

    // IR
    std::string              ir_folder_;
    std::vector<std::string> ir_files_;
    int                      ir_sel_  = -1;

    // UI state
    float  input_gain_db_  = 0.f;
    float  output_gain_db_ = 0.f;
    char   status_[256]{};

    // Audio config section
    bool                     show_audio_cfg_ = false;
    std::vector<std::string> avail_sources_;
    std::vector<std::string> avail_sinks_;

    // Peak hold
    float  peak_in_hold_  = 0.f;
    float  peak_out_hold_ = 0.f;
    double peak_in_time_  = 0.0;
    double peak_out_time_ = 0.0;

    NativeDialog dlg_nam_folder_;
    NativeDialog dlg_ir_folder_;
};
