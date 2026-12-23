#include "AutoTile.h"

#include "Renderer/SubTexture2D.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace
{
	using Slots = std::array<int32_t, TileTerrain::SlotCount>;
	using Orientation = TilemapComponent::Orientation;

	// Each slot's neighbour in grid space, rows down
	const int s_SlotOffsets[TileTerrain::SlotCount][2] = { { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 } };
	// The cell sharing a corner slot's lattice point, and the slot it sees it at, for TopRight, BottomRight, BottomLeft and TopLeft
	const size_t s_CornerSlots[4] = { TileTerrain::TopRight, TileTerrain::BottomRight, TileTerrain::BottomLeft, TileTerrain::TopLeft };

	// Index 0 to 7 of a cell's flip bits: diagonal 1, vertical 2, horizontal 4
	size_t FlipIndex(uint32_t flips) { return (size_t)(TilemapComponent::FlipsOf(flips) >> 29); }

	// Slots the mode ignores, and blob corners whose two sides aren't the centre, match any terrain
	Slots Canonical(const TerrainSet& set, int32_t centre, Slots slots)
	{
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
		{
			if (!set.UsesSlot(slot))
				slots[slot] = AutoTile::s_Any;
		}
		if (set.mode == TerrainSet::Mode::CornersAndSides)
		{
			for (size_t corner = 1; corner < TileTerrain::SlotCount; corner += 2)
			{
				if (slots[corner - 1] != centre || slots[(corner + 1) % TileTerrain::SlotCount] != centre)
					slots[corner] = AutoTile::s_Any;
			}
		}
		return slots;
	}

	struct Key
	{
		int32_t centre;
		Slots slots;
		bool operator==(const Key& other) const { return centre == other.centre && slots == other.slots; }
	};

	struct KeyHash
	{
		size_t operator()(const Key& key) const
		{
			uint64_t hash = 1469598103934665603ull;
			auto mix = [&hash](int32_t value) { hash = (hash ^ (uint64_t)(uint32_t)value) * 1099511628211ull; };
			mix(key.centre);
			for (int32_t slot : key.slots)
				mix(slot);
			return (size_t)hash;
		}
	};

	struct Candidate
	{
		uint32_t value;
		int32_t centre;
		double probability;
		bool drawn;
	};

	// A set's tiles in every allowed flip, looked up by centre and slots
	struct Rules
	{
		uint64_t fingerprint = 0;
		std::array<std::array<size_t, TileTerrain::SlotCount>, 8> orders{};
		std::vector<Candidate> candidates;
		std::unordered_map<Key, std::vector<size_t>, KeyHash> byPattern;
		// Corners mode re-chooses neighbours whatever their centre
		std::unordered_map<Key, std::vector<size_t>, KeyHash> byCorners;
		// Whether any tile has an edge to nothing; without one, empty cells don't count as an edge
		bool edgesToNothing = false;
	};

	bool HasSquareCells(const TilemapComponent& tilemap)
	{
		if (tilemap.orientation != Orientation::orthogonal || tilemap.tileWidth != tilemap.tileHeight)
			return false;
		const Ref<SubTexture2D> texture = tilemap.tileset ? tilemap.tileset->GetSubTexture() : nullptr;
		return !texture || texture->GetSpriteWidth() == texture->GetSpriteHeight();
	}

	float CellHeightOf(const TilemapComponent& tilemap)
	{
		return tilemap.tileWidth > 0 ? (float)tilemap.tileHeight / (float)tilemap.tileWidth : 1.0f;
	}

	Slots ShownSlots(const Tile& tile, const std::array<size_t, TileTerrain::SlotCount>& order)
	{
		Slots shown;
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
			shown[order[slot]] = tile.GetTerrain().slots[slot];
		return shown;
	}

	uint64_t Fingerprint(const TilemapComponent& tilemap, size_t setIndex)
	{
		uint64_t hash = 1469598103934665603ull;
		auto mix = [&hash](uint64_t value) { hash = (hash ^ value) * 1099511628211ull; };
		const Tileset& tileset = *tilemap.tileset;
		const TerrainSet& set = tileset.GetTerrainSets()[setIndex];
		float cellHeight = CellHeightOf(tilemap);
		uint32_t cellHeightBits;
		std::memcpy(&cellHeightBits, &cellHeight, sizeof(cellHeightBits));
		mix((uint64_t)(uintptr_t)&tileset);
		mix(setIndex);
		mix((uint64_t)tilemap.orientation);
		mix(cellHeightBits);
		mix(HasSquareCells(tilemap));
		mix((uint64_t)set.mode);
		mix((uint64_t)set.flipHorizontally | (uint64_t)set.flipVertically << 1 | (uint64_t)set.rotate << 2 | (uint64_t)set.preferDrawnTiles << 3);
		mix(tileset.GetNumberOfTiles());
		for (uint32_t i = 0; i < tileset.GetNumberOfTiles(); i++)
		{
			const Tile& tile = tileset.GetTile(i);
			if (!tile.GetTerrain().IsInSet(setIndex))
				continue;
			mix(i);
			mix((uint64_t)(uint32_t)tile.GetTerrain().centre);
			for (int32_t slot : tile.GetTerrain().slots)
				mix((uint64_t)(uint32_t)slot);
			double probability = tile.GetProbability();
			uint64_t probabilityBits;
			std::memcpy(&probabilityBits, &probability, sizeof(probabilityBits));
			mix(probabilityBits);
		}
		return hash;
	}

	// The last rules made, kept while the tileset and map settings are unchanged, so painting cell by cell from Lua is cheap
	const Rules& GetRules(const TilemapComponent& tilemap, size_t setIndex)
	{
		static Rules s_Rules;
		const uint64_t fingerprint = Fingerprint(tilemap, setIndex);
		if (fingerprint == s_Rules.fingerprint && !s_Rules.candidates.empty())
			return s_Rules;

		Rules rules;
		rules.fingerprint = fingerprint;
		for (size_t index = 0; index < 8; index++)
			rules.orders[index] = AutoTile::FlippedSlotOrder(tilemap.orientation, CellHeightOf(tilemap), (uint32_t)index << 29);

		const Tileset& tileset = *tilemap.tileset;
		const TerrainSet& set = tileset.GetTerrainSets()[setIndex];
		const std::vector<uint32_t> flipsList = AutoTile::AllowedFlips(tilemap, set);
		for (uint32_t i = 0; i < tileset.GetNumberOfTiles(); i++)
		{
			const Tile& tile = tileset.GetTile(i);
			if (!tile.GetTerrain().IsInSet(setIndex))
				continue;
			// A symmetric tile's flips that look the same aren't added again, so they don't raise its chance
			std::vector<Slots> added;
			for (uint32_t flips : flipsList)
			{
				const int32_t centre = tile.GetTerrain().centre;
				const Slots slots = Canonical(set, centre, ShownSlots(tile, rules.orders[FlipIndex(flips)]));
				if (std::find(added.begin(), added.end(), slots) != added.end())
					continue;
				added.push_back(slots);
				const size_t index = rules.candidates.size();
				rules.candidates.push_back({ (i + 1) | flips, centre, tile.GetProbability(), flips == 0 });
				rules.byPattern[{ centre, slots }].push_back(index);
				rules.edgesToNothing |= std::find(slots.begin(), slots.end(), TileTerrain::s_None) != slots.end();
				rules.byCorners[{ AutoTile::s_Any, slots }].push_back(index);
			}
		}
		// Kept even with no candidates, so the next call doesn't build them again
		if (rules.candidates.empty())
			rules.candidates.push_back({ 0, TileTerrain::s_None, 0.0, true });
		s_Rules = std::move(rules);
		return s_Rules;
	}

	// 0 to 1 from a cell and a stroke
	double CellRandom(Astar::GridCoord cell, uint32_t stroke)
	{
		uint64_t z = ((uint64_t)(uint32_t)cell.x << 32 | (uint32_t)cell.y) ^ ((uint64_t)stroke * 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		z ^= z >> 31;
		return (double)(z >> 11) / (double)(1ull << 53);
	}

	class Solver
	{
	public:
		Solver(const TilemapComponent& tilemap, size_t setIndex)
			: m_Map(tilemap), m_Tileset(*tilemap.tileset), m_Set(tilemap.tileset->GetTerrainSets()[setIndex]), m_SetIndex(setIndex),
			m_Rules(GetRules(tilemap, setIndex)), m_Width((int)tilemap.tilesWide), m_Height((int)tilemap.tilesHigh)
		{
		}

		bool InMap(Astar::GridCoord cell) const
		{
			return cell.x >= 0 && cell.y >= 0 && cell.x < m_Width && cell.y < m_Height
				&& (size_t)cell.y < m_Map.tiles.size() && (size_t)cell.x < m_Map.tiles[(size_t)cell.y].size();
		}
		uint32_t ValueAt(Astar::GridCoord cell) const { return m_Map.tiles[(size_t)cell.y][(size_t)cell.x]; }
		int64_t KeyOf(Astar::GridCoord cell) const { return (int64_t)cell.y * m_Width + cell.x; }

		// The tile in a value if it's in this set
		const Tile* SetTileOf(uint32_t value) const
		{
			const uint32_t tile = TilemapComponent::TileOf(value);
			if (tile == 0 || tile > m_Tileset.GetNumberOfTiles())
				return nullptr;
			const Tile& found = m_Tileset.GetTile(tile - 1);
			return found.GetTerrain().IsInSet(m_SetIndex) ? &found : nullptr;
		}
		int32_t TerrainOf(uint32_t value) const
		{
			const Tile* tile = SetTileOf(value);
			return tile ? tile->GetTerrain().centre : TileTerrain::s_None;
		}
		// Only empty cells and this set's cells are re-chosen
		bool IsChangeable(uint32_t value) const { return TilemapComponent::TileOf(value) == 0 || SetTileOf(value); }
		// A tile that isn't in the set, such as one painted by hand
		bool IsOtherTile(Astar::GridCoord cell) const { return !IsChangeable(ValueAt(cell)); }
		Slots ShownSlotsOf(uint32_t value) const
		{
			const Tile* tile = SetTileOf(value);
			return tile ? ShownSlots(*tile, m_Rules.orders[FlipIndex(value)]) : Slots{};
		}

		// A 3x3 cell's slots: each the earliest terrain of the cells sharing it, so only a later terrain's tiles draw the edge between them.
		// Off the map is the cell's own terrain, and so is a tile from outside the set, or an empty cell when no tile has an edge to nothing
		template<typename TerrainAt, typename IsOther>
		Slots SharedSlots(Astar::GridCoord cell, int32_t centre, TerrainAt terrainAt, IsOther isOtherTile) const
		{
			auto at = [&](int dx, int dy)
				{
					const Astar::GridCoord other(cell.x + dx, cell.y + dy);
					if (!InMap(other) || isOtherTile(other))
						return centre;
					const int32_t terrain = terrainAt(other);
					return terrain == TileTerrain::s_None && !m_Rules.edgesToNothing ? centre : terrain;
				};
			Slots raw;
			for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
			{
				const int dx = s_SlotOffsets[slot][0];
				const int dy = s_SlotOffsets[slot][1];
				int32_t value = std::min(centre, at(dx, dy));
				if (dx != 0 && dy != 0)
					value = std::min({ value, at(dx, 0), at(0, dy) });
				raw[slot] = value;
			}
			return Canonical(m_Set, centre, raw);
		}

		bool Fits(uint32_t value, int32_t centre, const Slots& required) const
		{
			const Tile* tile = SetTileOf(value);
			if (!tile || (centre != AutoTile::s_Any && tile->GetTerrain().centre != centre))
				return false;
			return Canonical(m_Set, tile->GetTerrain().centre, ShownSlotsOf(value)) == required;
		}

		// A tile for a cell, keeping its own if it fits; false if none fits
		bool Choose(Astar::GridCoord cell, int32_t centre, const Slots& required, int32_t preferredCentre, uint32_t stroke, uint32_t& chosen) const
		{
			const uint32_t current = ValueAt(cell);
			if (Fits(current, centre, required) && (preferredCentre == AutoTile::s_Any || TerrainOf(current) == preferredCentre))
			{
				chosen = current;
				return true;
			}

			const auto& index = centre == AutoTile::s_Any ? m_Rules.byCorners : m_Rules.byPattern;
			const auto found = index.find({ centre, required });
			if (found == index.end() || found->second.empty())
				return false;

			std::vector<size_t> options = found->second;
			auto keepIf = [&options](auto predicate)
				{
					std::vector<size_t> kept;
					std::copy_if(options.begin(), options.end(), std::back_inserter(kept), predicate);
					if (!kept.empty())
						options = std::move(kept);
				};
			if (preferredCentre != AutoTile::s_Any)
				keepIf([&](size_t i) { return m_Rules.candidates[i].centre == preferredCentre; });
			if (m_Set.preferDrawnTiles)
				keepIf([&](size_t i) { return m_Rules.candidates[i].drawn; });

			double total = 0.0;
			for (size_t i : options)
				total += std::max(0.0, m_Rules.candidates[i].probability);
			double pick = CellRandom(cell, stroke) * total;
			chosen = m_Rules.candidates[options.front()].value;
			for (size_t i : options)
			{
				pick -= std::max(0.0, m_Rules.candidates[i].probability);
				if (pick < 0.0)
				{
					chosen = m_Rules.candidates[i].value;
					break;
				}
			}
			return true;
		}

		// Painted cells and their 8 neighbours, each once, in the map
		std::vector<Astar::GridCoord> Affected(const std::vector<Astar::GridCoord>& painted) const
		{
			std::vector<Astar::GridCoord> cells;
			std::unordered_set<int64_t> seen;
			for (const Astar::GridCoord& cell : painted)
			{
				if (seen.insert(KeyOf(cell)).second)
					cells.push_back(cell);
			}
			for (const Astar::GridCoord& cell : painted)
			{
				for (const auto& offset : s_SlotOffsets)
				{
					const Astar::GridCoord neighbour(cell.x + offset[0], cell.y + offset[1]);
					if (InMap(neighbour) && seen.insert(KeyOf(neighbour)).second)
						cells.push_back(neighbour);
				}
			}
			return cells;
		}

		AutoTile::Result PaintCentres(const std::vector<Astar::GridCoord>& painted, int32_t terrain, uint32_t stroke) const
		{
			std::unordered_map<int64_t, int32_t> paintedTerrain;
			for (const Astar::GridCoord& cell : painted)
				paintedTerrain[KeyOf(cell)] = terrain;
			auto terrainAt = [&](Astar::GridCoord cell)
				{
					const auto found = paintedTerrain.find(KeyOf(cell));
					return found != paintedTerrain.end() ? found->second : TerrainOf(ValueAt(cell));
				};

			const std::vector<Astar::GridCoord> affected = Affected(painted);
			std::vector<AutoTile::Missing> failedPainted;
			AutoTile::Result result;
			// A painted cell no tile fits keeps its terrain, so its neighbours are chosen again around it
			for (;;)
			{
				result = {};
				std::vector<int64_t> failed;
				for (const Astar::GridCoord& cell : affected)
				{
					const auto paintedFound = paintedTerrain.find(KeyOf(cell));
					const bool isPainted = paintedFound != paintedTerrain.end();
					const uint32_t current = ValueAt(cell);
					if (isPainted && terrain == TileTerrain::s_None)
					{
						if (current != 0)
							result.changes.push_back({ cell, 0 });
						continue;
					}
					const int32_t centre = isPainted ? terrain : TerrainOf(current);
					if (centre == TileTerrain::s_None)
						continue;

					const Slots required = SharedSlots(cell, centre, terrainAt,
						[&](Astar::GridCoord other) { return paintedTerrain.count(KeyOf(other)) == 0 && IsOtherTile(other); });
					uint32_t chosen = current;
					if (!Choose(cell, centre, required, AutoTile::s_Any, stroke, chosen))
					{
						if (isPainted)
						{
							failed.push_back(KeyOf(cell));
							failedPainted.push_back({ cell, centre, required });
						}
						else
							result.missing.push_back({ cell, centre, required });
						continue;
					}
					if (chosen != current)
						result.changes.push_back({ cell, chosen });
				}
				if (failed.empty())
					break;
				for (int64_t key : failed)
					paintedTerrain.erase(key);
			}
			result.missing.insert(result.missing.begin(), failedPainted.begin(), failedPainted.end());
			return result;
		}

		// The lattice point at a corner slot of a cell
		static Astar::GridCoord CornerPoint(Astar::GridCoord cell, size_t slot)
		{
			switch (slot)
			{
			case TileTerrain::TopRight: return { cell.x + 1, cell.y };
			case TileTerrain::BottomRight: return { cell.x + 1, cell.y + 1 };
			case TileTerrain::BottomLeft: return { cell.x, cell.y + 1 };
			default: return { cell.x, cell.y };
			}
		}

		// The terrain the set's tiles around a lattice point give it, most common first; none if no set tile touches it
		int32_t ReadCorner(Astar::GridCoord point) const
		{
			// The cells around the point, with the slot each sees it at
			const std::pair<Astar::GridCoord, size_t> around[4] = {
				{ { point.x - 1, point.y - 1 }, TileTerrain::BottomRight },
				{ { point.x, point.y - 1 }, TileTerrain::BottomLeft },
				{ { point.x - 1, point.y }, TileTerrain::TopRight },
				{ { point.x, point.y }, TileTerrain::TopLeft },
			};
			std::array<std::pair<int32_t, int>, 4> votes{};
			size_t voteCount = 0;
			for (const auto& [cell, slot] : around)
			{
				if (!InMap(cell) || !SetTileOf(ValueAt(cell)))
					continue;
				const int32_t value = ShownSlotsOf(ValueAt(cell))[slot];
				size_t i = 0;
				while (i < voteCount && votes[i].first != value)
					i++;
				if (i == voteCount)
					votes[voteCount++] = { value, 0 };
				votes[i].second++;
			}
			int32_t best = TileTerrain::s_None;
			int bestVotes = 0;
			for (size_t i = 0; i < voteCount; i++)
			{
				if (votes[i].second > bestVotes)
				{
					best = votes[i].first;
					bestVotes = votes[i].second;
				}
			}
			return best;
		}

		AutoTile::Result PaintCorners(const std::vector<Astar::GridCoord>& painted, int32_t terrain, uint32_t stroke) const
		{
			// Painting a cell sets its 4 corners; the rest keep what their tiles say
			std::unordered_map<int64_t, int32_t> corners;
			auto pointKey = [this](Astar::GridCoord point) { return (int64_t)point.y * (m_Width + 1) + point.x; };
			std::unordered_set<int64_t> paintedKeys;
			for (const Astar::GridCoord& cell : painted)
			{
				paintedKeys.insert(KeyOf(cell));
				for (size_t slot : s_CornerSlots)
					corners[pointKey(CornerPoint(cell, slot))] = terrain;
			}

			AutoTile::Result result;
			for (const Astar::GridCoord& cell : Affected(painted))
			{
				const bool isPainted = paintedKeys.count(KeyOf(cell)) > 0;
				const uint32_t current = ValueAt(cell);
				if (!isPainted && !IsChangeable(current))
					continue;
				if (isPainted && terrain == TileTerrain::s_None)
				{
					if (current != 0)
						result.changes.push_back({ cell, 0 });
					continue;
				}

				Slots raw;
				raw.fill(AutoTile::s_Any);
				bool anyTerrain = false;
				bool anyNone = false;
				for (size_t slot : s_CornerSlots)
				{
					const Astar::GridCoord point = CornerPoint(cell, slot);
					const auto found = corners.find(pointKey(point));
					raw[slot] = found != corners.end() ? found->second : ReadCorner(point);
					anyTerrain |= raw[slot] != TileTerrain::s_None;
					anyNone |= raw[slot] == TileTerrain::s_None;
				}
				const Slots required = Canonical(m_Set, AutoTile::s_Any, raw);

				// A neighbour left with no terrain at any corner is emptied
				if (!isPainted && !anyTerrain)
				{
					if (current != 0)
						result.changes.push_back({ cell, 0 });
					continue;
				}

				const int32_t centre = isPainted ? terrain : AutoTile::s_Any;
				const int32_t preferred = isPainted ? AutoTile::s_Any : TerrainOf(current);
				uint32_t chosen = current;
				if (!Choose(cell, centre, required, preferred == TileTerrain::s_None ? AutoTile::s_Any : preferred, stroke, chosen))
				{
					// An empty cell beside the stroke stays empty if the set has no edge to nothing, as in a set of only grass and path
					if (!isPainted && TilemapComponent::TileOf(current) == 0 && anyNone)
						continue;
					result.missing.push_back({ cell, centre, required });
					continue;
				}
				if (chosen != current)
					result.changes.push_back({ cell, chosen });
			}
			return result;
		}

		// Whether a set cell's tile fits its neighbours
		bool Matches(Astar::GridCoord cell) const
		{
			const uint32_t value = ValueAt(cell);
			const int32_t centre = TerrainOf(value);
			const Slots shown = ShownSlotsOf(value);
			if (m_Set.mode == TerrainSet::Mode::Corners)
			{
				for (size_t slot : s_CornerSlots)
				{
					const Astar::GridCoord point = CornerPoint(cell, slot);
					// The other cells at this point, and the slot each sees it at
					const std::pair<Astar::GridCoord, size_t> around[4] = {
						{ { point.x - 1, point.y - 1 }, TileTerrain::BottomRight },
						{ { point.x, point.y - 1 }, TileTerrain::BottomLeft },
						{ { point.x - 1, point.y }, TileTerrain::TopRight },
						{ { point.x, point.y }, TileTerrain::TopLeft },
					};
					// Only tiles of the set agree or not; an empty cell may just not be painted yet
					for (const auto& [other, otherSlot] : around)
					{
						if (other == cell || !InMap(other) || !SetTileOf(ValueAt(other)))
							continue;
						if (ShownSlotsOf(ValueAt(other))[otherSlot] != shown[slot])
							return false;
					}
				}
				return true;
			}

			return Canonical(m_Set, centre, shown) == SharedSlots(cell, centre, [this](Astar::GridCoord other) { return TerrainOf(ValueAt(other)); },
				[this](Astar::GridCoord other) { return IsOtherTile(other); });
		}

	private:
		const TilemapComponent& m_Map;
		const Tileset& m_Tileset;
		const TerrainSet& m_Set;
		size_t m_SetIndex;
		const Rules& m_Rules;
		int m_Width;
		int m_Height;
	};

	bool CanSolve(const TilemapComponent& tilemap, size_t set)
	{
		return AutoTile::Supports(tilemap) && tilemap.tileset && set < tilemap.tileset->GetTerrainSets().size();
	}
}

namespace AutoTile
{
	bool Supports(const TilemapComponent& tilemap)
	{
		return tilemap.orientation == Orientation::orthogonal || tilemap.orientation == Orientation::isometric;
	}

	std::vector<uint32_t> AllowedFlips(const TerrainSet& set, bool squareTiles)
	{
		const bool isometric = set.grid == TerrainSet::Grid::Isometric;
		const bool horizontal = set.flipHorizontally;
		const bool vertical = set.flipVertically && !isometric;
		const bool rotate = set.rotate && !isometric && squareTiles;

		const uint32_t h = TilemapComponent::s_FlipHorizontal;
		const uint32_t v = TilemapComponent::s_FlipVertical;
		const uint32_t clockwise = TilemapComponent::RotateFlips(0, true);
		const uint32_t anticlockwise = TilemapComponent::RotateFlips(0, false);
		std::vector<uint32_t> flips{ 0 };
		if (rotate && (horizontal || vertical))
		{
			for (uint32_t index = 1; index < 8; index++)
				flips.push_back(index << 29);
			return flips;
		}
		if (rotate)
			return { 0, clockwise, h | v, anticlockwise };
		if (horizontal)
			flips.push_back(h);
		if (vertical)
			flips.push_back(v);
		if (horizontal && vertical)
			flips.push_back(h | v);
		return flips;
	}

	std::vector<uint32_t> AllowedFlips(const TilemapComponent& tilemap, const TerrainSet& set)
	{
		// The map decides: iso maps only flip horizontally, and only square cells rotate
		TerrainSet onMap = set;
		onMap.grid = tilemap.orientation == Orientation::isometric ? TerrainSet::Grid::Isometric : TerrainSet::Grid::Square;
		return AllowedFlips(onMap, HasSquareCells(tilemap));
	}

	std::array<size_t, TileTerrain::SlotCount> FlippedSlotOrder(Orientation orientation, float cellHeight, uint32_t flips)
	{
		// Each slot's direction in the tile image, as a unit cell
		std::array<Vector2f, TileTerrain::SlotCount> directions;
		const Vector2f origin = TilemapComponent::GridToLocal(orientation, cellHeight, Vector2f(0.0f, 0.0f));
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
		{
			const Vector2f local = TilemapComponent::GridToLocal(orientation, cellHeight, Vector2f((float)s_SlotOffsets[slot][0], (float)s_SlotOffsets[slot][1])) - origin;
			directions[slot] = Vector2f(local.x, -local.y / cellHeight);
		}

		std::array<size_t, TileTerrain::SlotCount> order{};
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
		{
			const Vector2f centre(0.5f, 0.5f);
			const Vector2f shown = TilemapComponent::FlipImagePoint(directions[slot] + centre, flips) - centre;
			// The slot pointing the nearest way
			float best = -2.0f;
			for (size_t candidate = 0; candidate < TileTerrain::SlotCount; candidate++)
			{
				const Vector2f& direction = directions[candidate];
				const float similarity = (shown.x * direction.x + shown.y * direction.y)
					/ std::max(1e-6f, std::sqrt((shown.x * shown.x + shown.y * shown.y) * (direction.x * direction.x + direction.y * direction.y)));
				if (similarity > best)
				{
					best = similarity;
					order[slot] = candidate;
				}
			}
		}
		return order;
	}

	int32_t TerrainAt(const TilemapComponent& tilemap, size_t set, Astar::GridCoord cell)
	{
		if (!CanSolve(tilemap, set))
			return TileTerrain::s_None;
		const Solver solver(tilemap, set);
		return solver.InMap(cell) ? solver.TerrainOf(solver.ValueAt(cell)) : TileTerrain::s_None;
	}

	Result Paint(const TilemapComponent& tilemap, size_t set, const std::vector<Astar::GridCoord>& cells, int32_t terrain, uint32_t stroke)
	{
		if (!CanSolve(tilemap, set))
			return {};
		const Solver solver(tilemap, set);
		std::vector<Astar::GridCoord> painted;
		painted.reserve(cells.size());
		for (const Astar::GridCoord& cell : cells)
		{
			if (solver.InMap(cell))
				painted.push_back(cell);
		}
		if (tilemap.tileset->GetTerrainSets()[set].mode == TerrainSet::Mode::Corners)
			return solver.PaintCorners(painted, terrain, stroke);
		return solver.PaintCentres(painted, terrain, stroke);
	}

	std::vector<Astar::GridCoord> FillArea(const TilemapComponent& tilemap, size_t set, Astar::GridCoord start)
	{
		std::vector<Astar::GridCoord> area;
		if (!CanSolve(tilemap, set))
			return area;
		const Solver solver(tilemap, set);
		if (!solver.InMap(start))
			return area;

		// A cell whose tile isn't in the set fills only itself
		const uint32_t startValue = solver.ValueAt(start);
		const int32_t terrain = solver.TerrainOf(startValue);
		if (terrain == TileTerrain::s_None && TilemapComponent::TileOf(startValue) != 0)
			return { start };
		auto same = [&](Astar::GridCoord cell)
			{
				const uint32_t value = solver.ValueAt(cell);
				return terrain == TileTerrain::s_None ? TilemapComponent::TileOf(value) == 0 : solver.TerrainOf(value) == terrain;
			};

		std::vector<bool> visited((size_t)tilemap.tilesWide * tilemap.tilesHigh, false);
		std::queue<Astar::GridCoord> queue;
		queue.push(start);
		visited[(size_t)solver.KeyOf(start)] = true;
		while (!queue.empty())
		{
			const Astar::GridCoord cell = queue.front();
			queue.pop();
			area.push_back(cell);
			for (const Astar::GridCoord& neighbour : tilemap.GetCellNeighbours(cell))
			{
				if (solver.InMap(neighbour) && !visited[(size_t)solver.KeyOf(neighbour)] && same(neighbour))
				{
					visited[(size_t)solver.KeyOf(neighbour)] = true;
					queue.push(neighbour);
				}
			}
		}
		return area;
	}

	std::vector<Astar::GridCoord> FindMismatches(const TilemapComponent& tilemap)
	{
		std::vector<Astar::GridCoord> mismatches;
		if (!Supports(tilemap) || !tilemap.tileset)
			return mismatches;
		for (size_t set = 0; set < tilemap.tileset->GetTerrainSets().size(); set++)
		{
			const Solver solver(tilemap, set);
			for (int y = 0; y < (int)tilemap.tilesHigh; y++)
			{
				for (int x = 0; x < (int)tilemap.tilesWide; x++)
				{
					const Astar::GridCoord cell(x, y);
					if (solver.InMap(cell) && solver.SetTileOf(solver.ValueAt(cell)) && !solver.Matches(cell))
						mismatches.push_back(cell);
				}
			}
		}
		return mismatches;
	}

	int64_t FindFullTile(const Tileset& tileset, size_t setIndex, size_t terrain)
	{
		if (setIndex >= tileset.GetTerrainSets().size())
			return -1;
		const TerrainSet& set = tileset.GetTerrainSets()[setIndex];
		int64_t best = -1;
		double bestProbability = -1.0;
		for (uint32_t i = 0; i < tileset.GetNumberOfTiles(); i++)
		{
			const Tile& tile = tileset.GetTile(i);
			const TileTerrain& tileTerrain = tile.GetTerrain();
			if (!tileTerrain.IsInSet(setIndex) || tileTerrain.centre != (int32_t)terrain)
				continue;
			bool full = true;
			for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
				full &= !set.UsesSlot(slot) || tileTerrain.slots[slot] == (int32_t)terrain;
			if (full && tile.GetProbability() > bestProbability)
			{
				best = i;
				bestProbability = tile.GetProbability();
			}
		}
		return best;
	}

	std::string Describe(const TerrainSet& set, const Pattern& pattern)
	{
		auto name = [&set](int32_t terrain) -> std::string
			{
				if (terrain >= 0 && (size_t)terrain < set.terrains.size())
					return set.terrains[(size_t)terrain].name;
				return "none";
			};
		std::string text = pattern.centre == s_Any ? "No tile with " : "No " + name(pattern.centre) + " tile with ";
		bool first = true;
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
		{
			if (pattern.slots[slot] == s_Any)
				continue;
			text += (first ? "" : ", ") + std::string(TerrainSet::SlotToText(slot)) + ": " + name(pattern.slots[slot]);
			first = false;
		}
		return text;
	}

	std::string Describe(const TerrainSet& set, const Missing& missing)
	{
		return Describe(set, Pattern{ missing.centre, missing.slots });
	}

	std::vector<PairCoverage> GetCoverage(const Tileset& tileset, size_t setIndex)
	{
		if (setIndex >= tileset.GetTerrainSets().size())
			return {};
		const Ref<SubTexture2D> texture = tileset.GetSubTexture();
		const bool squareTiles = !texture || texture->GetSpriteWidth() == texture->GetSpriteHeight();
		return GetCoverage(tileset, setIndex, AllowedFlips(tileset.GetTerrainSets()[setIndex], squareTiles));
	}

	std::vector<PairCoverage> GetCoverage(const Tileset& tileset, size_t setIndex, const std::vector<uint32_t>& flipsList)
	{
		std::vector<PairCoverage> pairs;
		if (setIndex >= tileset.GetTerrainSets().size())
			return pairs;
		const TerrainSet& set = tileset.GetTerrainSets()[setIndex];
		const bool corners = set.mode == TerrainSet::Mode::Corners;
		const bool isometric = set.grid == TerrainSet::Grid::Isometric;
		const Orientation orientation = isometric ? Orientation::isometric : Orientation::orthogonal;
		const float cellHeight = isometric ? 0.5f : 1.0f;

		// Every set tile as it shows in each flip
		struct Shown
		{
			Pattern pattern;
			bool drawn;
		};
		std::vector<Shown> shown;
		std::vector<std::array<size_t, TileTerrain::SlotCount>> orders;
		for (uint32_t flips : flipsList)
			orders.push_back(FlippedSlotOrder(orientation, cellHeight, flips));
		for (uint32_t i = 0; i < tileset.GetNumberOfTiles(); i++)
		{
			const Tile& tile = tileset.GetTile(i);
			if (!tile.GetTerrain().IsInSet(setIndex))
				continue;
			const int32_t centre = tile.GetTerrain().centre;
			for (size_t f = 0; f < flipsList.size(); f++)
				shown.push_back({ { corners ? s_Any : centre, Canonical(set, centre, ShownSlots(tile, orders[f])) }, flipsList[f] == 0 });
		}
		auto covered = [&shown](const Pattern& pattern, bool drawnOnly)
			{
				return std::any_of(shown.begin(), shown.end(), [&](const Shown& tile)
					{
						return (!drawnOnly || tile.drawn) && tile.pattern.centre == pattern.centre && tile.pattern.slots == pattern.slots;
					});
			};

		// Each pair of terrains, or the one terrain against nothing
		std::vector<std::pair<int32_t, int32_t>> terrainPairs;
		if (set.terrains.size() == 1)
			terrainPairs.emplace_back(TileTerrain::s_None, 0);
		for (int32_t a = 0; a < (int32_t)set.terrains.size(); a++)
			for (int32_t b = a + 1; b < (int32_t)set.terrains.size(); b++)
				terrainPairs.emplace_back(a, b);

		for (const auto& [a, b] : terrainPairs)
		{
			PairCoverage pair;
			pair.first = a;
			pair.second = b;
			// Every pattern of the two, and whether it's one terrain throughout
			std::vector<std::pair<Pattern, bool>> patterns;
			if (corners)
			{
				for (unsigned bits = 0; bits < 16; bits++)
				{
					Pattern pattern;
					pattern.slots.fill(s_Any);
					for (size_t bit = 0; bit < 4; bit++)
						pattern.slots[s_CornerSlots[bit]] = (bits >> bit) & 1 ? b : a;
					patterns.emplace_back(pattern, bits == 0 || bits == 15);
				}
			}
			else
			{
				// The later terrain's tiles draw the edge, so the earlier one has only its full tile
				for (unsigned bits = 0; bits < 256; bits++)
				{
					Slots slots;
					for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
						slots[slot] = (bits >> slot) & 1 ? b : a;
					const Pattern pattern{ b, Canonical(set, b, slots) };
					if (std::none_of(patterns.begin(), patterns.end(), [&](const auto& added) { return added.first.slots == pattern.slots; }))
						patterns.emplace_back(pattern, bits == 255);
				}
				if (a != TileTerrain::s_None)
				{
					Pattern full{ a, {} };
					full.slots.fill(a);
					patterns.emplace_back(full, true);
				}
			}

			pair.joined = a == TileTerrain::s_None;
			for (const auto& [pattern, isFull] : patterns)
			{
				pair.total++;
				// No terrain anywhere is an empty cell, not a tile
				const bool empty = a == TileTerrain::s_None && std::all_of(pattern.slots.begin(), pattern.slots.end(),
					[](int32_t slot) { return slot == s_Any || slot == TileTerrain::s_None; });
				if (empty || covered(pattern, true))
					pair.drawn++;
				const bool has = empty || covered(pattern, false);
				if (has)
				{
					pair.withFlips++;
					pair.joined |= !isFull;
				}
				else
					pair.missing.push_back(pattern);
				// The empty cell isn't a tile to draw
				if (!empty)
				{
					pair.patterns.push_back(pattern);
					pair.has.push_back(has);
				}
			}
			if (!pair.joined)
			{
				// Two terrains no tile joins can't meet, so only their full tiles matter
				pair.missing.clear();
				for (const auto& [pattern, isFull] : patterns)
				{
					if (isFull && !covered(pattern, false))
						pair.missing.push_back(pattern);
				}
			}
			pairs.push_back(std::move(pair));
		}
		return pairs;
	}
}
