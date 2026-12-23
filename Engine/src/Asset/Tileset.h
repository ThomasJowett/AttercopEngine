#pragma once

#include "Renderer/SubTexture2D.h"
#include "Asset/Asset.h"
#include "Asset/Texture.h"
#include "Core/Colour.h"
#include "Core/core.h"
#include "math/Vector2f.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <cstddef>
#include <string>
#include <vector>

namespace tinyxml2
{
class XMLDocument;
}

// A tile's place in a terrain set: the terrain it belongs to and the terrain at each of its 8 slots
struct TileTerrain
{
	// Slots in Tiled's order, clockwise from the top
	enum Slot
	{
		Top,
		TopRight,
		Right,
		BottomRight,
		Bottom,
		BottomLeft,
		Left,
		TopLeft,
		SlotCount
	};
	static constexpr int32_t s_None = -1;

	// The set's index in the tileset, s_None if the tile isn't in one
	int32_t set = s_None;
	// Terrain indices in the set, s_None for none
	int32_t centre = s_None;
	std::array<int32_t, SlotCount> slots{ s_None, s_None, s_None, s_None, s_None, s_None, s_None, s_None };

	bool IsInSet(size_t setIndex) const { return set == (int32_t)setIndex && centre != s_None; }
	bool operator==(const TileTerrain& other) const { return set == other.set && centre == other.centre && slots == other.slots; }
	bool operator!=(const TileTerrain& other) const { return !(*this == other); }
};

struct Terrain
{
	std::string name;
	Colour colour;
};

// Terrains painted into cells, and the rules for which slots a mode matches
struct TerrainSet
{
	enum class Mode
	{
		// The 4 corner slots, a 2x2 grid; a tile's centre comes from its corners
		Corners,
		// All 8 slots and the centre, a 3x3 grid: the 47-tile blob
		CornersAndSides
	};
	// How the Terrain tab draws each tile's slots; the solver follows the map's own layout
	enum class Grid
	{
		Square,
		Isometric
	};

	std::string name;
	Mode mode = Mode::Corners;
	Grid grid = Grid::Square;
	std::vector<Terrain> terrains;
	// The transformed tiles the solver may also place
	bool flipHorizontally = false;
	bool flipVertically = false;
	bool rotate = false;
	// Transformed tiles only where no drawn tile fits
	bool preferDrawnTiles = true;

	bool UsesSlot(size_t slot) const { return mode == Mode::CornersAndSides || slot % 2 == 1; }
	// The most common terrain at a tile's corners, the later terrain on a tie; s_None if no corner has one
	static int32_t CornerCentre(const std::array<int32_t, TileTerrain::SlotCount>& slots);
	// The terrain's index, s_None if it isn't in the set
	int32_t FindTerrain(const std::string& terrainName) const;
	static const char* ModeToText(Mode mode);
	static const char* GridToText(Grid grid);
	static const char* SlotToText(size_t slot);
};

class Tile
{
public:
	enum class CollisionShape
	{
		None,
		Rect,
		Polygon
	};
	void SetProbability(double probability) { m_Probability = probability; }
	double GetProbability() const { return m_Probability; }

	CollisionShape GetCollisionShape() const { return m_CollisionShape; }
	void SetCollisionShape(CollisionShape shape) { m_CollisionShape = shape; }

	const std::vector<Vector2f>& GetVertices() const { return m_Vertices; }
	void SetVertices(const std::vector<Vector2f>& vertices) { m_Vertices = vertices; }

	// A Rect tile that bodies can pass up through and land on
	bool IsOneWay() const { return m_OneWay; }
	void SetOneWay(bool oneWay) { m_OneWay = oneWay; }

	// One frame of a tile's animation: another tile of the tileset, shown for a time
	struct Frame
	{
		uint32_t tile = 0;
		float duration = 0.1f;

		bool operator==(const Frame& other) const { return tile == other.tile && duration == other.duration; }
	};

	const std::vector<Frame>& GetFrames() const { return m_Frames; }
	void SetFrames(const std::vector<Frame>& frames) { m_Frames = frames; }
	bool IsAnimated() const { return !m_Frames.empty(); }
	// All the frames' durations, in seconds
	double GetAnimationLength() const { return GetAnimationLength(m_Frames); }
	// The frame shown at a time in seconds, looping; 0 if it isn't animated
	size_t GetFrameAt(double time) const { return GetFrameAt(m_Frames, time); }
	static double GetAnimationLength(const std::vector<Frame>& frames);
	static size_t GetFrameAt(const std::vector<Frame>& frames, double time);

	const TileTerrain& GetTerrain() const { return m_Terrain; }
	void SetTerrain(const TileTerrain& terrain) { m_Terrain = terrain; }

	// Moves the tile's Y sort point down by this many of its pixels
	int32_t GetSortOffset() const { return m_SortOffset; }
	void SetSortOffset(int32_t sortOffset) { m_SortOffset = sortOffset; }
private:
	double m_Probability = 1.0;
	int32_t m_SortOffset = 0;
	CollisionShape m_CollisionShape = CollisionShape::None;
	bool m_OneWay = false;
	std::vector<Vector2f> m_Vertices;
	std::vector<Frame> m_Frames;
	TileTerrain m_Terrain;
};

class Tileset : public Asset
{
public:
	Tileset();

	Tileset(const std::filesystem::path& filepath);
	Tileset(const std::filesystem::path& filepath, const std::vector<uint8_t>& data);
	virtual bool Load(const std::filesystem::path& filepath) override;
	virtual bool Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data) override;
	bool Save() const;
	bool SaveAs(const std::filesystem::path& filepath) const;
	// The file's contents as SaveAs writes them
	std::string SaveToText() const;

	void SetCurrentTile(uint32_t tile);
	void SetCurrentTile(uint32_t x, uint32_t y);

	Ref<SubTexture2D> GetSubTexture() const { return m_Texture; }

	// The missing-texture checker as a single cell
	void MakeMissing(const std::filesystem::path& filepath) override;
	void SetSubTexture(Ref<SubTexture2D> subTexture);

	Texture::FilterMethod& GetFilterMethod() { return m_FilterMethod; }
	Texture::WrapMethod& GetWrapMethod() { return m_WrapMethod; }

	void ResizeTiles() { m_Tiles.resize(m_Texture->GetNumberOfCells()); };

	void SetTileProbability(size_t tile, double probability);
	void SetTileSortOffset(size_t tile, int32_t sortOffset);
	void SetTileFrames(size_t tile, const std::vector<Tile::Frame>& frames);
	void SetTileTerrain(size_t tile, const TileTerrain& terrain);
	const Tile& GetTile(uint32_t index) const { ASSERT(index < m_Tiles.size(), "Index out of range!"); return m_Tiles[index]; }
	const Tile& GetTile(uint32_t x, uint32_t y) const { return m_Tiles[CoordsToIndex(x, y)]; }
	Tile& GetTile(uint32_t x, uint32_t y) { return m_Tiles[CoordsToIndex(x, y)]; }

	const std::vector<TerrainSet>& GetTerrainSets() const { return m_TerrainSets; }
	TerrainSet& GetTerrainSet(size_t set) { ASSERT(set < m_TerrainSets.size(), "Index out of range!"); return m_TerrainSets[set]; }
	// The set's index, s_None if there's none of that name
	int32_t FindTerrainSet(const std::string& name) const;
	void AddTerrainSet(const TerrainSet& set) { m_TerrainSets.push_back(set); }
	// Takes its tiles out of every set, and renumbers the later sets' tiles
	void RemoveTerrainSet(size_t set);
	// Clears the terrain from its tiles' centres and slots, and renumbers the later terrains
	void RemoveTerrain(size_t set, size_t terrain);
	// Swaps two terrains' places in a set, and their numbers in its tiles
	void SwapTerrains(size_t set, size_t first, size_t second);
	// Whether the tile is a frame of another tile's animation
	bool IsAnimationFrame(size_t tile) const;
	// Takes animation frames out of their sets, and gives Corners tiles the centre their corners make
	void TidyTerrains();

	void SetHasCollision(bool hasCollision) { m_HasCollision = hasCollision; };
	bool HasCollision() const { return m_HasCollision; }

	size_t GetNumberOfTiles() const { return m_Tiles.size(); }

	// Saved by a newer Attercop, so it isn't saved over
	bool IsNewerFormat() const { return m_NewerFormat; }

private:
	void TidyTerrain(size_t tile, bool isFrame);
	uint32_t CoordsToIndex(uint32_t x, uint32_t y) const;
	bool LoadXML(tinyxml2::XMLDocument* doc, const std::filesystem::path& filepath);
	void SaveXML(tinyxml2::XMLDocument& doc) const;
	Ref<SubTexture2D> m_Texture;
	Texture::FilterMethod m_FilterMethod = Texture::FilterMethod::Nearest;
	Texture::WrapMethod m_WrapMethod = Texture::WrapMethod::Repeat;

	std::vector<Tile> m_Tiles;
	std::vector<TerrainSet> m_TerrainSets;

	bool m_HasCollision = false;
	bool m_NewerFormat = false;
};
