#pragma once
#include <cstdint>
#include <string>

struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace icarus::video {
struct Event { uint32_t id, kind; }; // SequencerGraph::VideoEvent

// One video can play at a time. The engine owns the device context; the player
// retains a COM reference and releases it on shutdown. Call on the render thread.
bool initialize(ID3D11DeviceContext* context);
void shutdown();
bool play(uint32_t gfxvideoId);
// For a movie, which shows the picture itself and gets no events. This one is not active() in the other functions
bool playInMovie(uint32_t gfxvideoId);
struct MovieVideo {
    ID3D11ShaderResourceView* picture = nullptr; // null before the first one
    bool plays = false; // false once it is over, or after another video took its place
    double seconds = 0;
};
MovieVideo movieVideo();
void stopMovieVideo();
bool playBootLogo();
void update(float seconds);
void draw();
void skip();
bool active();
bool popEvent(Event& event);
const std::string& failureReason();
}
