#pragma once
#include <cstdint>
#include <string>

struct ID3D11DeviceContext;

namespace icarus::video {
struct Event { uint32_t id, kind; }; // SequencerGraph::VideoEvent

// One video can play at a time. The engine owns the device context; the player
// retains a COM reference and releases it on shutdown. Call on the render thread.
bool initialize(ID3D11DeviceContext* context);
void shutdown();
bool play(uint32_t gfxvideoId);
bool playBootLogo();
void update(float seconds);
void draw();
void skip();
bool active();
bool popEvent(Event& event);
const std::string& failureReason();
}
