#pragma once

namespace cdc { class ScriptManager; }

// The script types stickybool, stickyint and stickyfloat
void RegisterStickyValues(cdc::ScriptManager& manager);

// Forgets all their values, for a new game
void ResetStickyValues();
