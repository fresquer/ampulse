#include "MainWindow.hpp"
#include "../audio/AudioEngine.hpp"
#include "../app/Config.hpp"
#include "NAM/dsp.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>

#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

// ── Color palette ─────────────────────────────────────────────────────────────
static constexpr ImVec4 kGreen      = {0.00f, 1.00f, 0.25f, 1.00f};  // #00FF40
static constexpr ImVec4 kGreenBright= {0.40f, 1.00f, 0.40f, 1.00f};  // hover
static constexpr ImVec4 kGreenDim   = {0.00f, 0.45f, 0.12f, 1.00f};  // inactive text
static constexpr ImVec4 kGreenDark  = {0.00f, 0.12f, 0.04f, 1.00f};  // button bg
static constexpr ImVec4 kGreenMid   = {0.00f, 0.22f, 0.07f, 1.00f};  // button hover bg
static constexpr ImVec4 kBg         = {0.01f, 0.03f, 0.01f, 1.00f};  // window bg
static constexpr ImVec4 kFrameBg    = {0.00f, 0.06f, 0.02f, 1.00f};  // input/frame bg
static constexpr ImVec4 kBorder     = {0.00f, 0.25f, 0.08f, 0.60f};
static constexpr ImVec4 kRed        = {1.00f, 0.10f, 0.10f, 1.00f};  // clip
static constexpr ImVec4 kYellow     = {0.90f, 0.85f, 0.00f, 1.00f};  // peak hold

static void glfw_error_callback(int error, const char* description) {
    fprintf(stderr, "GLFW error %d: %s\n", error, description);
}

static float to_db(float amp) {
    return amp > 1e-7f ? 20.f * std::log10(amp) : -140.f;
}

// ── Constructor ───────────────────────────────────────────────────────────────
MainWindow::MainWindow(AppState& state, AudioEngine& engine)
    : state_(state), engine_(engine)
{
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) throw std::runtime_error("GLFW: init falló");

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window_ = glfwCreateWindow(680, 340, "Ampulse", nullptr, nullptr);
    if (!window_) { glfwTerminate(); throw std::runtime_error("GLFW: ventana falló"); }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;

    apply_style();

    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Restore previous session
    auto cfg = Config::load();
    input_gain_db_  = cfg.input_gain_db;
    output_gain_db_ = cfg.output_gain_db;
    state_.input_gain_db.store(input_gain_db_,   std::memory_order_relaxed);
    state_.output_gain_db.store(output_gain_db_,  std::memory_order_relaxed);
    if (!cfg.nam_folder.empty() && std::filesystem::is_directory(cfg.nam_folder)) {
        nam_folder_ = cfg.nam_folder;
        scan_folder(nam_folder_, ".nam", nam_files_);
    }
    if (!cfg.ir_folder.empty() && std::filesystem::is_directory(cfg.ir_folder)) {
        ir_folder_ = cfg.ir_folder;
        scan_folder(ir_folder_, ".wav", ir_files_);
    }

    engine_.restore_connections(cfg.input_ports, cfg.output_ports);

    if (!nam_folder_.empty())
        std::snprintf(status_, sizeof(status_),
            "// restored: %zu NAM  %zu IR", nam_files_.size(), ir_files_.size());
    else
        std::snprintf(status_, sizeof(status_), "// ready — selecciona una carpeta NAM");
}

MainWindow::~MainWindow() {
    save_config();

    nam::DSP* old = state_.current_model.exchange(nullptr, std::memory_order_acq_rel);
    delete old;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window_);
    glfwTerminate();
}

void MainWindow::apply_style() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();

    s.WindowRounding    = 0.f;
    s.FrameRounding     = 2.f;
    s.ScrollbarRounding = 2.f;
    s.GrabRounding      = 2.f;
    s.TabRounding       = 2.f;
    s.WindowBorderSize  = 1.f;
    s.FrameBorderSize   = 1.f;
    s.ItemSpacing       = {8, 6};
    s.FramePadding      = {6, 4};

    auto* c = s.Colors;
    c[ImGuiCol_WindowBg]          = kBg;
    c[ImGuiCol_ChildBg]           = kBg;
    c[ImGuiCol_PopupBg]           = kBg;
    c[ImGuiCol_Border]            = kBorder;
    c[ImGuiCol_BorderShadow]      = {0,0,0,0};
    c[ImGuiCol_FrameBg]           = kFrameBg;
    c[ImGuiCol_FrameBgHovered]    = kGreenDark;
    c[ImGuiCol_FrameBgActive]     = kGreenMid;
    c[ImGuiCol_TitleBg]           = kBg;
    c[ImGuiCol_TitleBgActive]     = kGreenDark;
    c[ImGuiCol_MenuBarBg]         = kGreenDark;
    c[ImGuiCol_ScrollbarBg]       = kBg;
    c[ImGuiCol_ScrollbarGrab]     = kGreenDim;
    c[ImGuiCol_ScrollbarGrabHovered]= kGreenMid;
    c[ImGuiCol_ScrollbarGrabActive] = kGreen;
    c[ImGuiCol_CheckMark]         = kGreen;
    c[ImGuiCol_SliderGrab]        = kGreen;
    c[ImGuiCol_SliderGrabActive]  = kGreenBright;
    c[ImGuiCol_Button]            = kGreenDark;
    c[ImGuiCol_ButtonHovered]     = kGreenMid;
    c[ImGuiCol_ButtonActive]      = {0.f, 0.35f, 0.1f, 1.f};
    c[ImGuiCol_Header]            = kGreenDark;
    c[ImGuiCol_HeaderHovered]     = kGreenMid;
    c[ImGuiCol_HeaderActive]      = {0.f, 0.35f, 0.1f, 1.f};
    c[ImGuiCol_Separator]         = kBorder;
    c[ImGuiCol_SeparatorHovered]  = kGreenDim;
    c[ImGuiCol_SeparatorActive]   = kGreen;
    c[ImGuiCol_ResizeGrip]        = kGreenDark;
    c[ImGuiCol_ResizeGripHovered] = kGreenMid;
    c[ImGuiCol_ResizeGripActive]  = kGreen;
    c[ImGuiCol_PlotLines]         = kGreen;
    c[ImGuiCol_PlotHistogram]     = kGreen;
    c[ImGuiCol_PlotHistogramHovered]= kGreenBright;
    c[ImGuiCol_TableBorderLight]  = kBorder;
    c[ImGuiCol_TableBorderStrong] = kGreenDim;
    c[ImGuiCol_Text]              = kGreen;
    c[ImGuiCol_TextDisabled]      = kGreenDim;
    c[ImGuiCol_TextSelectedBg]    = {0.f, 0.4f, 0.1f, 0.4f};
    c[ImGuiCol_NavHighlight]      = kGreen;
    c[ImGuiCol_Tab]               = kGreenDark;
    c[ImGuiCol_TabHovered]        = kGreenMid;
    c[ImGuiCol_TabActive]         = {0.f, 0.3f, 0.09f, 1.f};
}

// ── Main loop ─────────────────────────────────────────────────────────────────
bool MainWindow::should_close() const { return glfwWindowShouldClose(window_); }

void MainWindow::render_frame() {
    glfwPollEvents();
    tick_model_swap();
    tick_dialogs();
    tick_keyboard();

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    draw_ui();
    if (show_audio_cfg_) draw_audio_config();

    ImGui::Render();
    int w, h;
    glfwGetFramebufferSize(window_, &w, &h);
    glViewport(0, 0, w, h);
    glClearColor(kBg.x, kBg.y, kBg.z, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window_);
}

// ── Ticks ─────────────────────────────────────────────────────────────────────
void MainWindow::tick_model_swap() {
    if (nam_proc_.has_error()) {
        std::snprintf(status_, sizeof(status_),
            "// ERROR: %s", nam_proc_.last_error().c_str());
        return;
    }
    if (nam_proc_.swap_pending(state_.current_model) && nam_sel_ >= 0)
        std::snprintf(status_, sizeof(status_),
            "// loaded: %s", nam_files_[nam_sel_].c_str());
}

void MainWindow::tick_dialogs() {
    dlg_nam_folder_.poll([&](const std::string& p) {
        if (p.empty()) return;
        nam_folder_ = p;
        scan_folder(nam_folder_, ".nam", nam_files_);
        nam_sel_ = -1;
        std::snprintf(status_, sizeof(status_),
            "// %zu model(s) found", nam_files_.size());
        save_config();
    });
    dlg_ir_folder_.poll([&](const std::string& p) {
        if (p.empty()) return;
        ir_folder_ = p;
        scan_folder(ir_folder_, ".wav", ir_files_);
        ir_sel_ = -1;
        std::snprintf(status_, sizeof(status_),
            "// %zu IR(s) found", ir_files_.size());
        save_config();
    });
}

void MainWindow::tick_keyboard() {
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)  && !nam_files_.empty() && !nam_proc_.is_loading())
        load_nam((nam_sel_ <= 0 ? (int)nam_files_.size() : nam_sel_) - 1);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && !nam_files_.empty() && !nam_proc_.is_loading())
        load_nam((nam_sel_ + 1) % (int)nam_files_.size());
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)  && !ir_files_.empty())
        load_ir((ir_sel_ + 1) % (int)ir_files_.size());
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)    && !ir_files_.empty())
        load_ir((ir_sel_ <= 0 ? (int)ir_files_.size() : ir_sel_) - 1);
    if (ImGui::IsKeyPressed(ImGuiKey_Space))
        state_.bypassed.store(!state_.bypassed.load(std::memory_order_relaxed),
                              std::memory_order_relaxed);
}

// ── Data helpers ──────────────────────────────────────────────────────────────
void MainWindow::scan_folder(const std::string& dir, const std::string& ext,
                              std::vector<std::string>& out) {
    out.clear();
    std::error_code ec;
    for (auto& de : std::filesystem::directory_iterator(dir, ec)) {
        if (!de.is_regular_file(ec)) continue;
        if (de.path().extension() != ext) continue;
        out.push_back(de.path().filename().string());
    }
    std::sort(out.begin(), out.end());
}

void MainWindow::load_nam(int idx) {
    if (idx < 0 || idx >= (int)nam_files_.size()) return;
    nam_sel_ = idx;
    auto path = (std::filesystem::path(nam_folder_) / nam_files_[idx]).string();
    nam_proc_.load_async(path, static_cast<double>(engine_.sample_rate()));
    std::snprintf(status_, sizeof(status_), "// loading: %s", nam_files_[idx].c_str());
}

void MainWindow::load_ir(int idx) {
    if (idx < 0 || idx >= (int)ir_files_.size()) return;
    ir_sel_ = idx;
    auto path = (std::filesystem::path(ir_folder_) / ir_files_[idx]).string();
    bool ok = engine_.ir_engine().load(path, engine_.sample_rate(), engine_.buffer_size());
    std::snprintf(status_, sizeof(status_),
        ok ? "// IR: %s" : "// IR ERROR: %s", ir_files_[idx].c_str());
}

// ── Config / ports ────────────────────────────────────────────────────────────

void MainWindow::save_config() const {
    Config cfg;
    cfg.nam_folder     = nam_folder_;
    cfg.ir_folder      = ir_folder_;
    cfg.input_gain_db  = input_gain_db_;
    cfg.output_gain_db = output_gain_db_;
    cfg.input_ports    = engine_.connected_sources();
    cfg.output_ports   = engine_.connected_sinks();
    cfg.save();
}

void MainWindow::refresh_port_lists() {
    avail_sources_ = engine_.available_sources();
    avail_sinks_   = engine_.available_sinks();
}

static void draw_port_label(const std::string& port) {
    size_t colon = port.find(':');
    if (colon == std::string::npos) {
        ImGui::TextUnformatted(port.c_str());
        return;
    }
    ImGui::TextColored(kGreenDim, "%.*s:", (int)colon, port.c_str());
    ImGui::SameLine(0, 0);
    ImGui::TextUnformatted(port.c_str() + colon + 1);
}

void MainWindow::draw_audio_config() {
    ImGui::SetNextWindowSize({460, 240}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Audio I/O", &show_audio_cfg_, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    float avail  = ImGui::GetContentRegionAvail().x;
    float col_w  = (avail - 8.f) * 0.5f;
    float list_h = 120.f;

    // Header row: SOURCE label | SINK label | [REFRESH] button
    ImGui::TextColored(kGreenDim, "  SOURCE");
    ImGui::SameLine(col_w + 12.f);
    ImGui::TextColored(kGreenDim, "  SINK");
    ImGui::SameLine(avail - 80.f);
    if (ImGui::SmallButton("[REFRESH]")) refresh_port_lists();

    auto connected_src = engine_.connected_sources();
    auto connected_snk = engine_.connected_sinks();

    // Source list
    ImGui::BeginChild("##src_list", {col_w, list_h}, true);
    if (avail_sources_.empty()) {
        ImGui::TextColored(kGreenDim, "  (no ports)");
    } else {
        for (int i = 0; i < (int)avail_sources_.size(); ++i) {
            const auto& port = avail_sources_[i];
            bool checked = std::find(connected_src.begin(), connected_src.end(), port)
                           != connected_src.end();
            bool prev = checked;
            ImGui::PushID(i);
            ImGui::Checkbox("##c", &checked);
            ImGui::SameLine();
            draw_port_label(port);
            ImGui::PopID();
            if (checked != prev) {
                engine_.connect_source(port, checked);
                save_config();
            }
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Sink list
    ImGui::BeginChild("##snk_list", {col_w, list_h}, true);
    if (avail_sinks_.empty()) {
        ImGui::TextColored(kGreenDim, "  (no ports)");
    } else {
        for (int i = 0; i < (int)avail_sinks_.size(); ++i) {
            const auto& port = avail_sinks_[i];
            bool checked = std::find(connected_snk.begin(), connected_snk.end(), port)
                           != connected_snk.end();
            bool prev = checked;
            ImGui::PushID(i + 1000);
            ImGui::Checkbox("##c", &checked);
            ImGui::SameLine();
            draw_port_label(port);
            ImGui::PopID();
            if (checked != prev) {
                engine_.connect_sink(port, checked);
                save_config();
            }
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

// ── Draw ──────────────────────────────────────────────────────────────────────
void MainWindow::draw_ui() {
    ImGui::SetNextWindowPos({0, 0});
    int w, h;
    glfwGetFramebufferSize(window_, &w, &h);
    ImGui::SetNextWindowSize({(float)w, (float)h});
    ImGui::Begin("##root", nullptr,
        ImGuiWindowFlags_NoTitleBar  | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove      | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_MenuBar);

    // ── Menu bar ────────────────────────────────────────────────────────────
    if (ImGui::BeginMenuBar()) {
        ImGui::TextColored(kGreenBright, "AMPULSE");
        ImGui::TextDisabled(" //");
        ImGui::TextDisabled(" NAM+IR HOST");
        ImGui::SetCursorPosX((float)w - 200);
        ImGui::TextDisabled("SR:%d  buf:%d  %.1fms",
            engine_.sample_rate(), engine_.buffer_size(),
            1000.0 * engine_.buffer_size() / engine_.sample_rate());
        ImGui::EndMenuBar();
    }

    float content_w = ImGui::GetContentRegionAvail().x;
    const char* home = getenv("HOME") ? getenv("HOME") : "/";

    // Helper: draws one selector row.
    // When no folder is set → full-width "[ OPEN ... ]" button.
    // When folder is set    → [<] name [>] counter [DIR]
    auto draw_row = [&](const char* tag,          // "NAM" / "IR "
                        const char* open_label,   // button text when empty
                        std::string& folder,
                        std::vector<std::string>& files,
                        int& sel,
                        NativeDialog& dlg,
                        bool loading,
                        auto on_prev, auto on_next) // lambdas
    {
        ImGui::Spacing();
        if (folder.empty()) {
            // ── No folder: prominent full-width button ──
            ImGui::TextColored(kGreenDim, "%s", tag);
            ImGui::SameLine(50);
            if (dlg.is_running()) ImGui::BeginDisabled();
            if (ImGui::Button(open_label, {content_w - 50, 0}))
                dlg.open_folder(home);
            if (dlg.is_running()) ImGui::EndDisabled();
        } else {
            // ── Folder set: navigator ──
            ImGui::TextColored(kGreenDim, "%s", tag);
            ImGui::SameLine(50);

            bool disabled = files.empty() || loading;
            if (disabled) ImGui::BeginDisabled();
            if (ImGui::Button(("< ##" + std::string(tag)).c_str()))
                on_prev();
            ImGui::SameLine();

            // name field
            {
                float name_w = content_w - 50 - 30 - 30 - 55 - 50;
                ImGui::SetNextItemWidth(name_w);
                char buf[256];
                if (files.empty())
                    std::snprintf(buf, sizeof(buf), "  (no .nam files found)");
                else if (sel < 0)
                    std::snprintf(buf, sizeof(buf), "  --- pick one ---");
                else
                    std::snprintf(buf, sizeof(buf), "  %s", files[sel].c_str());
                ImGui::PushStyleColor(ImGuiCol_FrameBg, kFrameBg);
                ImGui::InputText(("##name_" + std::string(tag)).c_str(),
                    buf, sizeof(buf), ImGuiInputTextFlags_ReadOnly);
                ImGui::PopStyleColor();
            }
            ImGui::SameLine();

            if (ImGui::Button((("> ##") + std::string(tag) + "n").c_str()))
                on_next();
            if (disabled) ImGui::EndDisabled();

            // counter
            ImGui::SameLine();
            if (!files.empty()) {
                char cnt[12];
                std::snprintf(cnt, sizeof(cnt), "%02d/%02d",
                    sel < 0 ? 0 : sel + 1, (int)files.size());
                ImGui::TextColored(kGreenDim, "%s", cnt);
            }

            // [DIR] change folder
            ImGui::SameLine();
            if (dlg.is_running()) ImGui::BeginDisabled();
            if (ImGui::SmallButton(("[DIR]##" + std::string(tag)).c_str()))
                dlg.open_folder(folder);
            if (dlg.is_running()) ImGui::EndDisabled();

            // loading spinner
            if (loading) {
                int dots = (int)(glfwGetTime() * 4) % 4;
                char spin[6]; std::snprintf(spin, sizeof(spin), "%.*s", dots + 1, "....");
                ImGui::SameLine(); ImGui::TextColored(kGreenDim, "%s", spin);
            }
        }
    };

    // ── NAM row ──────────────────────────────────────────────────────────────
    draw_row("NAM", "[ + SELECT NAM FOLDER ]",
        nam_folder_, nam_files_, nam_sel_, dlg_nam_folder_,
        nam_proc_.is_loading(),
        [&]{ load_nam((nam_sel_ <= 0 ? (int)nam_files_.size() : nam_sel_) - 1); },
        [&]{ load_nam((nam_sel_ + 1) % (int)nam_files_.size()); });

    // ── IR row ───────────────────────────────────────────────────────────────
    draw_row("IR ", "[ + SELECT IR  FOLDER ]",
        ir_folder_, ir_files_, ir_sel_, dlg_ir_folder_,
        false,
        [&]{ load_ir((ir_sel_ <= 0 ? (int)ir_files_.size() : ir_sel_) - 1); },
        [&]{ load_ir((ir_sel_ + 1) % (int)ir_files_.size()); });

    // IR on/off — solo visible si hay carpeta
    if (!ir_folder_.empty()) {
        ImGui::SameLine();
        bool ir_on = state_.ir_enabled.load(std::memory_order_relaxed);
        ImGui::PushStyleColor(ImGuiCol_CheckMark, ir_on ? kGreen : kGreenDim);
        if (ImGui::Checkbox("##iron", &ir_on))
            state_.ir_enabled.store(ir_on, std::memory_order_relaxed);
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("IR on/off");
    }

    // ── Controls row ─────────────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Bypass button
    bool bypassed = state_.bypassed.load(std::memory_order_relaxed);
    if (bypassed)
        ImGui::PushStyleColor(ImGuiCol_Button, {0.4f, 0.05f, 0.05f, 1.f});
    else
        ImGui::PushStyleColor(ImGuiCol_Button, kGreenDark);

    float bypass_w = 100.f;
    if (ImGui::Button(bypassed ? "[ BYPASS ]" : "[ LIVE   ]", {bypass_w, 0}))
        state_.bypassed.store(!bypassed, std::memory_order_relaxed);
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Space to toggle");

    // Input gain
    ImGui::SameLine(bypass_w + 24);
    ImGui::TextColored(kGreenDim, "IN");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    if (ImGui::SliderFloat("##ing", &input_gain_db_, -20.f, 20.f, "%.1f dB"))
        state_.input_gain_db.store(input_gain_db_, std::memory_order_relaxed);

    // Output gain
    ImGui::SameLine();
    ImGui::TextColored(kGreenDim, "OUT");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130);
    if (ImGui::SliderFloat("##outg", &output_gain_db_, -20.f, 20.f, "%.1f dB"))
        state_.output_gain_db.store(output_gain_db_, std::memory_order_relaxed);

    // Audio config toggle
    ImGui::SameLine();
    if (show_audio_cfg_)
        ImGui::PushStyleColor(ImGuiCol_Button, {0.f, 0.30f, 0.09f, 1.f});
    else
        ImGui::PushStyleColor(ImGuiCol_Button, kGreenDark);
    if (ImGui::SmallButton("[AUDIO]")) {
        show_audio_cfg_ = !show_audio_cfg_;
        if (show_audio_cfg_) refresh_port_lists();
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Configurar puertos JACK");

    // ── VU meters ────────────────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    double now = glfwGetTime();
    constexpr float kPeakHoldSec  = 2.5f;
    constexpr float kPeakDecayDb  = 0.3f;   // dB per frame decay after hold
    constexpr float kMinDb        = -60.f;

    auto draw_meter = [&](const char* label, float amp, float& hold, double& hold_time) {
        float db   = to_db(amp);
        float norm = std::max(0.f, (db - kMinDb) / (-kMinDb)); // 0..1

        // Peak hold logic
        if (db >= hold) { hold = db; hold_time = now; }
        else if (now - hold_time > kPeakHoldSec) hold -= kPeakDecayDb;

        float hold_norm = std::max(0.f, (hold - kMinDb) / (-kMinDb));
        bool  clipping  = amp >= 1.f;

        ImGui::TextColored(kGreenDim, "%s", label);
        ImGui::SameLine(40);

        float bar_w = content_w - 40 - 80;
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float  bh  = ImGui::GetFrameHeight();

        // background
        ImGui::GetWindowDrawList()->AddRectFilled(
            pos, {pos.x + bar_w, pos.y + bh}, IM_COL32(0, 15, 5, 255));

        // bar color: green → yellow → red
        ImU32 bar_col;
        if (db > -3.f)       bar_col = IM_COL32(255, 30,  30,  255);
        else if (db > -12.f) bar_col = IM_COL32(200, 200, 0,   255);
        else                 bar_col = IM_COL32(0,   210, 60,  255);

        ImGui::GetWindowDrawList()->AddRectFilled(
            pos, {pos.x + bar_w * norm, pos.y + bh}, bar_col);

        // peak hold tick
        if (hold > kMinDb) {
            ImU32 tick_col = (hold > -3.f)
                ? IM_COL32(255, 80, 80, 255)
                : IM_COL32(220, 220, 0, 255);
            float px = pos.x + bar_w * hold_norm;
            ImGui::GetWindowDrawList()->AddLine(
                {px, pos.y}, {px, pos.y + bh}, tick_col, 2.f);
        }

        // border
        ImGui::GetWindowDrawList()->AddRect(
            pos, {pos.x + bar_w, pos.y + bh},
            IM_COL32(0, 60, 20, 180));

        // advance cursor past the drawn area
        ImGui::Dummy({bar_w, bh});
        ImGui::SameLine();

        // dBFS readout
        char dbstr[16];
        if (db < kMinDb + 1.f) std::snprintf(dbstr, sizeof(dbstr), " -inf");
        else                   std::snprintf(dbstr, sizeof(dbstr), "%5.1f", db);

        if (clipping) ImGui::TextColored(kRed,    "%s dBFS CLIP", dbstr);
        else          ImGui::TextColored(kGreenDim,"%s dBFS", dbstr);
    };

    float pi = state_.peak_in.load(std::memory_order_relaxed);
    float po = state_.peak_out.load(std::memory_order_relaxed);
    draw_meter("IN ", pi, peak_in_hold_,  peak_in_time_);
    draw_meter("OUT", po, peak_out_hold_, peak_out_time_);

    // smooth decay
    state_.peak_in.store( pi * 0.88f, std::memory_order_relaxed);
    state_.peak_out.store(po * 0.88f, std::memory_order_relaxed);

    // ── Status line ──────────────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(kGreenDim, "%s", status_);

    ImGui::TextColored({0.f, 0.2f, 0.07f, 1.f},
        "←/→ cycle NAM   ↑/↓ cycle IR   SPACE bypass");

    ImGui::End();
}
