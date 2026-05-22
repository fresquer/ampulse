#pragma once
#include "json.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

struct Config {
    std::string              nam_folder;
    std::string              ir_folder;
    float                    input_gain_db  = 0.f;
    float                    output_gain_db = 0.f;
    std::vector<std::string> input_ports;
    std::vector<std::string> output_ports;

    static std::filesystem::path config_path() {
        const char* home = getenv("HOME");
        return std::filesystem::path(home ? home : ".")
               / ".config" / "ampulse" / "config.json";
    }

    static Config load() {
        Config c;
        try {
            std::ifstream f(config_path());
            if (!f) return c;
            auto j = nlohmann::json::parse(f);
            c.nam_folder     = j.value("nam_folder",     "");
            c.ir_folder      = j.value("ir_folder",      "");
            c.input_gain_db  = j.value("input_gain_db",  0.f);
            c.output_gain_db = j.value("output_gain_db", 0.f);
            c.input_ports    = j.value("input_ports",    std::vector<std::string>{});
            c.output_ports   = j.value("output_ports",   std::vector<std::string>{});
        } catch (...) {}
        return c;
    }

    void save() const {
        try {
            auto p = config_path();
            std::filesystem::create_directories(p.parent_path());
            nlohmann::json j;
            j["nam_folder"]     = nam_folder;
            j["ir_folder"]      = ir_folder;
            j["input_gain_db"]  = input_gain_db;
            j["output_gain_db"] = output_gain_db;
            j["input_ports"]    = input_ports;
            j["output_ports"]   = output_ports;
            std::ofstream f(p);
            f << j.dump(2) << '\n';
        } catch (...) {}
    }
};
