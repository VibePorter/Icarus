#include "game/ui/Movie/MovieFile.h"
#include "game/ui/Movie/Requirements.h"
#include "game/ui/Movie/DisplayList.h"
#include "game/ui/Movie/Tessellation.h"
#include "cdcResource/DRMReader.h"
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

static bool summary = false;
static bool staticFrame = false;
static bool meshCheck = false;
static size_t movies = 0, scripted = 0, instructions = 0, actionBytes = 0, as3 = 0;
static std::map<unsigned, size_t> allOpcodes, versions, tagMovies;
static bool inspect(const void* bytes, size_t size, const std::string& name) {
    icarus::movie::MovieFile movie;
    std::string error;
    if (!icarus::movie::read(bytes, size, movie, error)) {
        std::cerr << name << ": " << error << '\n';
        return false;
    }
    std::map<unsigned, size_t> counts;
    for (const auto& tag : movie.tags) ++counts[tag.code];
    std::cout << name << ": version=" << unsigned(movie.version)
              << " size=" << (int64_t(movie.bounds[1]) - movie.bounds[0]) / 20.0
              << 'x' << (int64_t(movie.bounds[3]) - movie.bounds[2]) / 20.0
              << " fps=" << movie.frameRate / 256.0 << " frames=" << movie.frameCount
              << " bytes=" << movie.bytes.size() << " metadata=" << movie.containerTail.size() << '\n';
    if (!summary) for (auto [code, count] : counts) std::cout << "  tag " << code << ": " << count << '\n';
    icarus::movie::Requirements requirements;
    if (!icarus::movie::analyze(movie, requirements, error)) {
        std::cerr << name << ": " << error << '\n'; return false;
    }
    if(staticFrame) {
        icarus::movie::Dictionary dictionary;
        icarus::movie::StaticFrame frame;
        if(!icarus::movie::buildDictionary(movie,dictionary,error) || !icarus::movie::firstFrame(movie,dictionary,frame,error)) {
            std::cerr << name << ": static frame: " << error << '\n';return false;
        }
        size_t edges=0;
        for(const auto& entry:dictionary.shapes)edges+=entry.second.edges.size();
        std::cout << "  STATIC shapes=" << dictionary.shapes.size() << " edges=" << edges << " sprites=" << dictionary.sprites.size()
                  << " commands=" << frame.commands.size() << " diagnostics=" << frame.diagnostics.size() << '\n';
        if(!summary)for(const auto& message:frame.diagnostics)std::cout << "  pending: " << message << '\n';
        if(meshCheck){
            size_t triangles=0,contours=0;
            for(const auto& entry:dictionary.shapes){
                icarus::movie::ShapeMesh mesh;
                if(!icarus::movie::tessellate(entry.second,mesh,error)){
                    std::cerr<<name<<": shape "<<entry.first<<": "<<error<<'\n';return false;
                }
                for(const auto& fill:mesh.fills){triangles+=fill.triangles.size();contours+=fill.contours.size();}
            }
            std::cout<<"  MESH contours="<<contours<<" triangles="<<triangles<<'\n';
        }
    }
    ++movies; ++versions[movie.version];
    scripted += requirements.instructions != 0; as3 += requirements.hasAS3;
    instructions += requirements.instructions; actionBytes += requirements.actionBytes;
    for (auto [op, count] : requirements.opcodes) allOpcodes[op] += count;
    for (auto [code, count] : counts) ++tagMovies[code];
    if (summary) return true;
    for (const auto& image : requirements.images)
        std::cout << "  image " << image.id << ' ' << image.width << 'x' << image.height
                  << " format=" << image.format << " name=" << image.name << " file=" << image.file << '\n';
    for (const auto& asset : requirements.imports)
        std::cout << "  import " << asset.id << ' ' << asset.library << ':' << asset.name << '\n';
    for (const auto& font : requirements.fonts)
        std::cout << "  font " << font.id << ' ' << font.name << " glyphs=" << font.glyphs << '\n';
    std::cout << "  AVM1 instructions=" << requirements.instructions << " bytes=" << requirements.actionBytes
              << " blocks=" << requirements.actionBlocks << " AS3=" << requirements.hasAS3 << '\n';
    for (auto [op, count] : requirements.opcodes)
        std::cout << "  opcode " << std::hex << unsigned(op) << std::dec << ": " << count << '\n';
    std::cout << "  Static names (not verified calls):\n";
    for (const auto& value : requirements.scriptNames) std::cout << "    " << value << '\n';
    return true;
}
int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "Usage: movie_inspect [--summary] [--frame|--mesh] [--list paths.txt] <movie or unpacked DRM> [...]\n"; return 2; }
    std::vector<std::string> paths;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--summary") summary = true;
        else if(arg == "--frame") staticFrame = true;
        else if(arg == "--mesh") {meshCheck=true;staticFrame=true;}
        else if (arg == "--list") {
            if (++i == argc) return 2;
            std::ifstream list(argv[i]);
            if (!list) return 2;
            std::string line;
            while (std::getline(list, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) paths.push_back(line);
                if (paths.size() > 100000) return 2;
            }
        } else paths.push_back(arg);
    }
    if (paths.empty()) return 2;
    bool ok = true;
    for (const auto& path : paths) {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        const auto size = input.tellg();
        if (!input || size < 0 || size > 256 * 1024 * 1024) {
            std::cerr << path << ": missing file or exceeds 256 MiB input limit\n"; ok = false; continue;
        }
        std::vector<char> bytes(static_cast<size_t>(size));
        input.seekg(0);
        if (!input.read(bytes.data(), bytes.size())) { ok = false; continue; }
        using icarus::movie::hasSignature;
        if (hasSignature(bytes.data(), bytes.size()) ||
            (bytes.size() > 4 && hasSignature(bytes.data() + 4, bytes.size() - 4))) {
            ok = inspect(bytes.data(), bytes.size(), path) && ok;
            continue;
        }
        // DRM decompression is deliberately outside this tool's bounded movie reader.
        cdc::drm::Plan plan;
        if (!cdc::drm::decode(bytes.data(), bytes.size(), plan)) {
            std::cerr << path << ": expected a movie or an uncompressed DRM\n"; ok = false; continue;
        }
        unsigned found = 0;
        for (const auto& section : plan.sections) {
            if (section.type != 7 || section.size < 12) continue;
            const auto* data = bytes.data() + section.payload;
            if (!hasSignature(data + 4, section.size - 4) && !hasSignature(data, section.size)) continue;
            ++found;
            ok = inspect(data, section.size, path + " DTP=" + std::to_string(section.id)) && ok;
        }
        std::cout << path << ": movies=" << found << '\n';
    }
    std::cout << "TOTAL movies=" << movies << " scripted=" << scripted << " instructions=" << instructions
              << " actionBytes=" << actionBytes << " AS3=" << as3 << '\n';
    for (auto [version, count] : versions) std::cout << "VERSION " << version << ' ' << count << '\n';
    for (auto [tag, count] : tagMovies) std::cout << "TAG_MOVIES " << tag << ' ' << count << '\n';
    for (auto [opcode, count] : allOpcodes) std::cout << "OPCODE " << std::hex << opcode << std::dec << ' ' << count << '\n';
    return ok ? 0 : 1;
}
