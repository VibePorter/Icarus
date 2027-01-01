#include <algorithm>
#include <cmath>
#include "HitParticles.h"
#include "game/dtp/hiteffect.h"

using cdc::Vector;
using dtp::ParticleKind;

namespace {

constexpr float pi = 3.14159265f;

float around(const HitParticles::Random& random, float most) { return most ? (random() * 2.f - 1.f) * most : 0.f; }
float between(const HitParticles::Random& random, const float (&ends)[2]) { return ends[0] + (ends[1] - ends[0]) * random(); }
float mix(float a, float b, float part) { return a + (b - a) * part; }

// Where a value is between four keys, the first at 0. A key that is not after the one before ends the change.
struct Place { int from, to; float part; };
Place find(const float (&times)[4], float now) {
	int last = 0;
	for (int i = 1; i < 4 && times[i] > times[last]; last = i++)
		if (now < times[i])
			return {last, i, (now - times[last]) / (times[i] - times[last])};
	return {last, last, 0.f};
}

float speedFactor(const ParticleKind& kind, float now) {
	const uint32_t count = kind.speeds ? kind.numSpeeds & 15 : 0;
	if (!count)
		return 1.f;
	for (uint32_t i = 0; i < count; i++)
		if (now < kind.speeds[i].percent) {
			const auto& b = kind.speeds[i], &a = kind.speeds[i ? i - 1 : 0];
			return b.percent > a.percent ? mix(a.factor, b.factor, (now - a.percent) / (b.percent - a.percent)) : b.factor;
		}
	return kind.speeds[count - 1].factor;
}

}

uint32_t HitParticles::Find(const dtp::HitEffects& effects, uint32_t surface) {
	for (const auto& choice : effects.choices) {
		if (choice.bits == dtp::HitEffects::end)
			break;
		if (choice.Surface() == surface)
			return choice.effect;
	}
	return 0;
}

HitParticles::Look HitParticles::Particle::Now() const {
	const ParticleKind& k = *kind;
	const float now = life > 0.f ? std::min(age / life, 1.f) * 100.f : 100.f;
	Look look;
	const Place color = find({0.f, float(k.colorTimes[0]), float(k.colorTimes[1]), 100.f}, now);
	for (int i = 0; i < 4; i++)
		look.color[i] = mix(k.colors[color.from][i], k.colors[color.to][i], color.part) / 128.f;

	float sizes[4] {k.size0 + sizeRandom[0], k.size1 + sizeRandom[1], k.size2 + sizeRandom[2], k.size3};
	const float plain[4] {k.size0, k.size1, k.size2, k.size3};
	for (int i = 0; i < 4; i++)
		sizes[i] = i && plain[i] < 0.f ? sizes[i - 1] : std::max(sizes[i], 0.f);
	const auto time = [&](int i) { return float(k.sizeTimes[i] < 0 ? k.colorTimes[i] : k.sizeTimes[i]); };
	const Place size = find({0.f, time(0), time(1), 100.f}, now);
	look.width = look.height = mix(sizes[size.from], sizes[size.to], size.part);
	if (k.facing & ParticleKind::FollowsPath)
		look.height *= mix(k.stretch[size.from], k.stretch[size.to], size.part);
	return look;
}

void HitParticles::Emit(const Emitter& from, const Random& random) {
	const ParticleKind& k = *from.kind;
	if (particles.size() >= most)
		return;
	float at[3] {}, v[3];
	if (k.shape == ParticleKind::Box) {
		for (int i = 0; i < 3 && k.radius > 0.f; i++)
			at[i] = around(random, k.box[i]);
	} else {
		const float away = mix(k.innerRadius, k.radius, random()), turn = random() * 2.f * pi;
		const float z = k.shape == ParticleKind::Circle ? 0.f : k.shape == ParticleKind::HalfBall ? random() : around(random, 1.f);
		const float flat = std::sqrt(1.f - z * z);
		at[0] = std::cos(turn) * flat * away, at[1] = std::sin(turn) * flat * away, at[2] = z * away;
	}
	for (int i = 0; i < 3; i++) {
		at[i] += k.offset[i];
		v[i] = k.velocity[i] + around(random, k.velocityRandom[i]);
	}
	if (k.goesOutwards) {
		const float d[3] {at[0] - k.middle[0], at[1] - k.middle[1], at[2] - k.middle[2]};
		const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), speed = between(random, k.outwards);
		for (int i = 0; i < 3 && length > 0.f; i++)
			v[i] += d[i] / length * speed;
	}
	const auto turned = [&](const float (&p)[3], const Vector& o) {
		const Vector& r = from.right, &u = from.up, &n = from.normal;
		return Vector{o.x + r.x * p[0] + u.x * p[1] + n.x * p[2], o.y + r.y * p[0] + u.y * p[1] + n.y * p[2], o.z + r.z * p[0] + u.z * p[1] + n.z * p[2], o.w};
	};
	Particle p {&k, turned(at, from.at), turned(v, {0.f, 0.f, 0.f, 0.f}), from.right, from.up};
	p.age = 0.f;
	p.life = std::max(std::round(k.life + around(random, k.lifeRandom)), 1.f);
	p.angle = (k.angle + (random() - .5f) * k.angleRandom) * pi / 180.f;
	p.spin = (k.spin + around(random, k.spinRandom * .5f)) * pi / 180.f;
	p.sizeRandom[0] = around(random, k.size0Random);
	p.sizeRandom[1] = around(random, k.size1Random);
	p.sizeRandom[2] = around(random, k.size2Random);
	const uint32_t tiles = k.tiles ? k.tiles : uint32_t(k.columns * k.rows);
	p.tile = uint8_t((k.firstTile ? k.firstTile - 1u : 0u) + (tiles > 1 ? std::min(uint32_t(random() * tiles), tiles - 1) : 0u));
	particles.push_back(p);
}

void HitParticles::Start(const ParticleKind& kind, const Vector& at, const Vector& n, const Random& random) {
	// Two directions within the wall. Its x and y are not known to matter
	const Vector a = std::fabs(n.z) < .9f ? Vector{-n.y, n.x, 0.f, 0.f} : Vector{0.f, n.z, -n.y, 0.f};
	const float length = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
	if (!(length > 0.f))
		return;
	const Vector right {a.x / length, a.y / length, a.z / length, 0.f};
	const Vector up {n.y * right.z - n.z * right.y, n.z * right.x - n.x * right.z, n.x * right.y - n.y * right.x, 0.f};
	Emitter emitter {&kind, at, right, up, n, 0.f, 0.f};
	if (kind.emitFrames > 0) {
		emitter.left = std::max(kind.emitFrames + around(random, kind.emitFramesRandom * .5f), 1.f);
		if (emitters.size() < mostEmitters)
			emitters.push_back(emitter);
		return;
	}
	const int count = int(kind.count + around(random, kind.countRandom * .5f));
	for (int i = 0; i < count; i++)
		Emit(emitter, random);
}

void HitParticles::Update(float seconds, const Random& random) {
	const float frames = seconds * 30.f;
	for (Particle& p : particles) {
		const float step = std::min(frames, p.life - p.age);
		const float *a = p.kind->acceleration;
		const float factor = speedFactor(*p.kind, p.life > 0.f ? (p.age + step * .5f) / p.life * 100.f : 100.f) * step;
		p.position.x += (p.velocity.x + a[0] * step * .5f) * factor;
		p.position.y += (p.velocity.y + a[1] * step * .5f) * factor;
		p.position.z += (p.velocity.z + a[2] * step * .5f) * factor;
		p.velocity.x += a[0] * step, p.velocity.y += a[1] * step, p.velocity.z += a[2] * step;
		p.angle += p.spin * step;
		p.age += frames;
	}
	particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.age >= p.life; }), particles.end());
	for (Emitter& e : emitters) {
		const float step = std::min(frames, e.left), count = e.kind->count;
		e.due += (count < 0.f ? -1.f / count : count) * step;
		for (; e.due >= 1.f; e.due--)
			Emit(e, random);
		e.left -= frames;
	}
	emitters.erase(std::remove_if(emitters.begin(), emitters.end(), [](const Emitter& e) { return e.left <= 0.f; }), emitters.end());
}
