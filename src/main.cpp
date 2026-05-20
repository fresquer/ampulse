#include "app/AppState.hpp"
#include "audio/AudioEngine.hpp"
#include "ui/MainWindow.hpp"

#include <cstdio>
#include <stdexcept>

int main() {
    try {
        AppState    state;
        AudioEngine engine(state);
        MainWindow  window(state, engine);

        std::printf("guitar-hero  |  SR=%d Hz  |  buffer=%d frames\n",
            engine.sample_rate(), engine.buffer_size());
        std::printf("Conecta los puertos JACK con pw-jack o qpwgraph.\n");

        while (!window.should_close())
            window.render_frame();

    } catch (const std::exception& e) {
        std::fprintf(stderr, "Error fatal: %s\n", e.what());
        return 1;
    }
    return 0;
}
