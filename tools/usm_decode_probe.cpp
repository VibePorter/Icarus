// Decode the first frames of a locally owned USM entry without writing any assets.
#include "game/video/Usm.h"
#include "game/video/Mpeg2Decoder.h"
#include "game/video/AdxDecoder.h"
#include "game/video/VideoAudio.h"
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 4 && argc != 5) {
        std::cerr << "Usage: usm_decode_probe BIGFILE.part decimal-offset decimal-size [--all|--audio|--audio-output]\n";
        return 2;
    }
    const bool all = argc == 5 && std::strcmp(argv[4], "--all") == 0;
    const bool audioOutput = argc == 5 && std::strcmp(argv[4], "--audio-output") == 0;
    const bool audioOnly = audioOutput || (argc == 5 && std::strcmp(argv[4], "--audio") == 0);
    if (argc == 5 && !all && !audioOnly) return 2;
    const uint64_t base = std::strtoull(argv[2], nullptr, 10);
    const uint64_t bytes = std::strtoull(argv[3], nullptr, 10);
    std::ifstream file(argv[1], std::ios::binary);
    if (!file || !bytes) return 2;
    auto read = [&](uint64_t at, void* dst, size_t count) {
        if (at > bytes || count > bytes - at) return false;
        file.seekg(std::streamoff(base + at));
        file.read(static_cast<char*>(dst), std::streamsize(count));
        return bool(file);
    };
    icarus::video::UsmReader usm(bytes, read);
    icarus::video::Mpeg2Decoder decoder;
    icarus::video::AdxDecoder adx;
    icarus::video::VideoAudio output;
    icarus::video::Packet packet;
    std::string error;
    unsigned packets = 0, frames = 0;
    uint64_t audioHash = 14695981039346656037ull;
    while (usm.next(packet) && (all || audioOnly || packets < 1000) && (all || audioOnly || decoder.frames().size() < 15)) {
        if (packet.kind == icarus::video::Packet::Audio && packet.channel == 0 && packet.type == 0) {
            std::vector<uint8_t> data(packet.size);
            if (!read(packet.offset, data.data(), data.size())) return 10;
            if (!adx.rate()) {
                if (!adx.open(data.data(), data.size(), error)) { std::cerr << error << '\n'; return 11; }
                if (audioOutput && !output.open(adx.rate(), adx.channels(), error)) { std::cerr << error << '\n'; return 14; }
            } else {
                std::vector<int16_t> pcm;
                if (!adx.feed(data.data(), data.size(), pcm, error)) { std::cerr << error << " at " << packet.offset << " size " << packet.size << '\n'; return 12; }
                for (int16_t sample : pcm) {
                    audioHash = (audioHash ^ uint16_t(sample)) * 1099511628211ull;
                }
                if (audioOutput && !output.submit(std::move(pcm), error)) { std::cerr << error << '\n'; return 15; }
            }
        }
        if (audioOutput && adx.rate() && adx.samples() >= adx.rate() * 2) break;
        if (audioOnly) continue;
        if (packet.kind != icarus::video::Packet::Video || packet.type != 0 || !packet.size) continue;
        ++packets;
        std::vector<uint8_t> data(packet.size);
        if (!read(packet.offset, data.data(), data.size())) return 3;
        if (packets == 1) {
            // MPEG-2 sequence header gives width and height in 12 bits each.
            if (data.size() < 8 || std::memcmp(data.data(), "\0\0\1\xb3", 4)) return 4;
            unsigned width = unsigned(data[4]) << 4 | data[5] >> 4;
            unsigned height = unsigned(data[5] & 15) << 8 | data[6];
            if (!decoder.open(width, height, error)) {
                std::cerr << error << '\n'; return 5;
            }
            std::cout << "MPEG-2 " << width << 'x' << height << " first packet " << packet.size << '\n';
        }
        if (!packet.rate || !decoder.feed(data.data(), data.size(), int64_t(packet.time) * 10000000 / packet.rate, error)) {
            std::cerr << error << '\n'; return 6;
        }
        if (all) { frames += unsigned(decoder.frames().size()); decoder.frames().clear(); }
    }
    if (!usm.error().empty()) { std::cerr << usm.error() << '\n'; return 7; }
    if (adx.rate()) std::cout << "ADX " << adx.rate() << " Hz " << adx.channels() << " channels "
                              << adx.samples() << '/' << adx.totalSamples() << " samples hash " << audioHash << '\n';
    if (audioOutput) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        while (std::chrono::steady_clock::now() < limit && output.pendingBuffers()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20)); output.update();
        }
        std::cout << "XAudio2 played " << output.clockSeconds() << " s, pending " << output.pendingBuffers() << '\n';
        return output.enabled() && !output.pendingBuffers() && output.clockSeconds() >= 1.9 ? 0 : 16;
    }
    if (audioOnly) return adx.rate() && adx.samples() == adx.totalSamples() ? 0 : 13;
    if (all && !decoder.finish(error)) { std::cerr << error << '\n'; return 9; }
    frames += unsigned(decoder.frames().size());
    std::cout << "video packets " << packets << " decoded frames " << frames << '\n';
    for (const auto& frame : decoder.frames())
        std::cout << "frame " << frame.time << " bytes " << frame.nv12.size() << '\n';
    return frames >= 2 ? 0 : 8;
}
