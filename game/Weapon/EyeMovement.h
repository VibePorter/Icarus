#pragma once
#include "cdcMath/Math.h"

// How the eyes move in the animations of the player. In retail the camera is at a bone, with its rotation (0x6A2D60,
// 0x828320). Here this moves the picture only: walking, aiming and what others see keep to the calm position.
struct EyePose {
	// From where the eyes are when the player stands still. In the space of the pose: to the left, back and up
	float offset[3] {};
	float turn[3] {}; // axis and angle, in the same space
};

// From the matrix of the bone. `height` is that of the bone while the player stands still.
EyePose EYES_FromBone(const cdc::Matrix& bone, float height);

class EyeMovement {
public:
	// `source` names the animations the pose is from. When others take over, the eyes do not jump.
	void Update(const EyePose& pose, int source, float seconds);
	void Reset() { *this = {}; }
	const EyePose& Now() const { return now; }

private:
	EyePose now, rest; // what is left of the jump
	int source = 0;
};

// The matrix goes from the world to the camera: to the right, up and forward
void EYES_Move(const EyePose& pose, cdc::Matrix& view, cdc::Vector& eyes);
