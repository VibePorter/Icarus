#pragma once
#include <functional>

namespace cdc { class ScriptManager; }

// The script types stickybool, stickyint and stickyfloat
void RegisterStickyValues(cdc::ScriptManager& manager);

// Forgets all their values, for a new game
void ResetStickyValues();

// For checkpoints: a function that brings back the values of now
std::function<void()> SaveStickyValues();
