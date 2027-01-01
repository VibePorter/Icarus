#include <algorithm>
#include <cmath>
#include <cstring>
#include "FaceFx.h"

namespace cdc {
namespace {

// Reads an archive. After something that does not fit all results are zero, and `good` is false.
class Archive {
	const char *data;
	size_t left;
	std::vector<std::string> names;
public:
	bool good = true;

	Archive(const void *data, size_t size) : data(static_cast<const char*>(data)), left(data ? size : 0) {}

	bool Read(void *to, size_t size) {
		if (!good || size > left) {
			good = false;
			std::memset(to, 0, size);
			return false;
		}
		std::memcpy(to, data, size);
		data += size;
		left -= size;
		return true;
	}
	uint32_t Word() { uint32_t value; Read(&value, 4); return value; }
	template<uint32_t count> void Reals(float (&to)[count]) {
		Read(to, sizeof(to));
		for (float& value : to)
			if (!std::isfinite(value))
				value = 0.f, good = false;
	}
	float Real() { float value[1]; Reals(value); return value[0]; }
	FaceQuat Rotation() { float v[4]; Reals(v); return {v[0], v[1], v[2], v[3]}; }
	// A number of elements that have at least `size` bytes each
	uint32_t Count(size_t size) {
		const uint32_t count = Word();
		if (count > left / size)
			good = false;
		return good ? count : 0;
	}
	std::string Text() {
		const uint32_t length = Count(1);
		std::string text(data, length);
		data += length;
		left -= length;
		text.resize(std::strlen(text.c_str())); // some include the zero
		return text;
	}
	std::string Name() {
		const uint32_t index = Word();
		if (index >= names.size())
			good = false;
		return good ? names[index] : std::string();
	}
	bool Header() {
		char magic[4];
		if (!Read(magic, 4) || std::memcmp(magic, "FACE", 4))
			return good = false;
		Word(); // version
		if (Word()) // byte order
			good = false;
		Text(); // licensee
		Text(); // project
		Word();
		char half[2];
		Read(half, 2);
		for (uint32_t i = Count(14); good && i; i--) { // classes
			Word(), Word();
			Text();
			Read(half, 2);
		}
		const uint32_t count = Count(4);
		for (uint32_t i = 0; good && i < count; i++)
			names.push_back(Text());
		Word();
		return good;
	}
};

FaceQuat multiply(const FaceQuat& a, const FaceQuat& b) {
	return {
		a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
		a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
		a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
		a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w
	};
}

FaceQuat blend(FaceQuat a, const FaceQuat& b, float t) {
	float cosine = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
	if (cosine < 0.f) {
		a = {-a.w, -a.x, -a.y, -a.z};
		cosine = -cosine;
	}
	float from = 1.f - t, to = t;
	if (cosine <= 0.55f) {
		const float angle = std::acos(cosine), sine = std::sin(angle);
		from = std::sin(from * angle) / sine;
		to = std::sin(to * angle) / sine;
	}
	return {from * a.w + to * b.w, from * a.x + to * b.x, from * a.y + to * b.y, from * a.z + to * b.z};
}

FaceQuat normalize(const FaceQuat& q) {
	const float length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
	if (!(length > 1e-6f))
		return {};
	return {q.w / length, q.x / length, q.y / length, q.z / length};
}

Vector logarithm(const FaceQuat& q) { // 0x466480
	float angle = std::acos(std::clamp(q.w, -1.f, 1.f));
	if (q.w < 0.f) // as a turn this is the same, but not if the face is only partly blended in
		angle -= 6.2831855f;
	const float sine = std::sin(angle);
	if (!(std::fabs(sine) >= .0075f)) // turns below 0.86 degrees are none
		return {0.f, 0.f, 0.f, 0.f};
	const float scale = 2.f * angle / sine;
	return {q.x * scale, q.y * scale, q.z * scale, 0.f};
}

constexpr float unitsPerFaceUnit = 3.160599947f;

}

bool FaceActor::Parse(const void *data, size_t size) {
	bones.clear();
	nodes.clear();
	Archive in(data, size);
	in.Header();
	in.Name();
	const uint32_t numBones = in.Count(76);
	for (uint32_t i = 0; in.good && i < numBones; i++) {
		Bone& bone = bones.emplace_back();
		float scale[3];
		in.Name();
		in.Reals(bone.position);
		bone.rotation = in.Rotation();
		in.Reals(scale);
		bone.inverse = in.Rotation();
		in.Word(); // number of the bone in the game, never set
		bone.weight = in.Real();
		const uint32_t numLinks = in.Count(48);
		for (uint32_t j = 0; in.good && j < numLinks; j++) {
			Link& link = bone.links.emplace_back();
			link.node = in.Word();
			in.Name();
			in.Reals(link.position);
			link.rotation = in.Rotation();
			in.Reals(link.scale);
		}
	}
	const uint32_t numNodes = in.Count(36);
	for (uint32_t i = 0; in.good && i < numNodes; i++) {
		in.Word(); // type
		Node& node = nodes.emplace_back();
		node.name = in.Name();
		float range[4]; // each limit with a one
		in.Reals(range);
		node.min = range[0];
		node.max = range[2];
		// Numbers of links to other nodes, which no face of the game has
		for (uint32_t j = 0; j < 3; j++)
			if (in.Word())
				in.good = false;
		if (node.min > node.max)
			in.good = false;
	}
	for (const Bone& bone : bones)
		for (const Link& link : bone.links)
			if (link.node >= nodes.size())
				in.good = false;
	if (!in.good || bones.empty() || nodes.empty()) {
		bones.clear();
		nodes.clear();
		return false;
	}
	return true;
}

bool FaceAnimation::Parse(const void *data, size_t size) {
	*this = {};
	Archive in(data, size);
	in.Header();
	in.Name(); // of the set, its actor and the group
	in.Name();
	in.Name();
	std::vector<Key> keys;
	if (in.Count(4)) {
		in.Name();
		const uint32_t numCurves = in.Count(8);
		for (uint32_t i = 0; in.good && i < numCurves; i++) {
			curves.emplace_back().node = in.Name();
			in.Word(); // kind of interpolation, always 0
		}
		const uint32_t numKeys = in.Count(sizeof(Key));
		for (uint32_t i = 0; in.good && i < numKeys; i++) {
			float v[4];
			in.Reals(v);
			keys.push_back({v[0], v[1], v[2], v[3]});
		}
		if (in.Count(4) != curves.size())
			in.good = false;
		size_t used = 0;
		for (Curve& curve : curves) {
			const uint32_t count = in.Word();
			if (!in.good || count > keys.size() - used) {
				in.good = false;
				break;
			}
			curve.keys.assign(keys.begin() + used, keys.begin() + used + count);
			used += count;
			for (uint32_t i = 1; i < count; i++)
				if (curve.keys[i].time < curve.keys[i - 1].time)
					in.good = false;
		}
		if (used != keys.size())
			in.good = false;
	}
	if (!in.good || keys.empty()) {
		*this = {};
		return false;
	}
	start = end = keys[0].time;
	for (const Key& key : keys) {
		start = std::min(start, key.time);
		end = std::max(end, key.time);
	}
	return true;
}

float FaceAnimation::Curve::Get(float time) const {
	if (keys.empty())
		return 0.f;
	if (!(time > keys.front().time))
		return keys.front().value;
	if (time >= keys.back().time)
		return keys.back().value;
	const auto after = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const Key& key) { return t < key.time; });
	const Key& b = *after, & a = *(after - 1);
	const float length = b.time - a.time;
	const float t = (time - a.time) / length, t2 = t * t, t3 = t2 * t;
	return (2.f * t3 - 3.f * t2 + 1.f) * a.value + (t3 - 2.f * t2 + t) * a.slopeOut * length
		+ (3.f * t2 - 2.f * t3) * b.value + (t3 - t2) * b.slopeIn * length;
}

void FaceActor_GetPose(const FaceActor& actor, const std::vector<float>& values, std::vector<FaceBonePose>& pose) {
	pose.resize(actor.bones.size());
	for (size_t i = 0; i < pose.size(); i++) {
		const FaceActor::Bone& bone = actor.bones[i];
		float position[3] {bone.position[0], bone.position[1], bone.position[2]};
		FaceQuat rotation = bone.rotation;
		for (const FaceActor::Link& link : bone.links) {
			const float value = link.node < values.size() ? values[link.node] : 0.f;
			if (!(std::fabs(value) > 1.19e-7f))
				continue;
			for (uint32_t axis = 0; axis < 3; axis++)
				position[axis] += value * link.position[axis];
			rotation = multiply(rotation, multiply(bone.inverse, blend(bone.rotation, link.rotation, value)));
		}
		// Poses have no scale here, and those of the shapes are not used
		// Retail turns the sign around first (0x4665A0). Rotations of the shipped faces have a negative w, so this is the short way
		const FaceQuat q = normalize(rotation);
		pose[i].rotation = logarithm({-q.w, -q.x, -q.y, -q.z});
		pose[i].position = {-position[0] * unitsPerFaceUnit, position[1] * unitsPerFaceUnit, position[2] * unitsPerFaceUnit, 0.f};
	}
}

bool FacePlayer::Start(std::shared_ptr<const FaceAnimation> next, std::shared_ptr<FaceClock> nextClock) {
	if (animation || !next)
		return false;
	animation = std::move(next);
	clock = std::move(nextClock);
	position = std::min(animation->start, 0.f);
	starts++;
	curves.assign(actor.nodes.size(), -1);
	for (size_t i = 0; i < curves.size(); i++)
		for (size_t j = 0; j < animation->curves.size(); j++)
			if (animation->curves[j].node == actor.nodes[i].name) {
				curves[i] = int32_t(j);
				break;
			}
	return true;
}

void FacePlayer::Stop() {
	animation = nullptr;
	clock = nullptr;
}

void FacePlayer::Update(float seconds) { // 0xA11D60
	if (!animation)
		return;
	float heard;
	if (clock && clock->GetTime(heard) && std::isfinite(heard))
		position = heard;
	else if (seconds > 0.f)
		position += seconds;
	if (position >= animation->end)
		Stop();
}

void FacePlayer::GetValues(std::vector<float>& values) const {
	values.assign(actor.nodes.size(), 0.f);
	for (size_t i = 0; animation && i < values.size(); i++)
		if (curves[i] >= 0)
			values[i] = std::clamp(animation->curves[curves[i]].Get(position), actor.nodes[i].min, actor.nodes[i].max);
}

}
