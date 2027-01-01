#pragma once
#include <vector>
#include "cdcMath/Math.h"
#include "cdcRender/MeshTriangles.h"
#include "game/CinematicStream.h"

// How the player looks at the screen of an object, and what they point at on it. Parts of the object tell, see
// SectionProp::cameraBone: the camera is at a bone and looks at a marker, and the distance of two other bones is
// its field of view.

// 0x828660: from the bone to that place, with the horizon level. How the bone is turned doesn't matter: that of
// the keypad points at its screen, but that of the computer points away from it
CinematicView SCREEN_LookAt(const cdc::Matrix& bone, cdc::VectorArg place, float fov);

// Without a marker. 0x828320: retail turns such bones half around, so the camera looks along -y with z up
CinematicView SCREEN_LookFrom(const cdc::Matrix& bone, float fov);

// 0x6A4CF0: one centimetre is one degree. Less than 5 leaves the field of view as it is
float SCREEN_Fov(const cdc::Matrix& from, const cdc::Matrix& to, float otherwise);

// The horizontal field of view that CinematicView::VerticalFov turns into this one
float SCREEN_HorizontalFov(float vertical, float aspect);

// What is seen at that place of the window, from 0,0 at the top left to 1,1. Not normalized
cdc::Vector SCREEN_Ray(const CinematicView& view, float aspect, float x, float y);

// The texture coordinates where the ray meets the front or back of the nearest triangle
bool SCREEN_Hit(const std::vector<cdc::MeshTriangle>& triangles, const cdc::Matrix& matrix,
	cdc::VectorArg origin, cdc::VectorArg direction, float uv[2]);

// Moves the camera to the screen and back. Retail blends as well, but its time isn't known, so this one is made up
class ScreenCamera {
	CinematicView target;
	float part = 0.f;
public:
	static constexpr float seconds = 0.4f;
	void Update(const CinematicView *wanted, float elapsed); // null to go back
	void Reset() { part = 0.f; }
	bool IsAway() const { return part > 0.f; }
	CinematicView View(const CinematicView& own) const; // own is that of the player
};
