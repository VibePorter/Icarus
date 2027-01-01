#pragma once
#include <cstdint>

struct Segment;

namespace cdc {

struct AnimBuffer;
struct Matrix;

// The matrices of a pose that belongs to no instance. Bones are numbered like the segments, and their
// parents come first. The parent of the first one is `root`. False, and nothing written, if the
// parents are out of order.
bool ANIM_PoseMatrices(const Segment *segments, uint32_t numSegments, const AnimBuffer& pose, const Matrix& root, Matrix *out);

}
