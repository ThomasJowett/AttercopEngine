#include "vendor/doctest.h"

#include "AI/Astar.h"
#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/AutoTile.h"
#include "Scene/Components/TilemapComponent.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace TilemapAutoTileTests
{
	using Orientation = TilemapComponent::Orientation;
	using Cell = Astar::GridCoord;
	using Slots = std::array<int32_t, TileTerrain::SlotCount>;
	constexpr int32_t s_None = TileTerrain::s_None;
	constexpr uint32_t s_H = TilemapComponent::s_FlipHorizontal;
	constexpr uint32_t s_V = TilemapComponent::s_FlipVertical;
	constexpr uint32_t s_D = TilemapComponent::s_FlipDiagonal;

	// Corner bits, as the tests name a corner tile: TopRight 1, BottomRight 2, BottomLeft 4, TopLeft 8
	const size_t s_CornerBits[4] = { TileTerrain::TopRight, TileTerrain::BottomRight, TileTerrain::BottomLeft, TileTerrain::TopLeft };

	Ref<Tileset> Tiles(size_t count)
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>((uint32_t)(16 * count), 16, Texture::Format::RGBA), 16, 16));
		return tileset;
	}

	void AddSet(Tileset& tileset, TerrainSet::Mode mode, const std::vector<std::string>& terrains)
	{
		TerrainSet set;
		set.name = "Ground";
		set.mode = mode;
		for (const std::string& name : terrains)
			set.terrains.push_back({ name, Colour() });
		tileset.AddTerrainSet(set);
	}

	TileTerrain CornerTerrain(int32_t centre, unsigned bits, int32_t on, int32_t off)
	{
		TileTerrain terrain;
		terrain.set = 0;
		terrain.centre = centre;
		for (size_t bit = 0; bit < 4; bit++)
			terrain.slots[s_CornerBits[bit]] = (bits >> bit) & 1 ? on : off;
		return terrain;
	}

	// One terrain's corner set: tile bits - 1 has the terrain at the corners in bits, for bits 1 to 15, unless drawn says not
	Ref<Tileset> CornerSet(bool (*drawn)(unsigned) = nullptr)
	{
		Ref<Tileset> tileset = Tiles(16);
		AddSet(*tileset, TerrainSet::Mode::Corners, { "Grass" });
		for (unsigned bits = 1; bits < 16; bits++)
		{
			if (!drawn || drawn(bits))
				tileset->SetTileTerrain(bits - 1, CornerTerrain(0, bits, 0, s_None));
		}
		return tileset;
	}

	// Grass over water: tile bits has grass at the corners in bits, for bits 0 to 15
	Ref<Tileset> TwoTerrainCornerSet()
	{
		Ref<Tileset> tileset = Tiles(16);
		AddSet(*tileset, TerrainSet::Mode::Corners, { "Grass", "Water" });
		for (unsigned bits = 0; bits < 16; bits++)
			tileset->SetTileTerrain(bits, CornerTerrain(bits == 0 ? 1 : 0, bits, 0, 1));
		return tileset;
	}

	// The blob rule: a corner counts only when both its sides are the centre's terrain
	Slots BlobSlots(int32_t centre, unsigned bits, int32_t on, int32_t off)
	{
		Slots slots;
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
			slots[slot] = (bits >> slot) & 1 ? on : off;
		for (size_t corner = 1; corner < TileTerrain::SlotCount; corner += 2)
		{
			if (slots[corner - 1] != centre || slots[(corner + 1) % TileTerrain::SlotCount] != centre)
				slots[corner] = off;
		}
		return slots;
	}

	// Adds the 47 blob tiles for a terrain against another (or none), from tile first on; returns the next free tile
	size_t AddBlob(Tileset& tileset, int32_t terrain, int32_t other, size_t first, const std::vector<Slots>& skip = {})
	{
		std::vector<Slots> added;
		for (unsigned bits = 0; bits < 256; bits++)
		{
			const Slots slots = BlobSlots(terrain, bits, terrain, other);
			if (std::find(added.begin(), added.end(), slots) != added.end())
				continue;
			added.push_back(slots);
			if (std::find(skip.begin(), skip.end(), slots) != skip.end())
				continue;
			TileTerrain tileTerrain;
			tileTerrain.set = 0;
			tileTerrain.centre = terrain;
			tileTerrain.slots = slots;
			tileset.SetTileTerrain(first++, tileTerrain);
		}
		return first;
	}

	Ref<Tileset> BlobSet(const std::vector<Slots>& skip = {})
	{
		Ref<Tileset> tileset = Tiles(47);
		AddSet(*tileset, TerrainSet::Mode::CornersAndSides, { "Grass" });
		CHECK(AddBlob(*tileset, 0, s_None, 0, skip) == 47 - skip.size());
		return tileset;
	}

	TilemapComponent Map(const Ref<Tileset>& tileset, uint32_t width, uint32_t height, Orientation orientation = Orientation::orthogonal)
	{
		TilemapComponent tilemap(orientation, width, height);
		tilemap.tileWidth = 16;
		tilemap.tileHeight = orientation == Orientation::isometric ? 8 : 16;
		tilemap.tileset = tileset;
		return tilemap;
	}

	AutoTile::Result Paint(TilemapComponent& tilemap, const std::vector<Cell>& cells, int32_t terrain, uint32_t stroke = 1)
	{
		AutoTile::Result result = AutoTile::Paint(tilemap, 0, cells, terrain, stroke);
		for (const AutoTile::Change& change : result.changes)
			tilemap.tiles[(size_t)change.cell.y][(size_t)change.cell.x] = change.value;
		return result;
	}

	std::vector<Cell> Rect(int x0, int y0, int x1, int y1)
	{
		std::vector<Cell> cells;
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++)
				cells.emplace_back(x, y);
		return cells;
	}

	// A cell's tile's slots as shown, with its flips
	Slots Shown(const TilemapComponent& tilemap, Cell cell)
	{
		const uint32_t value = tilemap.tiles[(size_t)cell.y][(size_t)cell.x];
		Slots shown;
		shown.fill(s_None);
		if (TilemapComponent::TileOf(value) == 0)
			return shown;
		const auto order = AutoTile::FlippedSlotOrder(tilemap.orientation, (float)tilemap.tileHeight / (float)tilemap.tileWidth, TilemapComponent::FlipsOf(value));
		const TileTerrain& terrain = tilemap.tileset->GetTile(TilemapComponent::TileOf(value) - 1).GetTerrain();
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
			shown[order[slot]] = terrain.slots[slot];
		return shown;
	}

	// The corner bits of a cell's tile as shown, -1 if it's empty
	int CornerBits(const TilemapComponent& tilemap, Cell cell, int32_t terrain = 0)
	{
		if (TilemapComponent::TileOf(tilemap.tiles[(size_t)cell.y][(size_t)cell.x]) == 0)
			return -1;
		const Slots shown = Shown(tilemap, cell);
		int bits = 0;
		for (size_t bit = 0; bit < 4; bit++)
			bits |= shown[s_CornerBits[bit]] == terrain ? 1 << bit : 0;
		return bits;
	}

	// Each cell's terrain, a letter per terrain or '.' for none, a row per line
	std::string Terrains(const TilemapComponent& tilemap)
	{
		std::string text;
		for (int y = 0; y < (int)tilemap.tilesHigh; y++)
		{
			for (int x = 0; x < (int)tilemap.tilesWide; x++)
			{
				const int32_t terrain = AutoTile::TerrainAt(tilemap, 0, Cell(x, y));
				text += terrain == s_None ? '.' : (char)('A' + terrain);
			}
			text += '\n';
		}
		return text;
	}

	void CheckFits(const TilemapComponent& tilemap, const AutoTile::Result& result)
	{
		CHECK(result.missing.empty());
		CHECK(AutoTile::FindMismatches(tilemap).empty());
	}

	/* -------------------------------------------- Corners -------------------------------------------- */

	TEST_CASE("Auto tiling, corners: a filled rectangle is full inside, with its edge in the cells around it")
	{
		TilemapComponent tilemap = Map(CornerSet(), 8, 8);
		CheckFits(tilemap, Paint(tilemap, Rect(2, 2, 4, 4), 0));
		for (const Cell& cell : Rect(2, 2, 4, 4))
			CHECK(CornerBits(tilemap, cell) == 15);
		CHECK(CornerBits(tilemap, Cell(1, 1)) == 2);
		CHECK(CornerBits(tilemap, Cell(3, 1)) == 6);
		CHECK(CornerBits(tilemap, Cell(5, 3)) == 12);
		CHECK(CornerBits(tilemap, Cell(5, 5)) == 8);
		CHECK(CornerBits(tilemap, Cell(6, 6)) == -1);
		CHECK(CornerBits(tilemap, Cell(0, 0)) == -1);
	}

	TEST_CASE("Auto tiling, corners: a single cell, a line, an L shape and a diagonal touch fit")
	{
		SUBCASE("A single cell")
		{
			TilemapComponent tilemap = Map(CornerSet(), 7, 7);
			CheckFits(tilemap, Paint(tilemap, { Cell(3, 3) }, 0));
			CHECK(CornerBits(tilemap, Cell(3, 3)) == 15);
			CHECK(CornerBits(tilemap, Cell(2, 2)) == 2);
			CHECK(CornerBits(tilemap, Cell(4, 2)) == 4);
			CHECK(CornerBits(tilemap, Cell(2, 3)) == 3);
		}
		SUBCASE("A line one cell wide")
		{
			TilemapComponent tilemap = Map(CornerSet(), 7, 7);
			CheckFits(tilemap, Paint(tilemap, Rect(1, 3, 5, 3), 0));
			for (const Cell& cell : Rect(1, 3, 5, 3))
				CHECK(CornerBits(tilemap, cell) == 15);
			CHECK(CornerBits(tilemap, Cell(0, 3)) == 3);
			CHECK(CornerBits(tilemap, Cell(3, 2)) == 6);
		}
		SUBCASE("An L shape has an inner corner")
		{
			TilemapComponent tilemap = Map(CornerSet(), 7, 7);
			CheckFits(tilemap, Paint(tilemap, { Cell(2, 2), Cell(2, 3), Cell(2, 4), Cell(3, 4), Cell(4, 4) }, 0));
			CHECK(CornerBits(tilemap, Cell(3, 3)) == 14);
		}
		SUBCASE("A diagonal touch")
		{
			TilemapComponent tilemap = Map(CornerSet(), 7, 7);
			CheckFits(tilemap, Paint(tilemap, { Cell(2, 2), Cell(3, 3) }, 0));
			CHECK(CornerBits(tilemap, Cell(2, 2)) == 15);
			CHECK(CornerBits(tilemap, Cell(3, 3)) == 15);
			CHECK(CornerBits(tilemap, Cell(3, 2)) == 14);
			CHECK(CornerBits(tilemap, Cell(2, 3)) == 11);
		}
		SUBCASE("Painted cell by cell, as a drag does, it's the same as all at once")
		{
			TilemapComponent atOnce = Map(CornerSet(), 7, 7);
			TilemapComponent byCell = Map(CornerSet(), 7, 7);
			byCell.tileset = atOnce.tileset;
			Paint(atOnce, Rect(1, 1, 4, 3), 0);
			for (const Cell& cell : Rect(1, 1, 4, 3))
				Paint(byCell, { cell }, 0);
			CHECK(byCell.tiles == atOnce.tiles);
		}
	}

	TEST_CASE("Auto tiling, corners: erasing makes a hole, and erasing everything leaves the map empty")
	{
		TilemapComponent tilemap = Map(CornerSet(), 7, 7);
		Paint(tilemap, Rect(1, 1, 5, 5), 0);
		CheckFits(tilemap, Paint(tilemap, { Cell(3, 3) }, s_None));
		CHECK(CornerBits(tilemap, Cell(3, 3)) == -1);
		CHECK(CornerBits(tilemap, Cell(2, 2)) == 13);
		CHECK(CornerBits(tilemap, Cell(3, 2)) == 9);

		Paint(tilemap, Rect(0, 0, 6, 6), s_None);
		for (const auto& row : tilemap.tiles)
			for (uint32_t value : row)
				CHECK(value == 0);
	}

	TEST_CASE("Auto tiling, corners: with no edge to nothing, painting next to empty cells leaves them empty, unreported")
	{
		// Grass and water only, as a sheet of grass with water inside it
		TilemapComponent tilemap = Map(TwoTerrainCornerSet(), 7, 7);
		CheckFits(tilemap, Paint(tilemap, { Cell(3, 3) }, 0));
		CHECK(CornerBits(tilemap, Cell(3, 3)) == 15);
		CHECK(CornerBits(tilemap, Cell(2, 2)) == -1);
		CHECK(CornerBits(tilemap, Cell(4, 3)) == -1);

		// Filled cell by cell, it's the same as all at once, with nothing reported on the way
		TilemapComponent byCell = Map(tilemap.tileset, 7, 7);
		for (const Cell& cell : Rect(0, 0, 6, 6))
			CHECK(Paint(byCell, { cell }, 1).missing.empty());
		TilemapComponent atOnce = Map(tilemap.tileset, 7, 7);
		Paint(atOnce, Rect(0, 0, 6, 6), 1);
		CHECK(byCell.tiles == atOnce.tiles);
	}

	TEST_CASE("Auto tiling, corners: two terrains meet with transitions")
	{
		TilemapComponent tilemap = Map(TwoTerrainCornerSet(), 7, 7);
		CheckFits(tilemap, Paint(tilemap, Rect(0, 0, 6, 6), 1));
		CheckFits(tilemap, Paint(tilemap, Rect(2, 2, 4, 3), 0));
		// A tile's terrain is its most common corner, the later terrain on a tie
		CHECK(Terrains(tilemap) ==
			"BBBBBBB\n"
			"BBBBBBB\n"
			"BBAAABB\n"
			"BBAAABB\n"
			"BBBBBBB\n"
			"BBBBBBB\n"
			"BBBBBBB\n");
		CHECK(CornerBits(tilemap, Cell(3, 3)) == 15);
		CHECK(CornerBits(tilemap, Cell(1, 1)) == 2);
		CHECK(CornerBits(tilemap, Cell(0, 0)) == 0);
	}

	/* --------------------------------------- Corners and sides --------------------------------------- */

	TEST_CASE("Auto tiling, the 47-tile blob: a filled rectangle, a single cell, a line, an L shape, a hole and a diagonal touch")
	{
		const Ref<Tileset> tileset = BlobSet();
		auto slotsOf = [](const TilemapComponent& tilemap, Cell cell) { return Shown(tilemap, cell); };

		SUBCASE("A filled rectangle")
		{
			TilemapComponent tilemap = Map(tileset, 7, 7);
			CheckFits(tilemap, Paint(tilemap, Rect(2, 2, 4, 4), 0));
			CHECK(Terrains(tilemap) == ".......\n.......\n..AAA..\n..AAA..\n..AAA..\n.......\n.......\n");
			Slots full;
			full.fill(0);
			CHECK(slotsOf(tilemap, Cell(3, 3)) == full);
			const Slots corner = slotsOf(tilemap, Cell(2, 2));
			CHECK(corner[TileTerrain::Top] == s_None);
			CHECK(corner[TileTerrain::Left] == s_None);
			CHECK(corner[TileTerrain::Right] == 0);
			CHECK(corner[TileTerrain::Bottom] == 0);
			CHECK(corner[TileTerrain::BottomRight] == 0);
		}
		SUBCASE("A single cell is the island tile")
		{
			TilemapComponent tilemap = Map(tileset, 5, 5);
			CheckFits(tilemap, Paint(tilemap, { Cell(2, 2) }, 0));
			Slots island;
			island.fill(s_None);
			CHECK(slotsOf(tilemap, Cell(2, 2)) == island);
			CHECK(Terrains(tilemap) == ".....\n.....\n..A..\n.....\n.....\n");
		}
		SUBCASE("A line one cell wide")
		{
			TilemapComponent tilemap = Map(tileset, 7, 3);
			CheckFits(tilemap, Paint(tilemap, Rect(1, 1, 5, 1), 0));
			const Slots middle = slotsOf(tilemap, Cell(3, 1));
			CHECK(middle[TileTerrain::Left] == 0);
			CHECK(middle[TileTerrain::Right] == 0);
			CHECK(middle[TileTerrain::Top] == s_None);
			CHECK(middle[TileTerrain::Bottom] == s_None);
			CHECK(slotsOf(tilemap, Cell(1, 1))[TileTerrain::Left] == s_None);
		}
		SUBCASE("An L shape")
		{
			TilemapComponent tilemap = Map(tileset, 6, 6);
			CheckFits(tilemap, Paint(tilemap, { Cell(1, 1), Cell(1, 2), Cell(1, 3), Cell(2, 3), Cell(3, 3) }, 0));
			const Slots bend = slotsOf(tilemap, Cell(1, 3));
			CHECK(bend[TileTerrain::Top] == 0);
			CHECK(bend[TileTerrain::Right] == 0);
			CHECK(bend[TileTerrain::TopRight] == s_None);
		}
		SUBCASE("A hole has inner corners around it")
		{
			TilemapComponent tilemap = Map(tileset, 7, 7);
			Paint(tilemap, Rect(1, 1, 5, 5), 0);
			CheckFits(tilemap, Paint(tilemap, { Cell(3, 3) }, s_None));
			CHECK(TilemapComponent::TileOf(tilemap.tiles[3][3]) == 0);
			const Slots aboveLeft = slotsOf(tilemap, Cell(2, 2));
			CHECK(aboveLeft[TileTerrain::Right] == 0);
			CHECK(aboveLeft[TileTerrain::Bottom] == 0);
			CHECK(aboveLeft[TileTerrain::BottomRight] == s_None);
			CHECK(slotsOf(tilemap, Cell(3, 2))[TileTerrain::Bottom] == s_None);
		}
		SUBCASE("A diagonal touch keeps both cells islands")
		{
			TilemapComponent tilemap = Map(tileset, 5, 5);
			CheckFits(tilemap, Paint(tilemap, { Cell(1, 1), Cell(2, 2) }, 0));
			Slots island;
			island.fill(s_None);
			CHECK(slotsOf(tilemap, Cell(1, 1)) == island);
			CHECK(slotsOf(tilemap, Cell(2, 2)) == island);
		}
		SUBCASE("A tile from outside the set isn't changed, and counts as the cell's own terrain, as off the map does")
		{
			// Tile 47 isn't in the set
			Ref<Tileset> withOther = Tiles(48);
			AddSet(*withOther, TerrainSet::Mode::CornersAndSides, { "Grass" });
			AddBlob(*withOther, 0, s_None, 0);
			TilemapComponent tilemap = Map(withOther, 5, 5);
			tilemap.tiles[2][3] = 48;
			CheckFits(tilemap, Paint(tilemap, { Cell(2, 2) }, 0));
			CHECK(tilemap.tiles[2][3] == 48);
			CHECK(slotsOf(tilemap, Cell(2, 2))[TileTerrain::Right] == 0);
			CHECK(slotsOf(tilemap, Cell(2, 2))[TileTerrain::Left] == s_None);

			// Painted over a set tile by hand, its neighbours don't show as mismatched
			Paint(tilemap, Rect(0, 0, 4, 1), 0);
			tilemap.tiles[1][1] = 48;
			CHECK(AutoTile::FindMismatches(tilemap).empty());
		}
	}

	// A full tile of one terrain
	void AddFull(Tileset& tileset, int32_t terrain, size_t tile)
	{
		TileTerrain full;
		full.set = 0;
		full.centre = terrain;
		full.slots.fill(terrain);
		tileset.SetTileTerrain(tile, full);
	}

	TEST_CASE("Auto tiling, the 47-tile blob: a later terrain's tiles draw its edge, so the earlier one needs only a full tile")
	{
		Ref<Tileset> tileset = Tiles(48);
		AddSet(*tileset, TerrainSet::Mode::CornersAndSides, { "Grass", "Sand" });
		AddFull(*tileset, 0, AddBlob(*tileset, 1, 0, 0));
		TilemapComponent tilemap = Map(tileset, 7, 6);
		CheckFits(tilemap, Paint(tilemap, Rect(0, 0, 6, 5), 1));
		CheckFits(tilemap, Paint(tilemap, Rect(2, 1, 4, 3), 0));
		CHECK(Terrains(tilemap) == "BBBBBBB\nBBAAABB\nBBAAABB\nBBAAABB\nBBBBBBB\nBBBBBBB\n");
		const Slots sandEdge = Shown(tilemap, Cell(1, 2));
		CHECK(sandEdge[TileTerrain::Right] == 0);
		CHECK(sandEdge[TileTerrain::Left] == 1);
		CHECK(sandEdge[TileTerrain::TopRight] == 0);
		CHECK(tilemap.tiles[1][2] == 48);

		const std::vector<AutoTile::PairCoverage> pairs = AutoTile::GetCoverage(*tileset, 0);
		REQUIRE(pairs.size() == 1);
		CHECK(pairs[0].first == 0);
		CHECK(pairs[0].second == 1);
		CHECK(pairs[0].total == 48);
		CHECK(pairs[0].drawn == 48);
		CHECK(pairs[0].missing.empty());
	}

	TEST_CASE("Auto tiling, the 47-tile blob: three terrains, sand in water in grass")
	{
		Ref<Tileset> tileset = Tiles(3 * 47 + 1);
		AddSet(*tileset, TerrainSet::Mode::CornersAndSides, { "Grass", "Water", "Sand" });
		size_t next = AddBlob(*tileset, 1, 0, 0);
		next = AddBlob(*tileset, 2, 0, next);
		next = AddBlob(*tileset, 2, 1, next);
		AddFull(*tileset, 0, next);
		TilemapComponent tilemap = Map(tileset, 9, 9);
		CheckFits(tilemap, Paint(tilemap, Rect(0, 0, 8, 8), 0));
		CheckFits(tilemap, Paint(tilemap, Rect(1, 1, 7, 7), 1));
		CheckFits(tilemap, Paint(tilemap, Rect(3, 3, 5, 5), 2));
		const Slots beach = Shown(tilemap, Cell(3, 4));
		CHECK(beach[TileTerrain::Left] == 1);
		CHECK(beach[TileTerrain::Right] == 2);
		CHECK(Shown(tilemap, Cell(1, 4))[TileTerrain::Left] == 0);

		const std::vector<AutoTile::PairCoverage> pairs = AutoTile::GetCoverage(*tileset, 0);
		REQUIRE(pairs.size() == 3);
		for (const AutoTile::PairCoverage& pair : pairs)
		{
			CHECK(pair.joined);
			CHECK(pair.missing.empty());
		}

		// With no edge to nothing, empty cells don't count as one, so filling cell by cell is the same as all at once
		TilemapComponent byCell = Map(tileset, 6, 5);
		for (const Cell& cell : Rect(0, 0, 5, 4))
			CHECK(Paint(byCell, { cell }, 0).missing.empty());
		TilemapComponent atOnce = Map(tileset, 6, 5);
		Paint(atOnce, Rect(0, 0, 5, 4), 0);
		CHECK(byCell.tiles == atOnce.tiles);
		CHECK(Paint(byCell, { Cell(2, 2) }, 1).missing.empty());
		CHECK(AutoTile::FindMismatches(byCell).empty());

		// Sand touching grass and water at once needs a tile with both
		const AutoTile::Result result = Paint(tilemap, { Cell(1, 4), Cell(2, 4) }, 2);
		CHECK_FALSE(result.missing.empty());
	}

	TEST_CASE("Auto tiling coverage: terrains no tile joins can't meet, so only their full tiles are missing")
	{
		Ref<Tileset> tileset = Tiles(2);
		AddSet(*tileset, TerrainSet::Mode::Corners, { "Grass", "Water" });
		tileset->SetTileTerrain(0, CornerTerrain(0, 15, 0, 1));
		const std::vector<AutoTile::PairCoverage> pairs = AutoTile::GetCoverage(*tileset, 0);
		REQUIRE(pairs.size() == 1);
		CHECK_FALSE(pairs[0].joined);
		REQUIRE(pairs[0].missing.size() == 1);
		CHECK(pairs[0].missing[0].slots[TileTerrain::TopLeft] == 1);
		CHECK(pairs[0].missing[0].slots[TileTerrain::Top] == AutoTile::s_Any);
		// Every pattern is listed, and which have a tile
		CHECK(pairs[0].patterns.size() == 16);
		CHECK(std::count(pairs[0].has.begin(), pairs[0].has.end(), true) == 1);

		tileset->SetTileTerrain(1, CornerTerrain(0, 1, 0, 1));
		const std::vector<AutoTile::PairCoverage> joined = AutoTile::GetCoverage(*tileset, 0);
		CHECK(joined[0].joined);
		CHECK(joined[0].withFlips == 2);
		CHECK(joined[0].missing.size() == 14);
	}

	/* --------------------------------- Choosing: missing, seed, variants --------------------------------- */

	TEST_CASE("Auto tiling: with no tile for a cell it keeps its tile, and the missing tile is reported")
	{
		Slots island;
		island.fill(s_None);
		TilemapComponent tilemap = Map(BlobSet({ island }), 5, 5);
		const AutoTile::Result result = Paint(tilemap, { Cell(2, 2) }, 0);
		REQUIRE(result.missing.size() == 1);
		CHECK(result.missing[0].cell == Cell(2, 2));
		CHECK(result.missing[0].centre == 0);
		CHECK(result.changes.empty());
		CHECK(tilemap.tiles[2][2] == 0);
		const std::string description = AutoTile::Describe(tilemap.tileset->GetTerrainSets()[0], result.missing[0]);
		CHECK(description.find("No Grass tile with Top: none") == 0);
		CHECK(description.find("TopRight") == std::string::npos);

		// Neighbours aren't chosen around a cell that didn't take
		Paint(tilemap, Rect(0, 0, 1, 4), 0);
		const AutoTile::Result beside = Paint(tilemap, { Cell(3, 2) }, 0);
		CHECK(beside.missing.size() == 1);
		CHECK(tilemap.tiles[2][3] == 0);
		CHECK(AutoTile::FindMismatches(tilemap).empty());
	}

	TEST_CASE("Auto tiling: the same stroke gives the same tiles, and variants follow their probability")
	{
		Ref<Tileset> tileset = Tiles(17);
		AddSet(*tileset, TerrainSet::Mode::Corners, { "Grass" });
		for (unsigned bits = 1; bits < 16; bits++)
			tileset->SetTileTerrain(bits - 1, CornerTerrain(0, bits, 0, s_None));
		// A second full tile, three times as likely
		tileset->SetTileTerrain(16, CornerTerrain(0, 15, 0, s_None));
		tileset->SetTileProbability(16, 3.0);

		TilemapComponent first = Map(tileset, 24, 24);
		TilemapComponent second = Map(tileset, 24, 24);
		Paint(first, Rect(1, 1, 22, 22), 0, 7);
		Paint(second, Rect(1, 1, 22, 22), 0, 7);
		CHECK(first.tiles == second.tiles);

		size_t likely = 0;
		for (const Cell& cell : Rect(1, 1, 22, 22))
			likely += first.tiles[(size_t)cell.y][(size_t)cell.x] == 17 ? 1 : 0;
		const double share = (double)likely / (22.0 * 22.0);
		CHECK(share > 0.65);
		CHECK(share < 0.85);

		TilemapComponent other = Map(tileset, 24, 24);
		Paint(other, Rect(1, 1, 22, 22), 0, 8);
		CHECK(other.tiles != first.tiles);

		// Painting beside them keeps the variants that still fit
		const auto before = first.tiles;
		Paint(first, { Cell(23, 10) }, 0, 9);
		for (const Cell& cell : Rect(1, 1, 21, 22))
			CHECK(first.tiles[(size_t)cell.y][(size_t)cell.x] == before[(size_t)cell.y][(size_t)cell.x]);
	}

	/* ------------------------------------------------- Flips ------------------------------------------------- */

	TEST_CASE("Auto tiling, flips: slots move with the flips, by the map's grid")
	{
		const auto horizontal = AutoTile::FlippedSlotOrder(Orientation::orthogonal, 1.0f, s_H);
		CHECK(horizontal[TileTerrain::TopRight] == TileTerrain::TopLeft);
		CHECK(horizontal[TileTerrain::Top] == TileTerrain::Top);
		CHECK(horizontal[TileTerrain::Right] == TileTerrain::Left);
		const auto vertical = AutoTile::FlippedSlotOrder(Orientation::orthogonal, 0.5f, s_V);
		CHECK(vertical[TileTerrain::Top] == TileTerrain::Bottom);
		CHECK(vertical[TileTerrain::TopRight] == TileTerrain::BottomRight);
		const auto diagonal = AutoTile::FlippedSlotOrder(Orientation::orthogonal, 1.0f, s_D);
		CHECK(diagonal[TileTerrain::Top] == TileTerrain::Left);
		CHECK(diagonal[TileTerrain::TopRight] == TileTerrain::BottomLeft);
		CHECK(diagonal[TileTerrain::TopLeft] == TileTerrain::TopLeft);

		// On an iso map a mirrored image swaps the grid's rows and columns
		const auto iso = AutoTile::FlippedSlotOrder(Orientation::isometric, 0.5f, s_H);
		CHECK(iso[TileTerrain::Top] == TileTerrain::Left);
		CHECK(iso[TileTerrain::Right] == TileTerrain::Bottom);
		CHECK(iso[TileTerrain::TopRight] == TileTerrain::BottomLeft);
		CHECK(iso[TileTerrain::TopLeft] == TileTerrain::TopLeft);
	}

	TEST_CASE("Auto tiling, flips: rotating needs square orthogonal cells, and iso maps only flip horizontally")
	{
		const Ref<Tileset> tileset = CornerSet();
		TerrainSet set;
		set.flipHorizontally = true;
		set.flipVertically = true;
		set.rotate = true;

		TilemapComponent square = Map(tileset, 2, 2);
		CHECK(AutoTile::AllowedFlips(square, set).size() == 8);
		set.flipHorizontally = false;
		set.flipVertically = false;
		CHECK(AutoTile::AllowedFlips(square, set) == std::vector<uint32_t>{ 0, s_D | s_H, s_H | s_V, s_D | s_V });

		TilemapComponent wide = Map(tileset, 2, 2);
		wide.tileHeight = 8;
		CHECK(AutoTile::AllowedFlips(wide, set) == std::vector<uint32_t>{ 0 });

		set.flipHorizontally = true;
		set.flipVertically = true;
		TilemapComponent iso = Map(tileset, 2, 2, Orientation::isometric);
		CHECK(AutoTile::AllowedFlips(iso, set) == std::vector<uint32_t>{ 0, s_H });
		set.grid = TerrainSet::Grid::Isometric;
		CHECK(AutoTile::AllowedFlips(set, true) == std::vector<uint32_t>{ 0, s_H });
	}

	// Half the corner set: a pattern is drawn when it isn't a mirror of one with a lower number
	unsigned Mirror(unsigned bits) { return ((bits & 1) << 3) | ((bits & 8) >> 3) | ((bits & 2) << 1) | ((bits & 4) >> 1); }
	bool HalfDrawn(unsigned bits) { return bits <= Mirror(bits); }

	TEST_CASE("Auto tiling, flips: half a corner set, flipped horizontally, fills every case")
	{
		const Ref<Tileset> tileset = CornerSet(&HalfDrawn);
		const std::vector<AutoTile::PairCoverage> without = AutoTile::GetCoverage(*tileset, 0);
		REQUIRE(without.size() == 1);
		CHECK(without[0].first == s_None);
		CHECK(without[0].total == 16);
		CHECK(without[0].drawn == 10);
		CHECK(without[0].withFlips == 10);
		CHECK(without[0].missing.size() == 6);
		// The empty cell isn't listed as a pattern to draw
		CHECK(without[0].patterns.size() == 15);
		tileset->GetTerrainSet(0).flipHorizontally = true;
		const std::vector<AutoTile::PairCoverage> with = AutoTile::GetCoverage(*tileset, 0);
		CHECK(with[0].drawn == 10);
		CHECK(with[0].withFlips == 16);
		CHECK(with[0].missing.empty());

		const std::vector<std::vector<Cell>> shapes = {
			Rect(2, 2, 4, 4),
			{ Cell(3, 3) },
			Rect(1, 3, 5, 3),
			{ Cell(2, 2), Cell(2, 3), Cell(2, 4), Cell(3, 4), Cell(4, 4) },
			{ Cell(2, 2), Cell(3, 3) },
			{ Cell(4, 2), Cell(3, 3) },
		};
		for (const std::vector<Cell>& shape : shapes)
		{
			TilemapComponent tilemap = Map(tileset, 7, 7);
			CheckFits(tilemap, Paint(tilemap, shape, 0));
			for (const Cell& cell : shape)
				CHECK(CornerBits(tilemap, cell) == 15);
		}
		TilemapComponent hole = Map(tileset, 7, 7);
		Paint(hole, Rect(1, 1, 5, 5), 0);
		CheckFits(hole, Paint(hole, { Cell(3, 3) }, s_None));
	}

	TEST_CASE("Auto tiling, flips: drawn tiles win over flipped ones when preferred")
	{
		const Ref<Tileset> tileset = CornerSet();
		TerrainSet& set = tileset->GetTerrainSet(0);
		set.flipHorizontally = true;
		set.flipVertically = true;

		bool anyFlipped = false;
		for (uint32_t stroke = 0; stroke < 40; stroke++)
		{
			TilemapComponent tilemap = Map(tileset, 5, 5);
			CheckFits(tilemap, Paint(tilemap, { Cell(2, 2) }, 0, stroke));
			for (const auto& row : tilemap.tiles)
				for (uint32_t value : row)
					anyFlipped |= TilemapComponent::FlipsOf(value) != 0;
		}
		CHECK_FALSE(anyFlipped);

		set.preferDrawnTiles = false;
		for (uint32_t stroke = 0; stroke < 40 && !anyFlipped; stroke++)
		{
			TilemapComponent tilemap = Map(tileset, 5, 5);
			CheckFits(tilemap, Paint(tilemap, { Cell(2, 2) }, 0, stroke));
			for (const auto& row : tilemap.tiles)
				for (uint32_t value : row)
					anyFlipped |= TilemapComponent::FlipsOf(value) != 0;
		}
		CHECK(anyFlipped);
	}

	TEST_CASE("Auto tiling, flips: a cell flipped by hand reads as its tile's slots flipped")
	{
		// No flips allowed in the set; the hand-placed cell shows top-right-only as top-left-only
		TilemapComponent tilemap = Map(CornerSet(), 6, 6);
		tilemap.tiles[3][3] = (1 + 0) | s_H;
		CHECK(CornerBits(tilemap, Cell(3, 3)) == 8);
		// Beside a full tile at its top left, only the flipped reading fits
		tilemap.tiles[2][2] = 15;
		CHECK(AutoTile::FindMismatches(tilemap).empty());
		tilemap.tiles[3][3] = 1 + 0;
		CHECK(AutoTile::FindMismatches(tilemap).size() == 2);
		tilemap.tiles[3][3] = (1 + 0) | s_H;
		tilemap.tiles[2][2] = 0;

		CheckFits(tilemap, Paint(tilemap, { Cell(2, 2) }, 0));
		CHECK(tilemap.tiles[3][3] == ((1 + 0) | s_H));
	}

	/* ---------------------------------------------- Isometric ---------------------------------------------- */

	TEST_CASE("Auto tiling, isometric: a filled rectangle and an L shape use the grid's directions")
	{
		const Ref<Tileset> tileset = BlobSet();
		TilemapComponent rectangle = Map(tileset, 7, 7, Orientation::isometric);
		CheckFits(rectangle, Paint(rectangle, Rect(2, 2, 4, 4), 0));
		const Slots corner = Shown(rectangle, Cell(2, 2));
		CHECK(corner[TileTerrain::Top] == s_None);
		CHECK(corner[TileTerrain::Right] == 0);
		CHECK(corner[TileTerrain::BottomRight] == 0);

		TilemapComponent l = Map(tileset, 6, 6, Orientation::isometric);
		CheckFits(l, Paint(l, { Cell(1, 1), Cell(1, 2), Cell(1, 3), Cell(2, 3), Cell(3, 3) }, 0));
		CHECK(Shown(l, Cell(1, 3))[TileTerrain::TopRight] == s_None);

		TilemapComponent corners = Map(CornerSet(), 7, 7, Orientation::isometric);
		CheckFits(corners, Paint(corners, Rect(2, 2, 4, 4), 0));
		CHECK(CornerBits(corners, Cell(1, 1)) == 2);

		TilemapComponent hex = Map(tileset, 4, 4, Orientation::hexagonal);
		CHECK_FALSE(AutoTile::Supports(hex));
		CHECK(AutoTile::Paint(hex, 0, { Cell(1, 1) }, 0, 1).changes.empty());
	}

	/* ------------------------------------------------- Cost ------------------------------------------------- */

	// Run with --test-case="*auto tiling cost*" --no-skip
	TEST_CASE("Auto tiling cost: a 256 x 256 map painted cell by cell, and a stroke across it" * doctest::skip())
	{
		const Ref<Tileset> tileset = BlobSet();
		TilemapComponent tilemap = Map(tileset, 256, 256);
		auto start = std::chrono::steady_clock::now();
		uint32_t stroke = 0;
		for (int y = 0; y < 256; y++)
			for (int x = 0; x < 256; x++)
				Paint(tilemap, { Cell(x, y) }, 0, stroke++);
		const double fill = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

		start = std::chrono::steady_clock::now();
		for (int x = 0; x < 256; x++)
			Paint(tilemap, { Cell(x, 128) }, s_None, stroke);
		const double drag = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

		start = std::chrono::steady_clock::now();
		const size_t mismatches = AutoTile::FindMismatches(tilemap).size();
		const double check = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		std::printf("Auto tiling 256 x 256: fill cell by cell %.1f ms, 256-cell drag %.2f ms, mismatch check %.2f ms (%zu)\n", fill, drag, check, mismatches);
		CHECK(mismatches == 0);
	}
}
