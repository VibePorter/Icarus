#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <span>

namespace cdc {

// Linear xyz and angular xyz; the fourth lane of each group is padding.
// Runtime bodies hold velocities; a separate zeroed island array holds solved acceleration changes.
struct RagdollImpulseBody {
	std::array<float, 3> position {};
	std::array<float, 4> orientation {0.f, 0.f, 0.f, 1.f};
	std::array<float, 8> motion {};
};

struct RagdollImpulseMass {
	float inverseMass = 0.f;
	std::array<float, 9> inverseInertiaWorld {}; // three rows
};

// Retail 0x50A440 and 0x50A570: principal inertia before shape rotation.
// Box dimensions are full extents; capsule length excludes the end caps.
inline bool RagdollShapeInertia(bool box, float mass, float length,
    float radius, float secondRadius, std::array<float, 9>& inertia) {
    if (!std::isfinite(mass) || !std::isfinite(length) ||
        !std::isfinite(radius) || !std::isfinite(secondRadius) ||
        mass <= 0.f || length < 0.f || radius <= 0.f || (box && secondRadius <= 0.f)) return false;
    float x, y, z;
    if (box) {
        float a = length, b = 2.f*radius, c = 2.f*secondRadius;
        const float minimum = std::max({a,b,c}) * .2f;
        a = std::max(a,minimum); b = std::max(b,minimum); c = std::max(c,minimum);
        x = (b*b+c*c)*mass/12.f;
        y = mass*(a*a+c*c)/12.f;
        z = (a*a+b*b)*mass/12.f;
    } else {
        radius = std::max(radius,.2f*length);
        const float cylinderVolume = 3.1415927410125732f*radius*radius*length;
        const float hemisphereVolume = .6666666865348816f*radius*radius*radius;
        const float volume = cylinderVolume + 2.f*hemisphereVolume;
        const float cylinderMass = mass*cylinderVolume/volume;
        const float hemisphereMass = hemisphereVolume*mass/volume;
        const float offset = length*.5f + .375f*radius;
        x = .2593750059604645f*hemisphereMass*radius*radius*2.f +
            length*cylinderMass*length/12.f + .25f*cylinderMass*radius*radius +
            offset*offset*hemisphereMass*2.f;
        y = x;
        const float capAxial = radius*radius*hemisphereMass*.4000000059604645f;
        z = capAxial+capAxial+cylinderMass*.5f*radius*radius;
    }
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    inertia = {x,0,0,0,y,0,0,0,z};
    return true;
}

// Rotate a body-local tensor into world space, R I R^T. Quaternion basis
// vectors are columns here; this is independent of the engine's row matrices.
inline std::array<float, 9> RotateRagdollInertia(
    const std::array<float, 9>& local, const std::array<float, 4>& q);

// Retail 0x4F8730: invert symmetric inertia using its lower triangle.
// Output remains unchanged when the determinant is below retail's 1e-5 threshold.
// Nonfinite inputs are rejected here at the portable boundary.
inline bool InvertRagdollInertia(const std::array<float, 9>& m,
    std::array<float, 9>& inverse) {
    for (float value : m) if (!std::isfinite(value)) return false;
    const float a = m[0], b = m[4], c = m[8];
    const float d = m[3], e = m[6], f = m[7];
    const float x = b*c - f*f;
    const float y = e*f - d*c;
    const float z = f*d - e*b;
    const float determinant = z*e + y*d + a*x;
    if (!std::isfinite(determinant) || determinant < 1.e-5f) return false;
    const float scale = 1.f / determinant;
    const std::array<float, 9> result {
        scale*x, scale*y, scale*z,
        scale*y, scale*(a*c-e*e), scale*(e*d-a*f),
        scale*z, scale*(e*d-a*f), scale*(a*b-d*d)
    };
    for (float value : result) if (!std::isfinite(value)) return false;
    inverse = result;
    return true;
}

// Retail 0x4CF610 converts a row-basis 3x3 rotation to a quaternion.
inline std::array<float, 4> RagdollQuaternionFromRows(const std::array<float, 9>& m) {
	std::array<float, 4> q {};
	const float trace = m[0] + m[4] + m[8];
	if (trace > 0.f) {
		q = {m[5]-m[7], m[6]-m[2], m[1]-m[3], trace+1.f};
	} else if (m[0] >= m[4] && m[0] >= m[8]) {
		q = {1.f+m[0]-m[4]-m[8], m[3]+m[1], m[6]+m[2], m[5]-m[7]};
	} else if (m[4] >= m[8]) {
		q = {m[3]+m[1], 1.f-m[0]+m[4]-m[8], m[7]+m[5], m[6]-m[2]};
	} else {
		q = {m[6]+m[2], m[7]+m[5], 1.f-m[0]-m[4]+m[8], m[1]-m[3]};
	}
	const float norm = std::sqrt(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
	if (std::isfinite(norm) && norm > 0.f)
		for (float& component : q) component /= norm;
	return q;
}

// Turns by `b` and then by `a`
inline std::array<float, 4> RagdollMultiply(const std::array<float, 4>& a, const std::array<float, 4>& b) {
	return {a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
	        a[3]*b[1] + a[1]*b[3] + a[2]*b[0] - a[0]*b[2],
	        a[3]*b[2] + a[2]*b[3] + a[0]*b[1] - a[1]*b[0],
	        a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2]};
}

// Retail 0x4CECB0 rotates a vector by q * (v, 0) * conjugate(q).
inline std::array<float, 3> RotateRagdollVector(const std::array<float, 4>& q,
	const std::array<float, 3>& v) {
	const std::array<float, 3> qv {q[0], q[1], q[2]};
	const std::array<float, 3> t {
		2.f * (qv[1]*v[2] - qv[2]*v[1]),
		2.f * (qv[2]*v[0] - qv[0]*v[2]),
		2.f * (qv[0]*v[1] - qv[1]*v[0])
	};
	return {v[0] + q[3]*t[0] + qv[1]*t[2] - qv[2]*t[1],
	        v[1] + q[3]*t[1] + qv[2]*t[0] - qv[0]*t[2],
	        v[2] + q[3]*t[2] + qv[0]*t[1] - qv[1]*t[0]};
}

inline std::array<float, 9> RotateRagdollInertia(
    const std::array<float, 9>& local, const std::array<float, 4>& q) {
    const auto a = RotateRagdollVector(q,{1,0,0});
    const auto b = RotateRagdollVector(q,{0,1,0});
    const auto c = RotateRagdollVector(q,{0,0,1});
    const std::array<std::array<float,3>,3> columns {a,b,c};
    std::array<float,9> world {};
    for (size_t row=0; row<3; ++row)
        for (size_t col=0; col<3; ++col)
            for (size_t i=0; i<3; ++i)
                for (size_t j=0; j<3; ++j)
                    world[row*3+col] += columns[i][row]*local[i*3+j]*columns[j][col];
    return world;
}

// Retail 0x4F9240: q += (dt/2 * angularVelocity) * q, then normalize.
inline void IntegrateRagdollOrientation(std::array<float, 4>& q,
	const std::array<float, 3>& angularVelocity, float dt) {
	const float x = angularVelocity[0] * (dt * 0.5f);
	const float y = angularVelocity[1] * (dt * 0.5f);
	const float z = angularVelocity[2] * (dt * 0.5f);
	const std::array<float, 4> next {
		q[0] + x*q[3] + y*q[2] - z*q[1],
		q[1] + y*q[3] + z*q[0] - x*q[2],
		q[2] + z*q[3] + x*q[1] - y*q[0],
		q[3] - x*q[0] - y*q[1] - z*q[2]
	};
	const float norm = std::sqrt(next[0]*next[0] + next[1]*next[1] +
	                             next[2]*next[2] + next[3]*next[3]);
	if (std::isfinite(norm) && norm > 0.f)
		for (size_t i = 0; i < 4; ++i) q[i] = next[i] / norm;
}

// The free-motion part of retail 0x4F92F0. Shape-based correction follows it
// in retail and must run before this transform is accepted by the game.
inline void IntegrateRagdollBody(RagdollImpulseBody& body, float dt) {
	for (size_t axis = 0; axis < 3; ++axis)
		body.position[axis] += body.motion[axis] * dt;
	IntegrateRagdollOrientation(body.orientation,
		{body.motion[4], body.motion[5], body.motion[6]}, dt);
}

// Retail 0x512AF0 damps the linear and angular velocity channels separately.
inline void DampRagdollBody(RagdollImpulseBody& body, float dt,
	float linearDamping, float angularDamping) {
	const float linear = std::clamp(1.f - linearDamping * dt, 0.f, 1.f);
	const float angular = std::clamp(1.f - angularDamping * dt, 0.f, 1.f);
	for (size_t axis = 0; axis < 3; ++axis) {
		body.motion[axis] *= linear;
		body.motion[4 + axis] *= angular;
	}
}

struct RagdollImpulseRow {
	int32_t first = -1; // -1 is the immovable world
	uint32_t second = 0;
	std::array<float, 8> jacobianFirst {}, jacobianSecond {};
	std::array<float, 8> responseFirst {}, responseSecond {}; // inverse mass/inertia times Jacobian
	float bias = 0.f;
	float softness = 0.f;
	float inverseEffectiveMass = 0.f;
	float lower = 0.f, upper = 0.f;
	float impulse = 0.f;
};

// Retail 0x509050 emits three rows tying two rotating anchor points together.
// Arms are already rotated into world space; the caller supplies the bias,
// limits and masses during the later island-setup phases.
inline void BuildRagdollAnchorRows(std::span<RagdollImpulseRow, 3> rows,
	int32_t first, uint32_t second, const std::array<float, 3>& firstArm,
	const std::array<float, 3>& secondArm) {
	for (size_t axis = 0; axis < 3; ++axis) {
		RagdollImpulseRow& row = rows[axis];
		row.first = first;
		row.second = second;
		row.jacobianFirst = {};
		row.jacobianSecond = {};
		row.jacobianFirst[axis] = -1.f;
		row.jacobianSecond[axis] = 1.f;
		const size_t next = (axis + 1) % 3, previous = (axis + 2) % 3;
		row.jacobianFirst[4 + next] = -firstArm[previous];
		row.jacobianFirst[4 + previous] = firstArm[next];
		row.jacobianSecond[4 + next] = secondArm[previous];
		row.jacobianSecond[4 + previous] = -secondArm[next];
	}
}

// Retail 0x4FA450: a world-contact normal row at a point on a rotating body.
// Penetration bias and the material impulse bound are supplied by the contact stage.
inline void BuildRagdollContactRow(RagdollImpulseRow& row, uint32_t body,
	const std::array<float, 3>& arm, const std::array<float, 3>& normal) {
	row.first = -1;
	row.second = body;
	row.jacobianFirst = {};
	row.jacobianSecond = {};
	for (size_t axis = 0; axis < 3; ++axis) row.jacobianSecond[axis] = normal[axis];
	row.jacobianSecond[4] = arm[1]*normal[2] - arm[2]*normal[1];
	row.jacobianSecond[5] = arm[2]*normal[0] - arm[0]*normal[2];
	row.jacobianSecond[6] = arm[0]*normal[1] - arm[1]*normal[0];
}

// Two dynamic bodies in the normal row of 0x4FA450. The normal points
// from the first body towards the second, and the arms share a contact point.
inline void BuildRagdollPairContactRow(RagdollImpulseRow& row, uint32_t first, uint32_t second,
	const std::array<float, 3>& firstArm, const std::array<float, 3>& secondArm,
	const std::array<float, 3>& normal) {
	BuildRagdollContactRow(row, second, secondArm, normal);
	RagdollImpulseRow opposite;
	BuildRagdollContactRow(opposite, first, firstArm, {-normal[0], -normal[1], -normal[2]});
	row.first = int32_t(first);
	row.jacobianFirst = opposite.jacobianSecond;
	row.lower = 0.f;
	row.upper = 3.402823466e38f;
}

// Retail 0x501CC0: one angular constraint axis. The caller selects whether
// this row is locked, motorized or limited and supplies its bias and bounds.
inline void BuildRagdollAngularRow(RagdollImpulseRow& row, int32_t first,
	uint32_t second, const std::array<float, 3>& axis) {
	row.first = first;
	row.second = second;
	row.jacobianFirst = {};
	row.jacobianSecond = {};
	for (size_t component = 0; component < 3; ++component) {
		row.jacobianFirst[4 + component] = -axis[component];
		row.jacobianSecond[4 + component] = axis[component];
	}
}

// Retail 0x507930 records whether a limited axis is at either stop.
// Equality belongs to the stop, rather than the interior.
enum class RagdollAxisStop : uint8_t { Interior, Lower, Upper };
inline RagdollAxisStop RagdollLimitStop(float position, float lower, float upper) {
    return position <= lower ? RagdollAxisStop::Lower :
           position >= upper ? RagdollAxisStop::Upper : RagdollAxisStop::Interior;
}

struct RagdollAxisSettings {
    bool limited = false, motor = false, predictive = false;
    float position = 0.f, minimum = 0.f, maximum = 0.f;
    float targetSpeed = 0.f, maximumForce = 0.f;
    float predictionTime = 0.f, tolerance = 0.f;
    RagdollAxisStop stop = RagdollAxisStop::Interior;
};
struct RagdollAxisTerms {
    float error = 0.f, targetSpeed = 0.f;
    float lower = 0.f, upper = 0.f;
    // Torque applied to the first body before row preparation; negate for second.
    float firstTorque = 0.f;
};

// Retail 0x501CC0 scalar branch preparation, before timestep scaling in
// 0x512650. Forces here are not impulses; the caller owns timestep conversion.
inline bool RagdollAngularTerms(const RagdollAxisSettings& axis,
    RagdollAxisTerms& terms) {
    constexpr float unbounded = 3.402823466e38f;
    RagdollAxisTerms next {};
    if (axis.limited && axis.motor) {
        float low = axis.minimum, high = axis.maximum;
        if (axis.predictive) {
            const float travel = axis.targetSpeed*axis.predictionTime;
            low = std::max(axis.minimum-travel,axis.minimum);
            high = std::min(axis.maximum-travel,axis.maximum);
        }
        if (axis.position <= low) {
            next.error = (axis.position-axis.minimum)+axis.tolerance;
            next.lower = -axis.maximumForce;
            next.upper = unbounded;
            if (axis.targetSpeed > 0.f) {
                next.firstTorque = -axis.maximumForce;
                next.lower = 0.f;
            }
        } else if (axis.position >= high) {
            next.error = (axis.position-axis.maximum)-axis.tolerance;
            next.lower = -unbounded;
            next.upper = axis.maximumForce;
            if (axis.targetSpeed < 0.f) {
                next.firstTorque = axis.maximumForce;
                next.upper = 0.f;
            }
        } else {
            next.targetSpeed = axis.targetSpeed;
            next.lower = -axis.maximumForce;
            next.upper = axis.maximumForce;
        }
    } else if (axis.motor) {
        next.targetSpeed = axis.targetSpeed;
        next.lower = -axis.maximumForce;
        next.upper = axis.maximumForce;
    } else if (axis.limited && axis.stop == RagdollAxisStop::Lower) {
        next.error = (axis.position-axis.minimum)+axis.tolerance;
        next.upper = unbounded;
    } else if (axis.limited && axis.stop == RagdollAxisStop::Upper) {
        next.error = (axis.position-axis.maximum)-axis.tolerance;
        next.lower = -unbounded;
    } else return false;
    terms = next;
    return true;
}

// A reduced terrain manifold supplied by the collision stage (0x498740).
// Separation is signed: negative is penetration. Speed is measured before solve.
struct RagdollTerrainPoint {
    std::array<float,3> position {};
    float separation = 0.f, normalSpeed = 0.f;
};
struct RagdollTerrainMaterial {
    float restitution = 0.f, restitutionThreshold = 0.f;
    float contactAllowance = 0.f;
    // This is the prepared force budget at contact +0x78, not a friction coefficient.
    float tangentialForceBudget = 0.f;
    bool disableTangents = false;
};

// Retail 0x50EA40 constructs a stable tangent pair around a unit normal.
inline bool RagdollContactTangents(const std::array<float,3>& normal,
    std::array<float,3>& first, std::array<float,3>& second) {
    first = std::fabs(normal[2]) <= .5f ?
        std::array<float,3>{normal[1],-normal[0],0.f} :
        std::array<float,3>{normal[2],0.f,-normal[0]};
    const float norm = std::sqrt(first[0]*first[0]+first[1]*first[1]+first[2]*first[2]);
    if (!std::isfinite(norm) || norm <= 0.f) return false;
    for (float& value : first) value /= norm;
    second = {normal[1]*first[2]-normal[2]*first[1],
              normal[2]*first[0]-normal[0]*first[2],
              normal[0]*first[1]-normal[1]*first[0]};
    return true;
}

struct RagdollPreparedTerrainRow {
    RagdollImpulseRow row;
    float error = 0.f, targetSpeed = 0.f;
};

// World-only branch of retail 0x4FA450. Reduction and material preparation
// happen before this stage. Static terrain has no first-body Jacobian.
// Output capacity is checked before mutation; zero points emit no rows.
inline size_t BuildRagdollTerrainRows(uint32_t body, const std::array<float,3>& center,
    const std::array<float,3>& normal, std::span<const RagdollTerrainPoint> points,
    const RagdollTerrainMaterial& material, std::span<RagdollPreparedTerrainRow> out) {
    if (points.empty() || points.size() > 5) return 0;
    for (float value : center) if (!std::isfinite(value)) return 0;
    float normalSquare = 0.f;
    for (float value : normal) {
        if (!std::isfinite(value)) return 0;
        normalSquare += value*value;
    }
    if (!std::isfinite(normalSquare) || std::fabs(normalSquare-1.f) > .001f) return 0;
    for (const auto& point : points) {
        for (float value : point.position) if (!std::isfinite(value)) return 0;
        if (!std::isfinite(point.separation) || !std::isfinite(point.normalSpeed)) return 0;
    }
    if (!std::isfinite(material.restitution) || !std::isfinite(material.restitutionThreshold) ||
        !std::isfinite(material.contactAllowance) || !std::isfinite(material.tangentialForceBudget) ||
        material.tangentialForceBudget < 0.f) return 0;
    const bool friction = material.tangentialForceBudget > 0.f;
    const size_t count = points.size() + (friction && !material.disableTangents ? 2 : 0) +
                         (friction && points.size() > 1 ? 1 : 0);
    if (out.size() < count) return 0;
    std::array<float,3> tangentA {}, tangentB {};
    if (!RagdollContactTangents(normal,tangentA,tangentB)) return 0;
    std::array<float,3> centroid {};
    size_t written = 0;
    for (const auto& point : points) {
        std::array<float,3> arm {};
        for (size_t axis=0; axis<3; ++axis) {
            arm[axis] = point.position[axis]-center[axis];
            centroid[axis] += point.position[axis];
        }
        auto& prepared = out[written++];
        prepared = {};
        BuildRagdollContactRow(prepared.row,body,arm,normal);
        prepared.row.upper = 3.402823466e38f;
        prepared.error = std::min(point.separation+material.contactAllowance,0.f);
        if (material.restitution > 0.f && point.normalSpeed < -material.restitutionThreshold)
            prepared.targetSpeed = -point.normalSpeed*material.restitution;
    }
    const float reciprocal = 1.f/float(points.size());
    for (float& value : centroid) value *= reciprocal;
    const float budget = std::min(material.tangentialForceBudget,3.402823466e38f);
    if (friction && !material.disableTangents) {
        const std::array<float,3> arm {centroid[0]-center[0],centroid[1]-center[1],centroid[2]-center[2]};
        for (const auto& tangent : {tangentA,tangentB}) {
            auto& prepared = out[written++];
            prepared = {};
            BuildRagdollContactRow(prepared.row,body,arm,tangent);
            prepared.row.lower = -budget;
            prepared.row.upper = budget;
        }
    }
    if (friction && points.size() > 1) {
        float radiusSum = 0.f;
        for (const auto& point : points) {
            float square = 0.f;
            for (size_t axis=0; axis<3; ++axis) {
                const float distance = point.position[axis]-centroid[axis];
                square += distance*distance;
            }
            radiusSum += std::sqrt(square);
        }
        auto& prepared = out[written++];
        prepared = {};
        BuildRagdollAngularRow(prepared.row,-1,body,normal);
        const float torsion = budget*.5f*radiusSum*reciprocal;
        prepared.row.lower = -torsion;
        prepared.row.upper = torsion;
    }
    return written;
}

// Retail 0x512650: form M^-1 J and the diagonal effective mass of one row.
// The island provides its relaxation numerator and row regularizer separately.
inline void PrepareRagdollImpulseRow(RagdollImpulseRow& row,
	std::span<const RagdollImpulseMass> masses, float relaxation, float regularizer) {
	if (row.second >= masses.size() || row.first < -1 ||
	    (row.first >= 0 && size_t(row.first) >= masses.size())) return;
	auto response = [](const std::array<float, 8>& jacobian, const RagdollImpulseMass& mass,
	                   std::array<float, 8>& out) {
		for (size_t axis = 0; axis < 3; ++axis) {
			out[axis] = jacobian[axis] * mass.inverseMass;
			out[axis + 4] = mass.inverseInertiaWorld[axis * 3] * jacobian[4] +
			                mass.inverseInertiaWorld[axis * 3 + 1] * jacobian[5] +
			                mass.inverseInertiaWorld[axis * 3 + 2] * jacobian[6];
		}
		out[3] = out[7] = 0.f;
	};
	float diagonal = regularizer;
	if (row.first >= 0) {
		response(row.jacobianFirst, masses[row.first], row.responseFirst);
		for (size_t lane = 0; lane < 8; ++lane)
			diagonal += row.jacobianFirst[lane] * row.responseFirst[lane];
	}
	response(row.jacobianSecond, masses[row.second], row.responseSecond);
	for (size_t lane = 0; lane < 8; ++lane)
		diagonal += row.jacobianSecond[lane] * row.responseSecond[lane];
	row.inverseEffectiveMass = diagonal > 0.f ? relaxation / diagonal : 0.f;
}

// Retail 0x512650 prepares an acceleration residual, not an absolute
// velocity target. The solver's body array starts at zero and stores changes
// in acceleration; 0x513480 multiplies those changes by dt on writeback.
inline bool PrepareRagdollRowBias(RagdollImpulseRow& row,
    std::span<const RagdollImpulseBody> velocities,
    std::span<const std::array<float,8>> accelerations,
    float dt, float error, float targetSpeed, float errorReduction) {
    if (!std::isfinite(dt) || dt <= 0.f || velocities.size() != accelerations.size() ||
        row.second >= velocities.size() || row.first < -1 ||
        (row.first >= 0 && size_t(row.first) >= velocities.size())) return false;
    float bias = (targetSpeed-error*errorReduction)/dt;
    auto subtract = [&](uint32_t body, const std::array<float,8>& jacobian) {
        for (size_t lane : {size_t(0),size_t(1),size_t(2),size_t(4),size_t(5),size_t(6)})
            bias -= jacobian[lane]*(velocities[body].motion[lane]/dt + accelerations[body][lane]);
    };
    if (row.first >= 0) subtract(uint32_t(row.first),row.jacobianFirst);
    subtract(row.second,row.jacobianSecond);
    if (!std::isfinite(bias)) return false;
    row.bias = bias;
    return true;
}

inline void ApplyRagdollSolvedAcceleration(RagdollImpulseBody& body,
    const std::array<float,8>& external, const RagdollImpulseBody& solved, float dt) {
    for (size_t lane : {size_t(0),size_t(1),size_t(2),size_t(4),size_t(5),size_t(6)})
        body.motion[lane] += (external[lane]+solved.motion[lane])*dt;
}

// Retail 0x512D00: projected Gauss-Seidel on joint and contact rows.
// Row generation (0x509410/0x4FA450) and effective masses (0x512650)
// are separate stages. Arrays are owned by the caller for the whole solve.
inline void SolveRagdollImpulseRows(std::span<RagdollImpulseBody> bodies,
	std::span<RagdollImpulseRow> rows, uint32_t iterations) {
	for (uint32_t pass = 0; pass < iterations; ++pass) {
		for (RagdollImpulseRow& row : rows) {
			if (row.second >= bodies.size() || row.first < -1 ||
			    (row.first >= 0 && size_t(row.first) >= bodies.size())) continue;
			float residual = row.bias - row.softness * row.impulse;
			if (row.first >= 0)
				for (size_t lane = 0; lane < 8; ++lane)
					residual -= row.jacobianFirst[lane] * bodies[row.first].motion[lane];
			for (size_t lane = 0; lane < 8; ++lane)
				residual -= row.jacobianSecond[lane] * bodies[row.second].motion[lane];
			const float next = std::clamp(row.impulse + residual * row.inverseEffectiveMass,
			                              row.lower, row.upper);
			const float delta = next - row.impulse;
			row.impulse = next;
			if (row.first >= 0)
				for (size_t lane = 0; lane < 8; ++lane)
					bodies[row.first].motion[lane] += row.responseFirst[lane] * delta;
			for (size_t lane = 0; lane < 8; ++lane)
				bodies[row.second].motion[lane] += row.responseSecond[lane] * delta;
		}
	}
}

}
