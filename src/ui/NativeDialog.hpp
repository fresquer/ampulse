#pragma once
#include <atomic>
#include <string>
#include <thread>
#include <functional>

// Abre un diálogo nativo (zenity/kdialog) en un hilo separado.
// El GUI no se bloquea. Llama a on_result(path) en el hilo worker
// cuando el usuario confirma; on_result("") si cancela.
//
// Uso:
//   NativeDialog dlg;
//   if (ImGui::Button("Abrir")) dlg.open_file("/home", "*.nam", "Modelo NAM");
//   dlg.poll([&](const std::string& p){ if (!p.empty()) load(p); });
class NativeDialog {
public:
    enum class Kind { File, Folder };

    ~NativeDialog() {
        if (worker_.joinable())
            worker_.detach(); // no bloqueamos al cerrar
    }

    void open_file(const std::string& start_dir,
                   const std::string& filter,      // e.g. "*.nam"
                   const std::string& title = "Abrir") {
        launch(Kind::File, start_dir, filter, title);
    }

    void open_folder(const std::string& start_dir,
                     const std::string& title = "Seleccionar carpeta") {
        launch(Kind::Folder, start_dir, "", title);
    }

    bool is_running() const { return running_.load(std::memory_order_relaxed); }

    // Llama a cb(path) si hay resultado nuevo. Devuelve true si hubo resultado.
    // Llamar desde el hilo GUI cada frame.
    bool poll(const std::function<void(const std::string&)>& cb) {
        if (!ready_.load(std::memory_order_acquire)) return false;
        ready_.store(false, std::memory_order_relaxed);
        if (worker_.joinable()) worker_.join();
        cb(result_);
        return true;
    }

private:
    void launch(Kind kind, const std::string& start, const std::string& filter,
                const std::string& title) {
        if (running_.load(std::memory_order_relaxed)) return;
        if (worker_.joinable()) worker_.join();
        result_.clear();
        running_.store(true,  std::memory_order_release);
        ready_.store(false, std::memory_order_relaxed);

        worker_ = std::thread([this, kind, start, filter, title]() {
            std::string cmd = build_cmd(kind, start, filter, title);
            std::string result;
            if (!cmd.empty()) {
                FILE* fp = popen(cmd.c_str(), "r");
                if (fp) {
                    char buf[4096]{};
                    if (fgets(buf, sizeof(buf), fp)) {
                        result = buf;
                        // quitar salto de línea final
                        while (!result.empty() && (result.back() == '\n' || result.back() == '\r'))
                            result.pop_back();
                    }
                    pclose(fp);
                }
            }
            result_ = result;
            running_.store(false, std::memory_order_relaxed);
            ready_.store(true,  std::memory_order_release);
        });
    }

    static std::string build_cmd(Kind kind, const std::string& start,
                                  const std::string& filter, const std::string& title) {
        // Escape single quotes in title
        auto esc = [](const std::string& s) {
            std::string r;
            for (char c : s) { if (c == '\'') r += "'\\''"; else r += c; }
            return r;
        };

        // Try zenity first, then kdialog
        if (has_cmd("zenity")) {
            if (kind == Kind::Folder)
                return "zenity --file-selection --directory"
                       " --title='" + esc(title) + "'"
                       " --filename='" + esc(start) + "/' 2>/dev/null";
            else
                return "zenity --file-selection"
                       " --title='" + esc(title) + "'"
                       " --filename='" + esc(start) + "/'"
                       " --file-filter='" + esc(filter) + "' 2>/dev/null";
        }
        if (has_cmd("kdialog")) {
            if (kind == Kind::Folder)
                return "kdialog --getexistingdirectory"
                       " '" + esc(start) + "'"
                       " --title '" + esc(title) + "' 2>/dev/null";
            else
                return "kdialog --getopenfilename"
                       " '" + esc(start) + "'"
                       " '" + esc(filter) + "'"
                       " --title '" + esc(title) + "' 2>/dev/null";
        }
        return ""; // nada disponible
    }

    static bool has_cmd(const std::string& name) {
        return system(("which " + name + " >/dev/null 2>&1").c_str()) == 0;
    }

    std::thread        worker_;
    std::atomic<bool>  running_{false};
    std::atomic<bool>  ready_{false};
    std::string        result_;
};
