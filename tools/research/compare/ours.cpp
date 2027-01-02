// Our side of the comparison. Includes the real source files of Icarus, as some of the functions are not visible outside of them.
// Compiled once for each PART. What is not linked ends the program when it is called (/FORCE:UNRESOLVED).
// stdin: function, number of cases, words of a case, words of a result, then the cases. stdout: the results
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
using Run = void(*)(const uint32_t *in, uint32_t *out);
template<class T, class U> static T as(const U& u) { static_assert(sizeof(T) == sizeof(U)); T t; std::memcpy(&t, &u, sizeof t); return t; }

#if PART == 0
#include <fcntl.h>
#include <io.h>
#include <windows.h>
void runLineHitsTriangle(const uint32_t*, uint32_t*);
void runLogarithm(const uint32_t*, uint32_t*);
void runVary(const uint32_t*, uint32_t*);
void runFindSwitch(const uint32_t*, uint32_t*);
void runStepNoise(const uint32_t*, uint32_t*);
void runReaction(const uint32_t*, uint32_t*);
void runContains(const uint32_t*, uint32_t*);
void runSpreadOf(const uint32_t*, uint32_t*);
void runPatrolNext(const uint32_t*, uint32_t*);
void runPatrolNearest(const uint32_t*, uint32_t*);
void runPatrolFacing(const uint32_t*, uint32_t*);
void runEnergyUpdate(const uint32_t*, uint32_t*);
void runLightColor(const uint32_t*, uint32_t*);
void runSoundDistance(const uint32_t*, uint32_t*);
void runHighlight(const uint32_t*, uint32_t*);
void runCoverRate(const uint32_t*, uint32_t*);
void runCoverPoint(const uint32_t*, uint32_t*);
void runLightRotation(const uint32_t*, uint32_t*);
void runRagdollAngles(const uint32_t*, uint32_t*);
void runRagdollMass(const uint32_t*, uint32_t*);
void runRagdollInverse(const uint32_t*, uint32_t*);
#ifdef _M_IX86
// A few instructions of our own on the real processor, to check the emulator: cdecl, arguments 1 and 2 are a double, 3 the result
static void runCode(const uint32_t *in, uint32_t *out) { // control word, size, 16 words of code, the double
	static void *page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	std::memcpy(page, in + 2, 64);
	FlushInstructionCache(GetCurrentProcess(), page, 64);
	uint16_t before, now = uint16_t(in[0]);
	out[0] = out[1] = 0;
	__asm fnstcw before
	__asm fldcw now
	reinterpret_cast<void(__cdecl*)(uint32_t, uint32_t, void*)>(page)(in[18], in[19], out);
	__asm fldcw before
}
#else
static void runCode(const uint32_t*, uint32_t*) { std::abort(); }
#endif
int main() {
	_setmode(0, _O_BINARY), _setmode(1, _O_BINARY);
	SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
	const Run all[] {runLineHitsTriangle, runLogarithm, runVary, runFindSwitch, runCode, runStepNoise, runReaction, runContains, runSpreadOf, runPatrolNext, runPatrolNearest, runPatrolFacing, runEnergyUpdate, runLightColor, runLightRotation, runSoundDistance, runHighlight, runCoverRate, runCoverPoint, runRagdollAngles, runRagdollMass, runRagdollInverse};
	for (uint32_t head[4]; std::fread(head, 4, 4, stdin) == 4;) {
		std::vector<uint32_t> in(size_t(head[1]) * head[2]), out(size_t(head[1]) * head[3]);
		if (head[0] >= std::size(all) || std::fread(in.data(), 4, in.size(), stdin) != in.size())
			return 1;
		for (uint32_t i = 0; i < head[1]; i++)
			all[head[0]](&in[size_t(i) * head[2]], &out[size_t(i) * head[3]]);
		std::fwrite(out.data(), 4, out.size(), stdout);
		std::fflush(stdout);
	}
}

#elif PART == 1
#include "cdcCollide/Collide.cpp"
void runLineHitsTriangle(const uint32_t *in, uint32_t *out) { // fraction, from, delta, 3 vertices
	using namespace cdc;
	Vector v[5];
	static_assert(sizeof v == 80);
	std::memcpy(v, in + 1, sizeof v);
	const Vector corners[3] {v[2], v[3], v[4]};
	CollideHit hit;
	hit.fraction = as<float>(in[0]);
	hit.normal = {};
	out[0] = lineHitsTriangle(v[0], v[1], corners, hit);
	out[1] = as<uint32_t>(hit.fraction);
	std::memcpy(out + 2, &hit.normal, 16);
}

#elif PART == 2
#include "cdcAnim/FaceFx.cpp"
void runLogarithm(const uint32_t *in, uint32_t *out) { // x y z w, as in retail
	const cdc::Vector v = cdc::logarithm({as<float>(in[3]), as<float>(in[0]), as<float>(in[1]), as<float>(in[2])});
	std::memcpy(out, &v, 16);
}

#elif PART == 3
// The random numbers of `vary` come from the case, so that both sides get the same. Retail draws from 0 to 2^31 - 1 as well
#include <algorithm>
#include <random>
static uint32_t draw;
namespace std {
struct DrawOfTheCase {
	using result_type = uint32_t;
	explicit DrawOfTheCase(unsigned) {}
	static constexpr uint32_t min() { return 0; }
	static constexpr uint32_t max() { return 0x7FFFFFFF; }
	uint32_t operator()() { return draw; }
};
}
#define minstd_rand DrawOfTheCase
#include "cdcSound/SoundPlexAssignment.cpp"
#undef minstd_rand
void runVary(const uint32_t *in, uint32_t *out) { // value, variation, the number
	draw = in[2];
	out[0] = as<uint32_t>(cdc::vary(as<float>(in[0]), as<float>(in[1])));
}

#elif PART == 4
#include "cdcSound/SoundPlexStitching.cpp"
void runFindSwitch(const uint32_t *in, uint32_t *out) { // now, start, length, elapsed seconds, number of points, points
	using namespace cdc;
	std::vector<dtp::SoundPlex::Stitching::Point> points;
	for (uint32_t i = 0; i < in[6]; i++)
		points.push_back({as<float>(in[7 + 2 * i]), as<float>(in[8 + 2 * i]), 0});
	auto wide = [&](int i) { return uint64_t(in[i]) << 32 | in[i + 1]; };
	const auto to = SoundPlexStitching::FindSwitch(points, wide(2), in[4], elapsedTicks(as<float>(in[5])), wide(0));
	out[0] = uint32_t(to.point);
	out[1] = uint32_t(to.at >> 32);
	out[2] = uint32_t(to.at);
}

#elif PART == 5
#include "game/AI/Awareness.cpp"
void runStepNoise(const uint32_t *in, uint32_t *out) { // 32 bytes, speed, full speed, radius
	StepNoise steps;
	std::memcpy(steps.curve, in, 32);
	steps.speed = as<float>(in[9]);
	steps.radius = as<float>(in[10]);
	out[0] = as<uint32_t>(steps.Radius(as<float>(in[8])));
}
void runReaction(const uint32_t *in, uint32_t *out) { // distance, number of points, points
	dtp::ReactionCurve::Point points[6];
	std::memcpy(points, in + 2, sizeof points);
	out[0] = as<uint32_t>(dtp::ReactionCurve {in[1], points}.Seconds(as<float>(in[0])));
}
void runContains(const uint32_t *in, uint32_t *out) { // shape, matrix, point
	SightShape shape;
	cdc::Matrix eye;
	std::memcpy(&shape, in, sizeof shape);
	std::memcpy(&eye, in + 7, sizeof eye);
	cdc::Vector point {};
	std::memcpy(&point, in + 23, 12);
	out[0] = shape.Contains(eye, point);
}

#elif PART == 6
#include "game/Weapon/Weapon.cpp"
void runSpreadOf(const uint32_t *in, uint32_t *out) { // rings, spread, which ring, where in it
	dtp::WeaponSettings settings {};
	std::memcpy(settings.spreadRings, in, sizeof settings.spreadRings);
	out[0] = as<uint32_t>(Weapon::SpreadOf(settings, as<float>(in[7]), as<float>(in[8]), as<float>(in[9])));
}

#elif PART == 7
#include "game/Actor/Patrol.cpp"
void runPatrolNext(const uint32_t *in, uint32_t *out) { // mode, number of nodes, node, direction, blocked, a bit for each node in reach
	dtp::WaypointSet set {};
	set.mode = in[0];
	set.numNodes = in[1];
	int8_t direction = int8_t(in[3]);
	bool blocked = in[4];
	out[0] = PATROL_Next(set, int32_t(in[2]), direction, blocked, [&](int32_t node) { return in[5] >> node & 1; });
	out[1] = uint8_t(direction);
	out[2] = blocked;
}
void runPatrolNearest(const uint32_t *in, uint32_t *out) { // matrix, from, number of nodes, kind and position of each
	dtp::WaypointSet set {};
	dtp::WaypointNode nodes[6] {};
	std::memcpy(set.matrix, in, 64);
	set.numNodes = in[19];
	set.nodes = nodes;
	for (int i = 0; i < 6; i++) {
		nodes[i].kind = uint8_t(in[20 + 4 * i]);
		std::memcpy(nodes[i].position, in + 21 + 4 * i, 12);
	}
	cdc::Vector from {};
	std::memcpy(&from, in + 16, 12);
	out[0] = PATROL_Nearest(set, from);
}
void runPatrolFacing(const uint32_t *in, uint32_t *out) { // matrix, axis
	dtp::WaypointSet set {};
	dtp::WaypointNode nodes[2] {};
	std::memcpy(set.matrix, in, 64);
	std::memcpy(nodes[1].axes[1], in + 16, 12);
	set.nodes = nodes;
	const cdc::Vector facing = PATROL_Facing(set, 1);
	std::memcpy(out, &facing, 12);
}

#elif PART == 8
#define private public
#include "game/Actor/EnergySystem.cpp"
void runEnergyUpdate(const uint32_t *in, uint32_t *out) { // energy, time since use, seconds, delay, points per cell, cells, rate, hardest
	EnergySystem system;
	system.energy = as<float>(in[0]);
	system.sinceUse = as<float>(in[1]);
	system.Update(as<float>(in[2]), {as<float>(in[3]), as<float>(in[4]), in[5], as<float>(in[6]), in[7] != 0});
	out[0] = as<uint32_t>(system.energy);
	out[1] = as<uint32_t>(system.sinceUse);
}

#elif PART == 11
#include "cdcObjects/Highlight.cpp"
void runHighlight(const uint32_t *in, uint32_t *out) { // camera, direction, object, 4 limits, any angle
	const auto vector = [&](int i) { return cdc::Vector {as<float>(in[i]), as<float>(in[i + 1]), as<float>(in[i + 2]), 0.f}; };
	const dtp::HighlightSettings settings {as<float>(in[9]), as<float>(in[10]), as<float>(in[11]), as<float>(in[12]), 0.f};
	out[0] = as<uint32_t>(HIGHLIGHT_Strength(settings, vector(0), vector(3), vector(6), in[13] != 0));
}

#elif PART == 12
#include "game/Actor/Cover.cpp"
void runCoverRate(const uint32_t *in, uint32_t *out) { // number of points, feet, eyes, look, segment of the last one, its age, the points
	const auto vector = [&](int i) { return cdc::Vector {as<float>(in[i]), as<float>(in[i + 1]), as<float>(in[i + 2]), 0.f}; };
	CoverLine line;
	for (uint32_t i = 0; i < in[0]; i++)
		line.points.push_back(vector(12 + 3 * int(i)));
	const CoverTuning tuning;
	const CoverSpot spot = COVER_Rate(line, {vector(1), vector(4), vector(7)}, as<float>(in[11]) <= tuning.memory ? int32_t(in[10]) : -1, tuning);
	out[0] = uint32_t(spot.segment);
	out[1] = spot ? as<uint32_t>(spot.score) : 0;
	out[2] = spot ? as<uint32_t>(spot.distance) : 0;
}

#elif PART == 13
#include "game/AI/CoverChoice.cpp"
void runCoverPoint(const uint32_t *in, uint32_t *out) { // flags, yaw of where it faces, its place, the threat
	dtp::CoverPoint point {};
	const float x = float(std::cos(double(as<float>(in[1])))), y = float(std::sin(double(as<float>(in[1]))));
	point.right[0] = y, point.right[1] = -x, point.facing[0] = x, point.facing[1] = y, point.up[2] = 1.f;
	for (int i = 0; i < 3; i++)
		point.position[i] = as<float>(in[2 + i]);
	point.flags = in[0];
	const cdc::Vector threat {as<float>(in[5]), as<float>(in[6]), as<float>(in[7]), 0.f};
	cdc::Vector place {};
	out[0] = COVERPOINT_Faces(point, threat);
	out[1] = COVERPOINT_CanShoot(point, threat);
	out[2] = COVERPOINT_ShootFrom(point, threat, place);
	for (int i = 0; i < 3; i++)
		out[3 + i] = out[2] ? as<uint32_t>(place.vec128[i]) : 0;
}

#elif PART == 14
#include "cdcAnim/RagdollJoint.h"
void runRagdollAngles(const uint32_t *in, uint32_t *out) { // two orientations, three axes of each body
	std::array<float, 4> turned[2];
	cdc::RagdollFrame frames[2];
	std::memcpy(turned, in, sizeof turned);
	std::memcpy(frames, in + 8, sizeof frames);
	const cdc::RagdollFrame p = cdc::RotateRagdollFrame(turned[0], frames[0]), c = cdc::RotateRagdollFrame(turned[1], frames[1]);
	const float all[] {cdc::RagdollHingeAngle(p, c), cdc::RagdollFirstAngle(p, c), cdc::RagdollSecondAngle(p, c), cdc::RagdollDot(p[2], c[2]), cdc::RagdollTwistAngle(p, c)};
	std::memcpy(out, all, sizeof all);
}

#elif PART == 15
#include "cdcAnim/RagdollImpulse.h"
void runRagdollMass(const uint32_t *in, uint32_t *out) { // box, mass, length, both radii
	std::array<float, 9> inertia {};
	cdc::RagdollShapeInertia(in[0] != 0, as<float>(in[1]), as<float>(in[2]), as<float>(in[3]), as<float>(in[4]), inertia);
	for (int i = 0; i < 3; i++)
		out[i] = as<uint32_t>(inertia[i * 4]);
}

void runRagdollInverse(const uint32_t *in, uint32_t *out) {
	const float a=as<float>(in[0]), b=as<float>(in[1]), c=as<float>(in[2]);
	const float d=as<float>(in[3]), e=as<float>(in[4]), f=as<float>(in[5]);
	const std::array<float,9> matrix {a,d,e,d,b,f,e,f,c};
	auto inverse = matrix;
	out[0] = cdc::InvertRagdollInertia(matrix, inverse);
	for (int i = 0; i < 9; ++i)
		out[1+i] = as<uint32_t>(inverse[i]);
}

#elif PART == 10
#include "cdcSound/SoundRooms.cpp"
void runSoundDistance(const uint32_t *in, uint32_t *out) { // 16 bytes, distance, radius, nearest
	cdc::SoundDistances distances;
	std::memcpy(distances.volume, in, 16);
	distances.nearest = as<float>(in[6]);
	out[0] = as<uint32_t>(distances.At(distances.volume, as<float>(in[4]), as<float>(in[5])));
}

#elif PART == 9
#include "game/LightAnimation.cpp"
#include "game/PackedVector.cpp"
// time, loops, blend, speed, seconds, number of keys, the keys
template<class T> static T animationOf(const uint32_t *in, dtp::LightPlayback& playback) {
	playback = {};
	playback.loops = uint8_t(in[1]);
	playback.blend = in[2];
	playback.speed = as<float>(in[3]);
	return {as<float>(in[4]), in[5], reinterpret_cast<const typename T::Key*>(in + 6)};
}
void runLightColor(const uint32_t *in, uint32_t *out) {
	dtp::LightPlayback playback;
	const auto animation = animationOf<dtp::LightColors>(in, playback);
	const LightColor color = LIGHT_Color(animation, playback, as<float>(in[0]));
	std::memcpy(out, color.color, 16);
	out[4] = as<uint32_t>(color.scale);
}
void runLightRotation(const uint32_t *in, uint32_t *out) {
	dtp::LightPlayback playback;
	const auto animation = animationOf<dtp::LightRotations>(in, playback);
	const cdc::Quat q = LIGHT_Rotation(animation, playback, as<float>(in[0]));
	std::memcpy(out, &q, 16);
}
#endif
