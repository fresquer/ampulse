#include "MainWindow.hpp"
#include "../audio/AudioEngine.hpp"
#include "NAM/dsp.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>

#include <tinyfiledialogs.h>

#include <cstdio>
#include <cstring>

static void glfw_error_callback(int error, const char* description) {
    fprintf(stderr, "GLFW error %d: %s\n", error, description);
}

MainWindow::MainWindow(AppState& state, AudioEngine& engine)
    : state_(state), engine_(engine)
{
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit())
        throw std::runtime_error("GLFW: init falló");

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window_ = glfwCreateWindow(520, 320, "Guitar Hero — NAM + IR", nullptr, nullptr);
    if (!window_) {
        glfwTerminate();
        throw std::runtime_error("GLFW: no se pudo crear ventana");
    }

    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    std::snprintf(status_, sizeof(status_), "Sin modelo. Carga un .nam para empezar.");
}

MainWindow::~MainWindow() {
    // Retire current model before shutting down
    nam::DSP* old = state_.current_model.exchange(nullptr, std::memory_order_acq_rel);
    delete old;

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window_);
    glfwTerminate();
}

bool MainWindow::should_close() const {
    return glfwWindowShouldClose(window_);
}

void MainWindow::render_frame() {
    glfwPollEvents();

    tick_model_swap();

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    draw_ui();

    ImGui::Render();

    int w, h;
    glfwGetFramebufferSize(window_, &w, &h);
    glViewport(0, 0, w, h);
    glClearColor(0.1f, 0.1f, 0.1f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(window_);
}

void MainWindow::tick_model_swap() {
    nam::DSP* retired = nam_proc_.swap_pending(state_.current_model);
    if (retired) {
        delete retired;
        std::snprintf(status_, sizeof(status_), "Modelo cargado: %s", nam_path_.c_str());
    }
}

void MainWindow::draw_ui() {
    ImGui::SetNextWindowPos({0, 0});
    int w, h;
    glfwGetFramebufferSize(window_, &w, &h);
    ImGui::SetNextWindowSize({static_cast<float>(w), static_cast<float>(h)});
    ImGui::Begin("##main", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove     | ImGuiWindowFlags_NoScrollbar);

    ImGui::TextUnformatted("Guitar Hero  —  NAM + IR Host");
    ImGui::Separator();

    // — NAM model —
    ImGui::Text("Modelo NAM: %s", nam_path_.empty() ? "(ninguno)" : nam_path_.c_str());
    ImGui::SameLine();
    if (nam_proc_.is_loading()) {
        ImGui::TextDisabled("cargando...");
    } else if (ImGui::Button("Abrir .nam")) {
        static const char* filters[] = {"*.nam"};
        const char* pick = tinyfd_openFileDialog(
            "Cargar modelo NAM", "", 1, filters, "NAM model", 0);
        if (pick) {
            nam_path_ = pick;
            nam_proc_.load_async(nam_path_,
                static_cast<double>(engine_.sample_rate()));
            std::snprintf(status_, sizeof(status_), "Cargando %s...", pick);
        }
    }

    ImGui::Spacing();

    // — IR —
    ImGui::Text("IR: %s", ir_path_.empty() ? "(ninguno)" : ir_path_.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Abrir .wav")) {
        static const char* filters[] = {"*.wav", "*.WAV"};
        const char* pick = tinyfd_openFileDialog(
            "Cargar IR WAV", "", 2, filters, "WAV impulse response", 0);
        if (pick) {
            ir_path_ = pick;
            bool ok = engine_.ir_engine().load(
                ir_path_, engine_.sample_rate(), engine_.buffer_size());
            std::snprintf(status_, sizeof(status_),
                ok ? "IR cargado: %s" : "ERROR al cargar IR: %s", pick);
        }
    }

    bool ir_on = state_.ir_enabled.load(std::memory_order_relaxed);
    if (ImGui::Checkbox("IR activo", &ir_on))
        state_.ir_enabled.store(ir_on, std::memory_order_relaxed);

    ImGui::Spacing();
    ImGui::Separator();

    // — VU meters —
    float pi = state_.peak_in.load(std::memory_order_relaxed);
    float po = state_.peak_out.load(std::memory_order_relaxed);
    ImGui::Text("IN  "); ImGui::SameLine();
    ImGui::ProgressBar(pi,  {-1.f, 0.f}, "");
    ImGui::Text("OUT "); ImGui::SameLine();
    ImGui::ProgressBar(po, {-1.f, 0.f}, "");

    // Decay slowly for visual comfort
    state_.peak_in.store( pi  * 0.95f, std::memory_order_relaxed);
    state_.peak_out.store(po * 0.95f, std::memory_order_relaxed);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextWrapped("%s", status_);

    ImGui::Text("SR: %d Hz  |  Buffer: %d frames  |  %.1f ms",
        engine_.sample_rate(),
        engine_.buffer_size(),
        1000.0 * engine_.buffer_size() / engine_.sample_rate());

    ImGui::End();
}
