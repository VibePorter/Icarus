#pragma once
#include <algorithm>

namespace icarus::video {
// Time of the picture. It follows the sound while there is some to play. Several
// retail videos have sound that ends a second before the picture, so without
// queued sound the time of the game takes over. It never goes back.
class VideoClock {
public:
    void advance(double delta, bool soundQueued, double soundSeconds) {
        if (soundQueued) time = std::max(time, soundSeconds);
        else time += std::clamp(delta, 0.0, 0.25);
    }
    double seconds() const { return time; }
private:
    double time = 0;
};
}
