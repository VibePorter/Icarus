#include <algorithm>
#include <cmath>
#include "Collide.h"

namespace cdc {
namespace {

Vector add(VectorArg a, VectorArg b) { return {a.x + b.x, a.y + b.y, a.z + b.z, 0.f}; }
Vector sub(VectorArg a, VectorArg b) { return {a.x - b.x, a.y - b.y, a.z - b.z, 0.f}; }
Vector mul(VectorArg a, float s) { return {a.x * s, a.y * s, a.z * s, 0.f}; }
float dot(VectorArg a, VectorArg b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector cross(VectorArg a, VectorArg b) {
	return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x, 0.f};
}
float clamp01(float v) { return v > 0.f ? std::min(v, 1.f) : 0.f; }

constexpr float epsilon = 1.1920929e-5f;
constexpr uint32_t maxStack = 64; // shipped trees are up to 27 deep

// Calls visit(first, count) for the faces of leaves whose box passes. Damaged trees end early: children
// come after their parent, everything outside of the arrays is skipped, and no more nodes are visited
// than there are.
template<class Test, class Visit>
void walk(const CollisionMesh& mesh, Test test, Visit visit) {
	if (!mesh.numNodes || !mesh.nodes || !mesh.faces || !mesh.vertices || mesh.vertexFormat != 1)
		return;
	struct Entry { uint32_t node; float order; } stack[maxStack];
	uint32_t size = 0;
	float order;
	if (test(mesh.nodes[0], order))
		stack[size++] = {0, order};
	for (uint32_t visits = 0; size && visits < mesh.numNodes; visits++) {
		const uint32_t at = stack[--size].node;
		const CollisionNode& node = mesh.nodes[at];
		if (!test(node, order)) // a closer hit can rule it out by now
			continue;
		if (node.numFaces) {
			if (node.index < mesh.numFaces)
				visit(node.index, std::min<uint32_t>(node.numFaces, mesh.numFaces - node.index));
			continue;
		}
		Entry children[2];
		uint32_t count = 0;
		for (const uint32_t child : {at + 1, at + node.index})
			if (node.index && child < mesh.numNodes && test(mesh.nodes[child], order))
				children[count++] = {child, order};
		if (count == 2 && children[0].order < children[1].order)
			std::swap(children[0], children[1]); // the closer one first
		for (uint32_t i = 0; i < count && size < maxStack; i++)
			stack[size++] = children[i];
	}
}

bool vertices(const CollisionMesh& mesh, const CollisionFace& face, Vector (&out)[3]) {
	for (uint32_t i = 0; i < 3; i++) {
		if (face.vertices[i] >= mesh.numVertices)
			return false;
		const float *v = mesh.vertices[face.vertices[i]];
		out[i] = {v[0], v[1], v[2], 0.f};
	}
	return true;
}

bool lineEnters(VectorArg from, VectorArg delta, const float *min, const float *max, float end, float& enter) {
	enter = 0.f;
	for (uint32_t i = 0; i < 3; i++) {
		if (std::fabs(delta.vec128[i]) < 1e-12f) {
			if (from.vec128[i] < min[i] || from.vec128[i] > max[i])
				return false;
			continue;
		}
		const float a = (min[i] - from.vec128[i]) / delta.vec128[i], b = (max[i] - from.vec128[i]) / delta.vec128[i];
		enter = std::max(enter, std::min(a, b));
		end = std::min(end, std::max(a, b));
	}
	return enter <= end + 1e-5f; // flat boxes
}

bool lineHitsTriangle(VectorArg from, VectorArg delta, const Vector (&v)[3], CollideHit& hit) { // 0x48F920
	const Vector ab = sub(v[1], v[0]), ac = sub(v[2], v[0]), normal = cross(ab, ac);
	const float d = -dot(delta, normal);
	if (!(d > epsilon)) // parallel, or from behind
		return false;
	const Vector ap = sub(from, v[0]);
	const float t = dot(ap, normal);
	if (!(t >= 0.f) || !(t <= hit.fraction * d)) // these also rule out what is no number, as in retail
		return false;
	const Vector e = cross(ap, delta);
	const float u = dot(ac, e), w = -dot(ab, e);
	if (!(u >= -epsilon * d) || !(w >= -epsilon * d) || !(u + w <= (1.f + epsilon) * d))
		return false;
	hit.fraction = t / d;
	hit.normal = mul(normal, 1.f / std::sqrt(dot(normal, normal)));
	return true;
}

Vector closestOnSegment(VectorArg p, VectorArg a, VectorArg b) {
	const Vector ab = sub(b, a);
	const float square = dot(ab, ab);
	return square > 0.f ? add(a, mul(ab, clamp01(dot(sub(p, a), ab) / square))) : a;
}

// Closest points of two segments
void closestOfSegments(VectorArg a, VectorArg b, VectorArg c, VectorArg d, Vector& p, Vector& q) {
	const Vector u = sub(b, a), v = sub(d, c), w = sub(a, c);
	const float uu = dot(u, u), vv = dot(v, v), uv = dot(u, v), uw = dot(u, w), vw = dot(v, w);
	const float denominator = uu * vv - uv * uv;
	const float s = denominator > 1e-6f * uu * vv ? clamp01((uv * vw - vv * uw) / denominator) : 0.f;
	q = closestOnSegment(add(a, mul(u, s)), c, d);
	p = closestOnSegment(q, a, b);
	q = closestOnSegment(p, c, d);
}

// Whether the point is above or below the inside of the triangle, and by how much
bool overTriangle(VectorArg p, const Vector (&v)[3], VectorArg normal, float& height) {
	for (uint32_t i = 0; i < 3; i++)
		if (dot(cross(sub(v[(i + 1) % 3], v[i]), sub(p, v[i])), normal) < 0.f)
			return false;
	height = dot(sub(p, v[0]), normal);
	return true;
}

constexpr float onFace = 1e-3f; // in radii. What is closer to a face than this is neither before nor behind it.

// The shortest way out of the triangle for a capsule around a-b, if it touches it from the front
bool pushFromTriangle(VectorArg a, VectorArg b, float radius, const CollideTriangle& triangle, Vector& push) {
	const Vector (&v)[3] = triangle.vertices;
	Vector normal = cross(sub(v[1], v[0]), sub(v[2], v[0]));
	const float length = std::sqrt(dot(normal, normal));
	if (!(length > 0.f))
		return false;
	normal = mul(normal, 1.f / length);
	const float sides[] = {dot(sub(a, v[0]), normal), dot(sub(b, v[0]), normal)};
	if (std::min(sides[0], sides[1]) >= radius || std::max(sides[0], sides[1]) <= 0.f)
		return false;

	float best = radius * radius;
	Vector way {};
	bool found = false;
	auto consider = [&](VectorArg p, VectorArg q) {
		const Vector d = sub(p, q);
		const float square = dot(d, d);
		if (square < best) {
			best = square;
			way = d;
			found = true;
		}
	};
	for (const Vector *end : {&a, &b}) {
		float height;
		if (overTriangle(*end, v, normal, height))
			consider(*end, sub(*end, mul(normal, height)));
	}
	for (uint32_t i = 0; i < 3; i++) {
		Vector p, q;
		closestOfSegments(a, b, v[i], v[(i + 1) % 3], p, q);
		consider(p, q);
	}
	const float side = dot(way, normal);
	if (!found || !(side > onFace * radius)) // it is behind, beside or right on it
		return false;
	const float distance = std::sqrt(best);
	push = mul(way, (radius - distance) / distance);
	return true;
}

// Whether the triangle goes along the middle line of the capsule or ends at it. It gives no push then.
bool liesInMiddle(VectorArg a, VectorArg b, float radius, const CollideTriangle& triangle) {
	const Vector (&v)[3] = triangle.vertices;
	const float close = onFace * radius;
	const Vector normal = cross(sub(v[1], v[0]), sub(v[2], v[0]));
	const float length = std::sqrt(dot(normal, normal));
	if (!(length > 0.f))
		return false;
	for (const Vector *end : {&a, &b}) {
		float height;
		if (overTriangle(*end, v, normal, height) && std::fabs(height) <= close * length)
			return true;
	}
	for (uint32_t i = 0; i < 3; i++) {
		Vector p, q;
		closestOfSegments(a, b, v[i], v[(i + 1) % 3], p, q);
		const Vector d = sub(p, q);
		if (dot(d, d) <= close * close)
			return true;
	}
	return false;
}

bool pushFromCapsule(VectorArg a, VectorArg b, float radius, const CollideShape& shape, Vector& push) {
	const Vector half = mul(shape.axes[2], shape.half[2]);
	Vector p, q;
	closestOfSegments(a, b, sub(shape.center, half), add(shape.center, half), p, q);
	const Vector way = sub(p, q);
	const float distance = std::sqrt(dot(way, way)), reach = radius + shape.radius;
	if (distance >= reach)
		return false;
	if (distance < 1e-3f) { // right in the middle, for example two people in one place
		const Vector side = cross(shape.axes[2], {0.f, 0.f, 1.f, 0.f});
		const float length = std::sqrt(dot(side, side));
		push = length > 0.1f ? mul(side, reach / length) : Vector {reach, 0.f, 0.f, 0.f};
		return true;
	}
	push = mul(way, (reach - distance) / distance);
	return true;
}

// The way out of the deepest contact, or zero
Vector pushFromAll(const CollideBody& body, VectorArg position, const std::vector<CollideTriangle>& triangles, const std::vector<CollideShape>& capsules) {
	const float radius = body.radius;
	const Vector a = add(position, {0.f, 0.f, radius, 0.f}), b = add(a, {0.f, 0.f, std::max(body.height - 2.f * radius, 0.f), 0.f});
	Vector push, deepest {};
	float depth = 0.f;
	auto consider = [&] {
		const float square = dot(push, push);
		if (square > depth) {
			depth = square;
			deepest = push;
		}
	};
	for (const CollideTriangle& triangle : triangles)
		if (pushFromTriangle(a, b, radius, triangle, push))
			consider();
	for (const CollideShape& shape : capsules)
		if (pushFromCapsule(a, b, radius, shape, push))
			consider();
	return deepest;
}

Vector extent(const CollideShape& shape) { // half of the box around it
	Vector result {};
	for (uint32_t i = 0; i < 3; i++) {
		if (shape.radius > 0.f)
			result.vec128[i] = std::fabs(shape.axes[2].vec128[i]) * shape.half[2] + shape.radius;
		else
			for (uint32_t j = 0; j < 3; j++)
				result.vec128[i] += std::fabs(shape.axes[j].vec128[i]) * shape.half[j];
	}
	return result;
}

}

bool CollideLine(const CollisionMeshInstance& instance, VectorArg origin, VectorArg from, VectorArg to, uint8_t mask, CollideHit& hit) {
	if (!instance.mesh || (instance.flags & 2)) // TODO: turned ones, there are none in files
		return false;
	const CollisionMesh& mesh = *instance.mesh;
	const Vector start = sub(from, add(origin, instance.position)), delta = sub(to, from);
	float enter;
	if (!lineEnters(start, delta, instance.min.vec128, instance.max.vec128, hit.fraction, enter))
		return false;
	bool found = false;
	walk(mesh,
		[&](const CollisionNode& node, float& order) { return lineEnters(start, delta, node.min, node.max, hit.fraction, order); },
		[&](uint32_t first, uint32_t count) {
			for (uint32_t i = first; i < first + count; i++) {
				const CollisionFace& face = mesh.faces[i];
				Vector v[3];
				if ((face.flags & CollisionFace::NO_LINES) || !(face.mask & mask) || !vertices(mesh, face, v))
					continue;
				if (lineHitsTriangle(start, delta, v, hit)) {
					hit.face = &face;
					found = true;
				}
			}
		});
	return found;
}

bool CollideLine(const CollideTriangle& triangle, VectorArg from, VectorArg to, CollideHit& hit) {
	if (!lineHitsTriangle(from, sub(to, from), triangle.vertices, hit))
		return false;
	hit.face = nullptr;
	return true;
}

bool CollideLine(const CollideShape& shape, VectorArg from, VectorArg to, CollideHit& hit) {
	const Vector away = sub(from, shape.center), delta = sub(to, from);
	Vector start, way; // in the space of the shape
	for (uint32_t i = 0; i < 3; i++) {
		start.vec128[i] = dot(away, shape.axes[i]);
		way.vec128[i] = dot(delta, shape.axes[i]);
	}
	float fraction = hit.fraction;
	Vector normal {};
	if (shape.radius > 0.f) {
		const float a = shape.half[2], r = shape.radius;
		const float nearest = start.z - std::clamp(start.z, -a, a);
		if (start.x * start.x + start.y * start.y + nearest * nearest <= r * r)
			return false;
		bool found = false;
		// Entry into the round part: |start + way t|^2 = r^2, without z for the side
		auto enters = [&](float z, bool cap) {
			const float dz = cap ? way.z : 0.f, sz = cap ? start.z - z : 0.f;
			const float square = way.x * way.x + way.y * way.y + dz * dz;
			const float half = start.x * way.x + start.y * way.y + sz * dz;
			const float rest = start.x * start.x + start.y * start.y + sz * sz - r * r;
			const float root = half * half - square * rest;
			if (!(square > 0.f) || !(root >= 0.f))
				return;
			const float t = (-half - std::sqrt(root)) / square, at = start.z + way.z * t;
			if (t < 0.f || t > fraction || (!cap && std::fabs(at) > a))
				return;
			fraction = t;
			normal = {(start.x + way.x * t) / r, (start.y + way.y * t) / r, cap ? (at - z) / r : 0.f, 0.f};
			found = true;
		};
		enters(0.f, false);
		enters(a, true);
		enters(-a, true);
		if (!found)
			return false;
	} else {
		float enter = -1.f, leave = fraction;
		for (uint32_t i = 0; i < 3; i++) {
			const float s = start.vec128[i], d = way.vec128[i], h = shape.half[i];
			if (std::fabs(d) < 1e-12f) {
				if (std::fabs(s) > h)
					return false;
				continue;
			}
			const float t = (d > 0.f ? -h - s : h - s) / d;
			if (t > enter) {
				enter = t;
				normal = {};
				normal.vec128[i] = d > 0.f ? -1.f : 1.f;
			}
			leave = std::min(leave, (d > 0.f ? h - s : -h - s) / d);
		}
		if (enter < 0.f || enter > leave)
			return false;
		fraction = enter;
	}
	hit.fraction = fraction;
	hit.normal = add(add(mul(shape.axes[0], normal.x), mul(shape.axes[1], normal.y)), mul(shape.axes[2], normal.z));
	hit.face = nullptr;
	return true;
}

uint32_t CollideCapsuleSegmentContacts(VectorArg start, VectorArg end, float radius,
    const CollideTriangle& face, bool oneSided, CollideContactPoint *out, uint32_t capacity) {
    constexpr float retailSmall = 1.1920928955078125e-7f; // 0xA8DE74
    if (!out || !capacity || !std::isfinite(radius) || radius <= 0.f) return 0;
    for (const Vector* point : {&start,&end,&face.vertices[0],&face.vertices[1],&face.vertices[2]})
        for (size_t axis=0; axis<3; ++axis)
            if (!std::isfinite(point->vec128[axis])) return 0;
    const bool sphere = dot(sub(end,start),sub(end,start)) <= retailSmall;
    // Retail expands the triangle slightly about its centroid before contact tests.
    const Vector correction = mul(add(add(face.vertices[0],face.vertices[1]),face.vertices[2]),
                                  3.973643288190942e-6f);
    Vector v[3];
    for (size_t i=0; i<3; ++i) v[i] = sub(mul(face.vertices[i],1.000011920928955f),correction);
    Vector n = cross(sub(v[1],v[0]),sub(v[2],v[0]));
    const float square = dot(n,n);
    if (!std::isfinite(square) || square <= retailSmall) return 0;
    n = mul(n,1.f/std::sqrt(square));
    if (sphere) { // 0x493BF0: closest triangle region with authored edge eligibility
        const float side = dot(sub(start,v[0]),n);
        if ((oneSided && side < 0.f) || std::fabs(side) >= radius) return 0;
        const Vector ab = sub(v[1],v[0]), ac = sub(v[2],v[0]);
        const Vector ap = sub(start,v[0]), bp = sub(start,v[1]), cp = sub(start,v[2]);
        const float d1 = dot(ab,ap), d2 = dot(ac,ap), d3 = dot(ab,bp), d4 = dot(ac,bp);
        const float d5 = dot(ab,cp), d6 = dot(ac,cp);
        const float vc = d1*d4-d3*d2, vb = d5*d2-d1*d6, va = d3*d6-d5*d4;
        Vector nearest;
        uint8_t eligible = 0;
        bool onFace = false;
        if (d1 <= 0.f && d2 <= 0.f) { nearest = v[0]; eligible = 0x28; }
        else if (d3 >= 0.f && d4 <= d3) { nearest = v[1]; eligible = 0x18; }
        else if (vc <= 0.f && d1 >= 0.f && d3 <= 0.f) {
            nearest = add(v[0],mul(ab,d1/(d1-d3))); eligible = 8;
        } else if (d6 >= 0.f && d5 <= d6) { nearest = v[2]; eligible = 0x30; }
        else if (vb <= 0.f && d2 >= 0.f && d6 <= 0.f) {
            nearest = add(v[0],mul(ac,d2/(d2-d6))); eligible = 0x20;
        } else if (va <= 0.f && d4-d3 >= 0.f && d5-d6 >= 0.f) {
            nearest = add(v[1],mul(sub(v[2],v[1]),(d4-d3)/((d4-d3)+(d5-d6)))); eligible = 0x10;
        } else {
            const float inverse = 1.f/(va+vb+vc);
            nearest = add(add(v[0],mul(ab,vb*inverse)),mul(ac,vc*inverse));
            onFace = true;
        }
        if (!onFace && !(face.flags & eligible)) return 0;
        const Vector difference = sub(start,nearest);
        const float distanceSquare = dot(difference,difference);
        if (distanceSquare > radius*radius) return 0;
        const float distance = std::sqrt(distanceSquare);
        const Vector direction = onFace || distanceSquare <= retailSmall ? n : mul(difference,1.f/distance);
        out[0] = {nearest,direction,onFace ? std::fabs(side)-radius : distance-radius,face.surface};
        return 1;
    }
    const float a = dot(sub(start,v[0]),n), b = dot(sub(end,v[0]),n);
    if (oneSided && dot(sub(mul(add(start,end),.5f),v[0]),n) < 0.f) return 0;
    for (size_t axis=0; axis<3; ++axis) {
        const float low = std::min({v[0].vec128[axis],v[1].vec128[axis],v[2].vec128[axis]});
        const float high = std::max({v[0].vec128[axis],v[1].vec128[axis],v[2].vec128[axis]});
        if (std::min(start.vec128[axis],end.vec128[axis])-radius > high ||
            low > std::max(start.vec128[axis],end.vec128[axis])+radius) return 0;
    }
    if ((!oneSided && a+radius < 0.f && b+radius < 0.f) ||
        (a-radius > 0.f && b-radius > 0.f)) return 0;
    auto inside = [&](VectorArg point) {
        for (size_t i=0; i<3; ++i)
            if (!(dot(cross(sub(v[(i+1)%3],v[i]),sub(point,v[i])),n) > 0.f)) return false;
        return true;
    };
    const bool firstInside = inside(start), secondInside = inside(end);
    uint32_t count = 0;
    auto emit = [&](VectorArg position, VectorArg normal, float separation) {
        out[count++] = {position,normal,separation,face.surface};
    };
    if (firstInside && a-radius < 0.f) emit(sub(start,mul(n,radius)),n,a-radius);
    if (count < capacity && secondInside && b-radius < 0.f)
        emit(sub(end,mul(n,radius)),n,b-radius);
    if (count == capacity || (firstInside && secondInside)) return count;
    // Retail 0x4955A0: closest points of an enabled triangle edge and the capsule axis.
    auto closest = [&](VectorArg edgeStart, VectorArg edgeEnd, Vector& edge, Vector& capsule) {
        const Vector u = sub(edgeEnd,edgeStart), w = sub(edgeStart,start), d = sub(end,start);
        const float uu = dot(u,u), dd = dot(d,d), ud = dot(u,d), uw = dot(u,w), dw = dot(d,w);
        float t = 0.f, q = 0.f;
        if (uu <= retailSmall || dd <= retailSmall) {
            if (uu >= retailSmall) t = clamp01(-uw/uu);
            else if (dd >= retailSmall) q = clamp01(dw/dd);
        } else {
            const float determinant = dd*uu-ud*ud;
            if (determinant > retailSmall) t = clamp01((ud*dw-uw*dd)/determinant);
            q = (ud*t+dw)/dd;
            if (q < 0.f) { q = 0.f; t = clamp01(-uw/uu); }
            else if (q > 1.f) { q = 1.f; t = clamp01((ud-uw)/uu); }
        }
        edge = add(edgeStart,mul(u,t)); capsule = add(start,mul(d,q));
    };
    for (uint32_t i=0; i<3 && count<2 && count<capacity; ++i) {
        if (!(face.flags & (8u<<i))) continue;
        Vector edge, capsule;
        closest(v[i],v[(i+1)%3],edge,capsule);
        Vector direction = sub(capsule,edge);
        const float distanceSquare = dot(direction,direction);
        if (distanceSquare > radius*radius) continue;
        const float distance = std::sqrt(distanceSquare);
        direction = distanceSquare < retailSmall ? n : mul(direction,1.f/distance);
        emit(sub(capsule,mul(direction,radius)),direction,distance-radius);
    }
    return count;
}

void CollideGather(const CollisionMeshInstance& instance, VectorArg origin, VectorArg min, VectorArg max, uint8_t mask, std::vector<CollideTriangle>& out) {
	if (!instance.mesh || (instance.flags & 2))
		return;
	const CollisionMesh& mesh = *instance.mesh;
	const Vector position = add(origin, instance.position), low = sub(min, position), high = sub(max, position);
	auto overlaps = [&](const float *a, const float *b) {
		for (uint32_t i = 0; i < 3; i++)
			if (!(a[i] <= high.vec128[i] && b[i] >= low.vec128[i]))
				return false;
		return true;
	};
	if (!overlaps(instance.min.vec128, instance.max.vec128))
		return;
	walk(mesh,
		[&](const CollisionNode& node, float& order) { order = 0.f; return overlaps(node.min, node.max); },
		[&](uint32_t first, uint32_t count) {
			for (uint32_t i = first; i < first + count; i++) {
				Vector v[3];
				if (!(mesh.faces[i].mask & mask) || !vertices(mesh, mesh.faces[i], v))
					continue;
				float a[3], b[3];
				for (uint32_t j = 0; j < 3; j++) {
					a[j] = std::min({v[0].vec128[j], v[1].vec128[j], v[2].vec128[j]});
					b[j] = std::max({v[0].vec128[j], v[1].vec128[j], v[2].vec128[j]});
				}
				if (overlaps(a, b))
					out.push_back({{add(v[0], position), add(v[1], position), add(v[2], position)},
					mesh.faces[i].flags, mesh.faces[i].surface});
			}
		});
}

bool CollideNear(const CollideShape& shape, VectorArg min, VectorArg max) {
	const Vector half = extent(shape);
	for (uint32_t i = 0; i < 3; i++)
		if (!(shape.center.vec128[i] - half.vec128[i] <= max.vec128[i] && shape.center.vec128[i] + half.vec128[i] >= min.vec128[i]))
			return false;
	return true;
}

void CollideAddBox(const CollideShape& box, std::vector<CollideTriangle>& out) {
	for (uint32_t i = 0; i < 3; i++) {
		for (const float sign : {1.f, -1.f}) {
			const Vector middle = add(box.center, mul(box.axes[i], box.half[i] * sign));
			// The sign and the handedness of the axes decide which way around the front is
			Vector u = mul(box.axes[(i + 1) % 3], box.half[(i + 1) % 3]);
			const Vector v = mul(box.axes[(i + 2) % 3], box.half[(i + 2) % 3]);
			if (dot(cross(u, v), box.axes[i]) * sign < 0.f)
				u = mul(u, -1.f);
			const Vector a = sub(sub(middle, u), v), b = sub(add(middle, u), v);
			const Vector c = add(add(middle, u), v), d = add(sub(middle, u), v);
			out.push_back({{a, b, c}});
			out.push_back({{a, c, d}});
		}
	}
}

bool CollideAddHull(const std::vector<Vector>& points, std::vector<CollideTriangle>& out) {
	if (points.size() < 4 || points.size() > collideMaxHullPoints)
		return false;
	CollideBounds bounds;
	for (const Vector& p : points) {
		if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
			return false;
		bounds.add(p);
	}
	const Vector size = sub(bounds.max, bounds.min);
	const float thick = std::max({size.x, size.y, size.z}) * 1e-4f;
	if (!(thick > 0.f) || !std::isfinite(dot(size, size)))
		return false;

	// The first four points, as far apart as possible
	const uint32_t count = uint32_t(points.size());
	uint32_t first[4] {};
	auto farthest = [&](uint32_t to, auto distance) {
		float most = 0.f;
		for (uint32_t i = 0; i < count; i++)
			if (const float d = std::fabs(distance(points[i])); d > most) {
				most = d;
				first[to] = i;
			}
		return most;
	};
	const Vector start = points[0];
	if (!(farthest(1, [&](VectorArg p) { const Vector d = sub(p, start); return std::sqrt(dot(d, d)); }) > thick))
		return false;
	Vector along = sub(points[first[1]], start);
	along = mul(along, 1.f / std::sqrt(dot(along, along)));
	if (!(farthest(2, [&](VectorArg p) { const Vector d = cross(sub(p, start), along); return std::sqrt(dot(d, d)); }) > thick))
		return false;
	Vector normal = cross(along, sub(points[first[2]], start));
	normal = mul(normal, 1.f / std::sqrt(dot(normal, normal)));
	if (!(farthest(3, [&](VectorArg p) { return dot(sub(p, start), normal); }) > thick))
		return false;
	if (dot(sub(points[first[3]], start), normal) > 0.f)
		std::swap(first[1], first[2]);

	// Then each point replaces the faces it can see
	struct Face { uint32_t v[3]; Vector normal; bool seen; };
	std::vector<Face> faces;
	auto addFace = [&](uint32_t a, uint32_t b, uint32_t c) {
		Vector n = cross(sub(points[b], points[a]), sub(points[c], points[a]));
		const float length = std::sqrt(dot(n, n));
		faces.push_back({{a, b, c}, length > 0.f ? mul(n, 1.f / length) : Vector {}, false});
	};
	addFace(first[0], first[1], first[2]);
	addFace(first[0], first[3], first[1]);
	addFace(first[1], first[3], first[2]);
	addFace(first[2], first[3], first[0]);
	std::vector<std::pair<uint32_t, uint32_t>> edges;
	for (uint32_t i = 0; i < count; i++) {
		edges.clear();
		for (Face& face : faces)
			if ((face.seen = dot(sub(points[i], points[face.v[0]]), face.normal) > thick * 0.1f))
				for (uint32_t j = 0; j < 3; j++)
					edges.push_back({face.v[j], face.v[(j + 1) % 3]});
		if (edges.empty())
			continue;
		faces.erase(std::remove_if(faces.begin(), faces.end(), [](const Face& face) { return face.seen; }), faces.end());
		for (const auto& edge : edges)
			if (std::find(edges.begin(), edges.end(), std::make_pair(edge.second, edge.first)) == edges.end())
				addFace(edge.first, edge.second, i);
	}
	const size_t before = out.size();
	for (const Face& face : faces) {
		if (!(dot(face.normal, face.normal) > 0.f)) // points in a row
			continue;
		for (const Vector& p : points)
			if (dot(sub(p, points[face.v[0]]), face.normal) > thick * 4.f) { // rounding went wrong
				out.resize(before);
				return false;
			}
		out.push_back({{points[face.v[0]], points[face.v[1]], points[face.v[2]]}});
	}
	return true;
}

void CollideBounds::add(VectorArg point) {
	for (uint32_t i = 0; i < 3; i++) {
		min.vec128[i] = std::min(min.vec128[i], point.vec128[i]);
		max.vec128[i] = std::max(max.vec128[i], point.vec128[i]);
	}
}

void CollideBounds::add(const CollideShape& shape) {
	const Vector half = extent(shape);
	add(sub(shape.center, half));
	add(cdc::add(shape.center, half));
}

bool CollideBounds::touches(VectorArg low, VectorArg high) const {
	for (uint32_t i = 0; i < 3; i++)
		if (!(min.vec128[i] <= high.vec128[i] && max.vec128[i] >= low.vec128[i]))
			return false;
	return true;
}

bool CollideBounds::touches(VectorArg from, VectorArg to, float fraction) const {
	float enter;
	return min.x <= max.x && lineEnters(from, sub(to, from), min.vec128, max.vec128, fraction, enter);
}

Vector CollideMove(const CollideBody& body, VectorArg from, VectorArg delta,
	const std::vector<CollideTriangle>& triangles, const std::vector<CollideShape>& capsules)
{
	const float radius = body.radius;
	float distance = std::sqrt(dot(delta, delta));
	Vector way = delta;
	if (!(distance < radius * collideMaxDistance)) { // more would leave the gathered area
		if (!std::isfinite(distance) || !(radius > 0.f))
			return from;
		way = mul(way, radius * collideMaxDistance / distance);
		distance = radius * collideMaxDistance;
	}
	// The middle line of the body must not get to the other side of a face within a step
	const uint32_t steps = std::max(1u, uint32_t(std::ceil(distance / (radius * 0.5f))));
	const Vector step = mul(way, 1.f / float(steps));
	Vector position = {from.x, from.y, from.z, 0.f};
	// Gives way to the deepest contact again and again. Otherwise the edges inside of a flat wall would
	// push sideways. False if the body is squeezed between things.
	auto settle = [&] {
		for (uint32_t round = 0; round < 16; round++) {
			const Vector push = pushFromAll(body, position, triangles, capsules);
			position = add(position, push);
			if (dot(push, push) <= radius * radius * 1e-6f)
				return true;
		}
		return false;
	};
	// Neither pushing nor moving freely may bring the middle line to the other side of a wall
	auto passes = [&](VectorArg a, VectorArg b) {
		for (const float z : {radius, std::max(body.height - radius, radius)}) {
			const Vector end {0.f, 0.f, z, 0.f};
			CollideHit hit;
			for (const CollideTriangle& triangle : triangles)
				if (CollideLine(triangle, add(a, end), add(b, end), hit))
					return true;
		}
		return false;
	};
	if (!settle() || passes(from, position)) {
		const Vector to = add(from, way);
		return passes(from, to) ? Vector {from.x, from.y, from.z, 0.f} : to;
	}
	if (!(distance > 0.f))
		return position;
	for (uint32_t i = 0; i < steps; i++) {
		const Vector before = position;
		position = add(position, step);
		if (!settle() || passes(before, position))
			return before;
	}
	return position;
}

bool CollideFits(const CollideBody& body, VectorArg at, const std::vector<CollideTriangle>& triangles, const std::vector<CollideShape>& capsules) {
	const Vector push = pushFromAll(body, at, triangles, capsules);
	if (dot(push, push) > body.radius * body.radius * 4e-4f)
		return false;
	// Something that goes through the middle has no way out, so look for it along the middle
	const Vector low = add(at, {0.f, 0.f, body.radius, 0.f}), high = add(at, {0.f, 0.f, std::max(body.height - body.radius, body.radius), 0.f});
	CollideHit hit;
	for (const CollideTriangle& triangle : triangles)
		if (CollideLine(triangle, low, high, hit) || CollideLine(triangle, high, low, hit) || liesInMiddle(low, high, body.radius, triangle))
			return false;
	return true;
}

}
