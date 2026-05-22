#pragma once
#include <imgui.h>
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>

// Modal ImGui file browser.
// Mode::File:   pick a file matching filters
// Mode::Folder: pick a directory (ignores filters)
class FileBrowser {
public:
    enum class Mode { File, Folder };

    void open(const std::string& start_dir,
              std::vector<std::string> filters = {},
              Mode mode = Mode::File) {
        mode_      = mode;
        filters_   = std::move(filters);
        selected_  = "";
        confirmed_ = false;
        navigate(start_dir.empty()
            ? std::filesystem::current_path()
            : std::filesystem::path(start_dir));
        ImGui::OpenPopup("##filebrowser");
    }

    // Returns true once when selection is confirmed. Fills out_path.
    bool render(std::string& out_path) {
        bool done = false;
        ImGui::SetNextWindowSize({620, 420}, ImGuiCond_Always);
        if (ImGui::BeginPopupModal("##filebrowser", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize)) {

            // breadcrumb
            ImGui::TextUnformatted(current_.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 60);
            if (ImGui::SmallButton("Inicio"))
                navigate(std::filesystem::path(getenv("HOME") ? getenv("HOME") : "/"));
            ImGui::Separator();

            ImGui::BeginChild("##listing", {0, -56});
            if (current_.has_parent_path() && current_ != current_.parent_path()) {
                if (ImGui::Selectable("../", false, ImGuiSelectableFlags_AllowDoubleClick))
                    if (ImGui::IsMouseDoubleClicked(0))
                        navigate(current_.parent_path());
            }
            for (auto& e : entries_) {
                bool is_dir = e.is_directory();
                std::string label = is_dir
                    ? (e.path().filename().string() + "/")
                    :  e.path().filename().string();
                bool sel = (e.path() == selected_);
                if (ImGui::Selectable(label.c_str(), sel,
                        ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (is_dir) {
                        if (mode_ == Mode::Folder) {
                            // folder mode: 1 clic selecciona, doble clic entra
                            selected_ = e.path();
                            if (ImGui::IsMouseDoubleClicked(0))
                                navigate(e.path());
                        } else {
                            // file mode: 1 clic entra directamente
                            navigate(e.path());
                        }
                    } else if (mode_ == Mode::File) {
                        selected_ = e.path();
                        if (ImGui::IsMouseDoubleClicked(0))
                            confirmed_ = true;
                    }
                }
            }
            ImGui::EndChild();

            ImGui::Separator();

            if (mode_ == Mode::File) {
                char buf[512];
                std::snprintf(buf, sizeof(buf), "%s", selected_.string().c_str());
                ImGui::SetNextItemWidth(-120);
                if (ImGui::InputText("##sel", buf, sizeof(buf)))
                    selected_ = buf;
                ImGui::SameLine();
                bool can_ok = !selected_.empty() && std::filesystem::is_regular_file(selected_);
                if (!can_ok) ImGui::BeginDisabled();
                if (ImGui::Button("Abrir", {55, 0})) confirmed_ = true;
                if (!can_ok) ImGui::EndDisabled();
            } else {
                // Folder mode: confirm current directory or a selected subdirectory
                std::filesystem::path target = selected_.empty() ? current_ : selected_;
                ImGui::TextDisabled("Carpeta: %s", target.c_str());
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - 120);
                if (ImGui::Button("Seleccionar", {110, 0})) {
                    selected_  = target;
                    confirmed_ = true;
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Cancelar", {55, 0}))
                ImGui::CloseCurrentPopup();

            if (confirmed_) {
                out_path = selected_.string();
                done = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        return done;
    }

private:
    void navigate(const std::filesystem::path& p) {
        std::error_code ec;
        auto canonical = std::filesystem::canonical(p, ec);
        if (ec) return;
        current_ = canonical;
        entries_.clear();
        for (auto& de : std::filesystem::directory_iterator(current_, ec)) {
            bool is_dir  = de.is_directory(ec);
            bool is_file = de.is_regular_file(ec);
            if (!is_dir && !is_file) continue;
            if (is_file && mode_ == Mode::File && !filters_.empty()) {
                auto ext = de.path().extension().string();
                bool match = false;
                for (auto& f : filters_)
                    if (ext == f) { match = true; break; }
                if (!match) continue;
            }
            // skip hidden
            auto name = de.path().filename().string();
            if (!name.empty() && name[0] == '.') continue;
            entries_.push_back(de);
        }
        std::sort(entries_.begin(), entries_.end(),
            [](const std::filesystem::directory_entry& a,
               const std::filesystem::directory_entry& b) {
                bool ad = a.is_directory(), bd = b.is_directory();
                if (ad != bd) return ad > bd;
                return a.path().filename() < b.path().filename();
            });
        selected_ = "";
    }

    Mode                                         mode_ = Mode::File;
    std::filesystem::path                        current_;
    std::filesystem::path                        selected_;
    std::vector<std::filesystem::directory_entry> entries_;
    std::vector<std::string>                     filters_;
    bool                                         confirmed_ = false;
};
