#pragma once

#include "AI/Astar.h"
#include "Asset/Tileset.h"
#include "Scene/Components/TilemapComponent.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Paints terrain into a tilemap's cells, choosing each tile from its neighbours
namespace AutoTile
{
	// The solver's slot value for "any terrain"
	static constexpr int32_t s_Any = -2;

	struct Change
	{
		Astar::GridCoord cell;
		uint32_t value = 0;
	};

	// A cell no tile fits, so it keeps its tile
	struct Missing
	{
		Astar::GridCoord cell;
		// s_Any when any centre would do
		int32_t centre = s_Any;
		std::array<int32_t, TileTerrain::SlotCount> slots{};
	};

	struct Result
	{
		// Cell values to write, only where they differ from the map's
		std::vector<Change> changes;
		std::vector<Missing> missing;
	};

	// Orthogonal and isometric maps
	bool Supports(const TilemapComponent& tilemap);

	// The flips the solver may place a set's tiles with on this map, 0 (drawn) first
	std::vector<uint32_t> AllowedFlips(const TilemapComponent& tilemap, const TerrainSet& set);
	// The flips a set allows on its own grid, without a map
	std::vector<uint32_t> AllowedFlips(const TerrainSet& set, bool squareTiles);

	// Where each slot of a tile shows once flipped: result[slot] is the slot it shows at
	std::array<size_t, TileTerrain::SlotCount> FlippedSlotOrder(TilemapComponent::Orientation orientation, float cellHeight, uint32_t flips);

	// A cell's terrain in a set: its tile's centre, s_None if it's empty or its tile isn't in the set
	int32_t TerrainAt(const TilemapComponent& tilemap, size_t set, Astar::GridCoord cell);

	// Paints terrain into cells, or erases them with s_None, re-choosing their neighbours; the map isn't changed.
	// Random choices are seeded from each cell and the stroke, so the same stroke gives the same tiles
	Result Paint(const TilemapComponent& tilemap, size_t set, const std::vector<Astar::GridCoord>& cells, int32_t terrain, uint32_t stroke);

	// The connected cells with a cell's terrain, or the connected empty cells
	std::vector<Astar::GridCoord> FillArea(const TilemapComponent& tilemap, size_t set, Astar::GridCoord start);

	// Cells in a terrain set whose tiles don't fit their neighbours
	std::vector<Astar::GridCoord> FindMismatches(const TilemapComponent& tilemap);

	// The highest-probability tile whose centre and every slot the mode uses are the terrain; -1 if there's none
	int64_t FindFullTile(const Tileset& tileset, size_t set, size_t terrain);

	// A centre and slots a tile could have, s_Any where any terrain does
	struct Pattern
	{
		int32_t centre = s_Any;
		std::array<int32_t, TileTerrain::SlotCount> slots{};
	};

	// What a missing tile needs, e.g. "No Grass tile with Top: Path, Right: none"
	std::string Describe(const TerrainSet& set, const Missing& missing);
	std::string Describe(const TerrainSet& set, const Pattern& pattern);

	// How well a set's tiles join two of its terrains, or its only terrain to nothing (first is s_None)
	struct PairCoverage
	{
		int32_t first = TileTerrain::s_None;
		int32_t second = TileTerrain::s_None;
		// Patterns with a drawn tile, and with flips, of the total
		size_t drawn = 0;
		size_t withFlips = 0;
		size_t total = 0;
		// Whether any tile joins the two, so they can meet
		bool joined = false;
		// The patterns no tile has, even flipped; only the full ones when nothing joins them
		std::vector<Pattern> missing;
		// Every pattern of the two, and whether a tile has it, even flipped
		std::vector<Pattern> patterns;
		std::vector<bool> has;
	};
	std::vector<PairCoverage> GetCoverage(const Tileset& tileset, size_t set);
	// The same with other flips than the set's, to show what ticking them would add
	std::vector<PairCoverage> GetCoverage(const Tileset& tileset, size_t set, const std::vector<uint32_t>& flips);
}
