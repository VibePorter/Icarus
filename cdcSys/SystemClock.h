#pragma once
#include <cstdint>

#ifdef _WIN32
	// TODO: check this
	#include <stdio.h>
	#include <intrin.h>
	#pragma intrinsic(__rdtsc)
#elif defined(__x86_64__) || defined(__i386__)
	#include <x86intrin.h>
#else
	#include <chrono>
#endif

namespace cdc {

#if defined(_WIN32) || defined(__x86_64__) || defined(__i386__)
inline uint64_t GetSystemTicks() { return __rdtsc(); }
#else
// Callers budget their work in TSC ticks of a PC with a clock of some GHz. The ARM counter is
// much slower (24 MHz on early Apple chips), so count nanoseconds instead: about 1 GHz.
inline uint64_t GetSystemTicks() {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}
#endif

}
