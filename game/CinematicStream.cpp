#include <algorithm>
#include <cmath>
#include <cstring>
#include "CinematicStream.h"

using cdc::Matrix;

namespace {

constexpr uint32_t firstSegment = 0x800;
constexpr uint32_t windowSize = 0x40000;
constexpr uint32_t maxChannels = 0x20000; // the largest installed file has about 13000

struct Reader {
	const char *data;
	uint32_t size, at = 0;
	bool good = true;

	uint32_t Word() {
		uint32_t value = 0;
		if (size - at < 4) {
			good = false;
		} else {
			std::memcpy(&value, data + at, 4);
			at += 4;
		}
		return value;
	}
	float Number() {
		const uint32_t word = Word();
		float value;
		std::memcpy(&value, &word, 4);
		if (!std::isfinite(value))
			good = false;
		return value;
	}
	// Whether the whole list can be there, before anything is allocated for it
	uint32_t Count(uint32_t bytesEach) {
		const uint32_t count = Word();
		if (count > (size - at) / bytesEach)
			good = false;
		return good ? count : 0;
	}
	void Skip(uint32_t count, uint32_t bytesEach) {
		if (good && count <= (size - at) / bytesEach)
			at += count * bytesEach;
		else
			good = false;
	}
};

Matrix Transform(const float *q, const float *scale, const float *position) {
	const float x = q[0], y = q[1], z = q[2], w = q[3];
	const float rows[3][3] = {
		{1 - 2*(y*y + z*z), 2*(x*y - w*z), 2*(x*z + w*y)},
		{2*(x*y + w*z), 1 - 2*(x*x + z*z), 2*(y*z - w*x)},
		{2*(x*z - w*y), 2*(y*z + w*x), 1 - 2*(x*x + y*y)}};
	Matrix m = cdc::identity4x4;
	for (int column = 0; column < 3; column++)
		for (int row = 0; row < 3; row++)
			m.m[column][row] = rows[row][column] * scale[row]; // 0x4CDAA0, after the rotation
	for (int row = 0; row < 3; row++)
		m.m[3][row] = position[row];
	return m;
}

void Quaternion(const float *euler, float *q) { // 0x4CE6A0, about x first, then y, then z
	const float cx = std::cos(euler[0] / 2), sx = std::sin(euler[0] / 2);
	const float cy = std::cos(euler[1] / 2), sy = std::sin(euler[1] / 2);
	const float cz = std::cos(euler[2] / 2), sz = std::sin(euler[2] / 2);
	q[0] = sx*cy*cz - cx*sy*sz;
	q[1] = cx*sy*cz + sx*cy*sz;
	q[2] = cx*cy*sz - sx*sy*cz;
	q[3] = cx*cy*cz + sx*sy*sz;
}

void Slerp(const float *a, const float *b, float t, float *q) { // 0x4CF750
	float dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
	const float sign = dot < 0 ? -1.f : 1.f; // the short way
	dot *= sign;
	float from = 1 - t, to = t;
	if (dot < 0.9999f) {
		const float angle = std::acos(dot), sine = std::sin(angle);
		from = std::sin(from * angle) / sine;
		to = std::sin(to * angle) / sine;
	}
	float length = 0;
	for (int i = 0; i < 4; i++) {
		q[i] = a[i] * from + b[i] * sign * to;
		length += q[i] * q[i];
	}
	length = std::sqrt(length);
	for (int i = 0; i < 4; i++)
		q[i] /= length;
}

// Channels from the first one of an anchor or a camera
enum { Scale = 0, Rotation = 3, Position = 6, AnchorChannels = 9, Fov = 9, Flags = 10, CameraChannels = 16 };
enum { Cut = 1, Active = 4 };
// Channels from the first one of an actor, then of each of its bones
enum { ActorFlags = 2, ActorChannels = 3, BoneFlags = 9, BoneChannels = 14 };
enum { IgnoreParentScale = 1, FollowRoot = 2 };

Matrix PlaceMatrix(const CinematicPlace& place) {
	Matrix matrix;
	float angles[4] {place.rotation[0], place.rotation[1], place.rotation[2], 0.f};
	matrix.Build_XYZOrder(angles);
	for (int row = 0; row < 3; row++)
		matrix.m[3][row] = place.position[row];
	return matrix;
}

uint32_t Bits(float flags) { return flags > 0.f && flags < 65536.f ? uint32_t(flags) : 0; }

}

float CinematicView::VerticalFov(float aspect) const { // 0x4801D0
	return 2 * std::atan(std::tan(fov / 2) / std::clamp(aspect, .01f, 16.f / 9.f));
}

const char *CinematicStream::Bytes(uint32_t offset, uint32_t count) {
	if (offset > size || count > size - offset)
		return nullptr;
	if (offset < windowStart || offset - windowStart > window.size() || count > window.size() - (offset - windowStart)) {
		window.resize(std::min(std::max(count, windowSize), size - offset));
		windowStart = offset;
		if (!source->Read(offset, window.data(), uint32_t(window.size()))) {
			window.clear();
			return nullptr;
		}
	}
	return window.data() + (offset - windowStart);
}

// The next segment about positions
bool CinematicStream::Next(Segment& segment) {
	while (const char *header = Bytes(position, 16)) {
		uint32_t words[2]; // type and size
		std::memcpy(words, header, sizeof(words));
		const uint32_t start = position + 16;
		if (words[1] > size - start)
			return false;
		const uint64_t next = (uint64_t(start) + words[1] + 15) & ~uint64_t(15);
		position = uint32_t(std::min<uint64_t>(next, size));
		if (words[0] == 1) {
			segment = {start, words[1]};
			return true;
		}
	}
	return false;
}

bool CinematicStream::Open(CinematicSource& from, uint32_t bytes) {
	*this = {};
	source = &from;
	size = bytes;
	position = firstSegment;
	failed = true;
	Segment segment;
	const char *data;
	uint32_t end;
	if (!Next(segment) || !(data = Bytes(segment.offset, segment.size)) || !Describe(data, segment.size, end))
		return false;
	// The first frame follows in the same segment
	if (!Decode(data + end, segment.size - end))
		return false;
	failed = false;
	return true;
}

bool CinematicStream::Describe(const char *data, uint32_t bytes, uint32_t& end) { // 0x480370
	Reader r {data, bytes};
	const uint32_t magic = r.Word(), version = r.Word(), length = r.Word();
	frames = r.Word();
	if (!r.good || magic != 0x43494E45 || version != 13 || frames < 2 || length > bytes - 8)
		return false;
	r.Skip(64, 1); // name
	r.Word(); // unit

	// The channels follow each other in the order of the description
	uint32_t count = 0;
	auto take = [&](uint64_t base, uint64_t channels) {
		if (base != count || channels > maxChannels - count)
			return r.good = false;
		count += uint32_t(channels);
		return r.good;
	};
	for (uint32_t i = r.Count(12); i-- && r.good;) {
		Anchor anchor {int32_t(r.Word()), int32_t(r.Word()), r.Word()};
		if (take(anchor.channel, AnchorChannels))
			anchors.push_back(anchor);
	}
	for (uint32_t i = r.Count(16); i-- && r.good;) {
		Actor actor {int32_t(r.Word()), int32_t(r.Word()), r.Count(64), 0, {}};
		// The channel is between the number of bones and their matrices
		actor.channel = r.Word();
		const uint32_t matrices = r.at;
		r.Skip(actor.bones, 64);
		if (!r.good)
			break;
		actor.bind.resize(actor.bones);
		Reader bind {data, bytes, matrices};
		for (cdc::Matrix& matrix : actor.bind)
			for (auto& column : matrix.m)
				for (float& number : column)
					number = bind.Number();
		r.good = bind.good;
		// In the file they lead from the bone to the model. 0x4D2030, which also takes out a scale. No file has one
		for (cdc::Matrix& matrix : actor.bind) {
			cdc::Matrix ofBone = matrix;
			cdc::OrthonormalInverse3x4(&matrix, ofBone);
		}
		const uint32_t blends = r.Word();
		r.Word();
		r.Skip(blends, 24);
		const uint32_t morphs = r.Word();
		r.Word();
		if (r.good && take(actor.channel, 14ull * actor.bones + 3 + 10ull * blends + morphs))
			actors.push_back(actor);
	}
	const uint32_t numCameras = r.Count(8);
	if (numCameras > 8)
		return false;
	for (uint32_t i = 0; i < numCameras && r.good; i++) {
		const Camera camera {r.Word()};
		const uint32_t extra = r.Word();
		if (take(camera.channel, uint64_t(CameraChannels) + extra))
			cameras.push_back(camera);
	}
	r.Word();
	for (uint32_t i = r.Count(8); i-- && r.good;) { // events
		r.Word();
		take(r.Word(), 1);
	}
	r.Word();
	if (r.good && r.at < length + 8) // not in all files
		for (Actor& actor : actors) {
			for (float& number : actor.end.position)
				number = r.Number();
			for (float& number : actor.end.rotation)
				number = r.Number();
			actor.endUnit = int32_t(r.Word());
			actor.hasEnd = true;
		}
	end = r.at;
	channels.assign(r.good ? count : 0, {});
	return r.good;
}

bool CinematicStream::Decode(const char *data, uint32_t bytes) { // 0x481180
	Reader r {data, bytes};
	r.Word(); // size
	if (r.Word() != decoded || !r.good) // in the file they are numbered from 0
		return false;
	for (Channel& channel : channels) {
		float value = channel.current;
		if (!channel.repeat) {
			const uint32_t word = r.Word();
			channel.changes = word >> 28;
			channel.repeat = word & 0xFFFFFFF;
			value = r.Number();
			if (!channel.repeat)
				return false;
		} else if (channel.changes) {
			value = r.Number();
		}
		if (!r.good)
			return false;
		channel.repeat--;
		channel.previous = decoded ? channel.current : value;
		channel.current = value;
	}
	decoded++;
	return true;
}

bool CinematicStream::Advance(uint32_t frame) {
	// The one after it is needed as well. The file ends with one that has no channels
	const uint32_t wanted = std::min(frame, frames - 1) + 1;
	while (!failed && decoded < wanted) {
		Segment segment;
		const char *data = Next(segment) ? Bytes(segment.offset, segment.size) : nullptr;
		failed = !data || !Decode(data, segment.size);
	}
	return !failed;
}

void CinematicStream::Place(const Anchor& anchor, const CinematicPlace& place) {
	const Channel *c = channels.data() + anchor.channel;
	const float euler[3] {c[Rotation].previous, c[Rotation + 1].previous, c[Rotation + 2].previous};
	const float one[3] {1.f, 1.f, 1.f}; // one file has another scale, which retail ignores (0x4D2030)
	const float position[3] {c[Position].previous, c[Position + 1].previous, c[Position + 2].previous};
	float q[4];
	Quaternion(euler, q);
	Matrix from = Transform(q, one, position), inverse;
	OrthonormalInverse3x4(&inverse, from);
	world = PlaceMatrix(place) * inverse; // 0x4816B6
}

// 0x47D760
Matrix CinematicStream::Local(uint32_t first, float fraction, float *scale) const {
	const Channel *c = channels.data() + first;
	float euler[2][3], ends[2][4], q[4], position[3];
	for (int i = 0; i < 3; i++) {
		euler[0][i] = c[Rotation + i].previous;
		euler[1][i] = c[Rotation + i].current;
		scale[i] = c[Scale + i].previous * (1 - fraction) + c[Scale + i].current * fraction;
		position[i] = c[Position + i].previous * (1 - fraction) + c[Position + i].current * fraction;
	}
	Quaternion(euler[0], ends[0]);
	Quaternion(euler[1], ends[1]);
	Slerp(ends[0], ends[1], fraction, q);
	return Transform(q, scale, position);
}

// 0x47DEC0. TODO: the last four channels of a bone, which characters of retail use for something else
bool CinematicStream::Pose(const Actor& actor, float fraction, const std::vector<CinematicBone>& bones, Matrix *matrices) const {
	if (channels.empty() || bones.empty() || bones[0].source < 0)
		return false;
	for (size_t i = 0; i < bones.size(); i++)
		if (bones[i].source >= int32_t(actor.bones) || bones[i].parent >= int32_t(i) || (bones[i].parent < 0 && bones[i].source < 0))
			return false;
	fraction = std::clamp(fraction, 0.f, 1.f);
	struct Bone { Matrix world; float scale[3]; };
	std::vector<Bone> posed(bones.size());
	for (size_t i = 0; i < bones.size(); i++) {
		const CinematicBone& bone = bones[i];
		Bone& to = posed[i];
		if (bone.source < 0) {
			to = posed[bone.parent];
			const Matrix& parent = matrices[bone.parent];
			matrices[i] = parent;
			for (int row = 0; row < 3; row++)
				matrices[i].m[3][row] += parent.m[0][row] * bone.pivot[0] + parent.m[1][row] * bone.pivot[1] + parent.m[2][row] * bone.pivot[2];
			continue;
		}
		const uint32_t first = actor.channel + ActorChannels + BoneChannels * uint32_t(bone.source);
		const uint32_t flags = Bits(channels[first + BoneFlags].previous);
		Matrix local = Local(first, fraction, to.scale);
		if (bone.parent < 0) {
			to.world = world * local;
		} else {
			if ((flags & IgnoreParentScale) && !(flags & FollowRoot))
				for (int row = 0; row < 3; row++)
					if (const float scale = posed[bone.parent].scale[row])
						for (int column = 0; column < 3; column++)
							local.m[column][row] /= scale;
			to.world = posed[flags & FollowRoot ? 0 : bone.parent].world * local;
		}
		matrices[i] = to.world * actor.bind[bone.source];
		for (int row = 0; row < 3; row++)
			matrices[i].m[3][row] = to.world.m[3][row];
	}
	return true;
}

bool CinematicStream::IsShown(const Actor& actor) const {
	return !channels.empty() && Bits(channels[actor.channel + ActorFlags].previous);
}

bool CinematicStream::Where(const Actor& actor, float fraction, CinematicPlace& place) const {
	Matrix matrix;
	if (!Pose(actor, fraction, {{0, -1, {}}}, &matrix))
		return false;
	place = CinematicPlaceOf(matrix);
	return true;
}

bool CinematicStream::End(const Actor& actor, const CinematicPlace *anchor, CinematicPlace& place) const { // 0x47FAF0
	if (!actor.hasEnd)
		return false;
	place = anchor ? CinematicPlaceOf(PlaceMatrix(*anchor) * PlaceMatrix(actor.end)) : actor.end;
	return true;
}

CinematicPlace CinematicPlaceOf(const Matrix& matrix) {
	float r[3][3]; // row, column
	for (int column = 0; column < 3; column++) {
		const float *c = matrix.m[column];
		const float length = std::sqrt(c[0]*c[0] + c[1]*c[1] + c[2]*c[2]);
		for (int row = 0; row < 3; row++)
			r[row][column] = length > 1e-6f ? c[row] / length : float(row == column);
	}
	CinematicPlace place {{0.f, std::asin(std::clamp(r[0][2], -1.f, 1.f)), 0.f}, {matrix.m[3][0], matrix.m[3][1], matrix.m[3][2]}};
	if (std::fabs(r[0][2]) < .99999f) {
		place.rotation[0] = std::atan2(-r[1][2], r[2][2]);
		place.rotation[2] = std::atan2(-r[0][1], r[0][0]);
	} else { // x and z turn about the same axis
		place.rotation[0] = std::atan2(r[2][1], r[1][1]);
	}
	return place;
}

bool CinematicStream::View(float fraction, CinematicView& view) const {
	if (cameras.empty() || channels.empty())
		return false;
	const Channel *c = channels.data() + cameras[0].channel;
	for (const Camera& camera : cameras) // 0x47EC00
		if (Bits(channels[camera.channel + Flags].previous) & Active) {
			c = channels.data() + camera.channel;
			break;
		}
	fraction = std::clamp(fraction, 0.f, 1.f);
	// 0x47CFC0, the camera jumps to the next frame. TODO: retail can also find jumps by their size
	if (Bits(c[Flags].current) & Cut)
		fraction = fraction < .5f ? 0.f : 1.f;

	auto between = [&](int channel) { return c[channel].previous * (1 - fraction) + c[channel].current * fraction; };
	float scale[3];
	const Matrix m = world * Local(uint32_t(c - channels.data()), fraction, scale);

	// It looks along its negative z axis, with y up
	view.matrix = cdc::identity4x4;
	view.position = {m.m[3][0], m.m[3][1], m.m[3][2], 1.f};
	for (int axis = 0; axis < 3; axis++) {
		const float *column = m.m[axis];
		const float length = std::sqrt(column[0]*column[0] + column[1]*column[1] + column[2]*column[2]);
		if (length < 1e-6f)
			return false;
		const float sign = axis == 2 ? -1.f : 1.f;
		float distance = 0;
		for (int i = 0; i < 3; i++) {
			view.matrix.m[i][axis] = sign * column[i] / length;
			distance += view.matrix.m[i][axis] * m.m[3][i];
		}
		view.matrix.m[3][axis] = -distance;
	}
	view.fov = between(Fov);
	return view.fov > .01f && view.fov < 3.1f;
}

bool CinematicIds(const std::vector<uint32_t>& root, std::vector<uint32_t>& ids) {
	if (root.size() < 2 || root[1] % 4 || root[1] < 4 || root[1] / 4 > root.size() - 1)
		return false;
	ids.assign(root.begin() + 2, root.begin() + 1 + root[1] / 4);
	return true;
}

bool CinematicBoneIds(const std::vector<uint32_t>& root, std::vector<std::vector<uint32_t>>& bones) { // 0x47DC60
	std::vector<uint32_t> ids;
	bones.clear();
	if (!CinematicIds(root, ids))
		return false;
	size_t at = 1 + root[1] / 4;
	if (at >= root.size() || root[at] > root.size() - at - 1)
		return false;
	for (uint32_t actors = root[at++]; actors--;) {
		if (at >= root.size() || root[at] > root.size() - at - 1) {
			bones.clear();
			return false;
		}
		const uint32_t count = root[at++];
		bones.emplace_back(root.begin() + at, root.begin() + at + count);
		at += count;
	}
	return true;
}
