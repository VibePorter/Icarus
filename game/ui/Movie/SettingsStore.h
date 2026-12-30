#pragma once
#include "MenuSettings.h"
#include <filesystem>
namespace icarus::movie {
// Thread confined. Writes a temporary sibling before replacing the config.
class SettingsStore {
    std::filesystem::path file;
    uint64_t saved=0,observed=0;
    double quiet=0;
    bool preserveInvalid=false;
public:
    MenuSettings values;
    std::string error;
    static std::filesystem::path defaultPath();
    bool load(const std::filesystem::path&);
    bool flush();
    void tick(double seconds);
};
}
