#include "ImGuiTerrainPattern.h"

#include <algorithm>
#include <cstddef>

namespace ImGui
{
	ImU32 TerrainColour(const TerrainSet& set, int32_t terrain, float alpha)
	{
		if (terrain < 0 || (size_t)terrain >= set.terrains.size())
			return ImColor(ImVec4(0.12f, 0.12f, 0.12f, alpha));
		const Colour& colour = set.terrains[(size_t)terrain].colour;
		return ImColor(ImVec4(colour.r, colour.g, colour.b, alpha));
	}

	bool TerrainPattern(const char* id, const TerrainSet& set, const AutoTile::Pattern& pattern, float size)
	{
		const ImVec2 topLeft = GetCursorScreenPos();
		const bool clicked = InvisibleButton(id, ImVec2(size, size));
		ImDrawList* drawList = GetWindowDrawList();
		auto fill = [&](float column, float row, float cellSize, int32_t terrain)
			{
				const ImVec2 a(topLeft.x + column * cellSize, topLeft.y + row * cellSize);
				drawList->AddRectFilled(a, ImVec2(a.x + cellSize, a.y + cellSize), TerrainColour(set, terrain, 1.0f));
			};
		if (set.mode == TerrainSet::Mode::Corners)
		{
			const size_t quadrants[2][2] = { { TileTerrain::TopLeft, TileTerrain::TopRight }, { TileTerrain::BottomLeft, TileTerrain::BottomRight } };
			for (int row = 0; row < 2; row++)
				for (int column = 0; column < 2; column++)
					fill((float)column, (float)row, size * 0.5f, pattern.slots[quadrants[row][column]]);
		}
		else
		{
			const int cells[3][3] = {
				{ TileTerrain::TopLeft, TileTerrain::Top, TileTerrain::TopRight },
				{ TileTerrain::Left, -1, TileTerrain::Right },
				{ TileTerrain::BottomLeft, TileTerrain::Bottom, TileTerrain::BottomRight } };
			for (int row = 0; row < 3; row++)
				for (int column = 0; column < 3; column++)
				{
					const int slot = cells[row][column];
					int32_t terrain = slot < 0 ? pattern.centre : pattern.slots[(size_t)slot];
					// A corner that matches any terrain shows the earlier of its two sides
					if (terrain == AutoTile::s_Any && slot >= 0)
						terrain = std::min(pattern.slots[(size_t)(slot + TileTerrain::SlotCount - 1) % TileTerrain::SlotCount], pattern.slots[(size_t)(slot + 1) % TileTerrain::SlotCount]);
					fill((float)column, (float)row, size / 3.0f, terrain);
				}
		}
		drawList->AddRect(topLeft, ImVec2(topLeft.x + size, topLeft.y + size), ImColor(ImVec4(1.0f, 1.0f, 1.0f, 0.35f)));
		return clicked;
	}
}
