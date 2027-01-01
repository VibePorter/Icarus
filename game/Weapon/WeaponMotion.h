#pragma once

// What the weapon in the hands does, for its picture only. This part knows only times, WeaponModel.h
// shows it.
class WeaponMotion {
public:
	enum Kind { Hidden, Draw, Idle, Fire, Reload, Holster };
	struct Lengths { float draw = 0.f, fire = 0.f, holster = 0.f; }; // seconds

	// What the weapon is like now. `fired` is true in the frame of a shot. Returns whether it is
	// taken out from now on.
	bool Update(const Lengths& lengths, bool drawn, bool fired, bool reloading, float seconds);
	void Hide() { Start(Hidden); }

	Kind Now() const { return kind; }
	float Seconds() const { return time; } // since it began

private:
	Kind kind = Hidden;
	float time = 0.f;

	void Start(Kind next) { kind = next; time = 0.f; }
};
