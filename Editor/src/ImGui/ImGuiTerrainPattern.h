#pragma once

#include "Asset/Tileset.h"
#include "Scene/AutoTile.h"

#include "imgui/imgui.h"

#include <cstdint>

namespace ImGui
{
	// A terrain's colour, dark grey for none
	ImU32 TerrainColour(const TerrainSet& set, int32_t terrain, float alpha);

	// A pattern as a small button: a 2x2 of corners, or a 3x3 around a centre; true when clicked
	bool TerrainPattern(const char* id, const TerrainSet& set, const AutoTile::Pattern& pattern, float size);
}
