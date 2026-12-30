#pragma once
#include "DisplayList.h"

namespace icarus::movie {
// Clips can have a scaling grid of nine parts: the corners keep their size and the rest
// stretches. This replaces each such shape with its nine parts. Shapes other than plain
// rectangles still stretch as a whole and are reported.
bool expandScalingGrids(Dictionary&, StaticFrame&, std::string& error);
}
