#pragma once
#include <cstdint>
#include <cstdio>
#include "cdcScript/cdcScript.h"

namespace cdc {

// Script functions whose game system does not exist here. The script goes on, and the first call
// says what is missing. Only for functions that return nothing: a result would be made up.

struct SkippedName {
	char text[64] {};
	template<size_t size> consteval SkippedName(const char (&name)[size]) {
		static_assert(size <= sizeof(text));
		for (size_t i = 0; i < size; i++)
			text[i] = name[i];
	}
};

template<SkippedName name> void reportSkipped() {
	static bool known = false;
	if (!known)
		fprintf(stderr, "Script: %s is not implemented and skipped, also in other scripts\n", name.text);
	known = true;
}

template<SkippedName name> void skipped(void*, int32_t, DataValue*, void*) { reportSkipped<name>(); }

}
