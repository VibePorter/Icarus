#pragma once
#include "MovieFile.h"
#include <map>
#include <set>

namespace icarus::movie {
struct ExternalImage {
    uint32_t id;
    uint16_t format, width, height;
    std::string name, file;
};
struct ImportedAsset { uint16_t id; std::string library, name; };
struct EmbeddedFont { uint16_t id, glyphs; uint8_t flags, language; std::string name; };
struct Requirements {
    std::vector<ExternalImage> images;
    std::vector<ImportedAsset> imports, exports;
    std::vector<EmbeddedFont> fonts;
    std::map<uint8_t, size_t> opcodes;
    std::set<std::string> scriptNames; // Static string operands; not proof of a runtime call.
    size_t actionBytes = 0, instructions = 0, actionBlocks = 0;
    bool hasAS3 = false;
};
struct AnalysisLimits {
    size_t maxInstructions = 2000000;
    size_t maxNames = 100000;
    size_t maxStringBytes = 8 * 1024 * 1024;
    unsigned maxDepth = 64;
};
// Analyses images/imports/exports/font headers and DoAction/DoInitAction AVM1.
// Does not execute scripts, resolve imports, or decode clip/button actions.
// Tag ranges are validated even for a caller-constructed MovieFile.
bool analyze(const MovieFile&, Requirements&, std::string& error, AnalysisLimits limits = {});
}
