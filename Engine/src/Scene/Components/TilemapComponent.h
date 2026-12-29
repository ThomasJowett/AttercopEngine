#pragma once

#include "Asset/Tileset.h"
#include "Core/Colour.h"
#include "Renderer/Mesh.h"
#include "AI/Astar.h"
#include "Physics/CollisionLayers.h"
#include "Physics/PhysicsHandle.h"
#include "Physics/TileOutlines.h"

#include <array>
#include <cstddef>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <utility>
#include "Reflection/ReflectionFwd.h"
#include "Core/core.h"
#include "math/Vector2f.h"

class Texture2D;
class Tileset;

// A quad showing an animated tile: its first vertex, and the image corner each of its 4 vertices shows
struct AnimatedQuad
{
	uint32_t firstVertex = 0;
	std::array<uint8_t, 4> corners{};
};

// The quads of one animated tile, all showing the same frame
struct AnimatedTile
{
	// The tile's index in the tileset
	uint32_t tile = 0;
	std::vector<Tile::Frame> frames;
	std::vector<AnimatedQuad> quads;
	// The frame the quads show; none until it first animates, when they show the tile itself
	size_t shownFrame = std::numeric_limits<size_t>::max();
};

// A tilemap mesh's animated tiles, with every tile's texture corners to draw their frames from
struct TileAnimation
{
	std::vector<AnimatedTile> tiles;
	std::vector<std::array<Vector2f, 4>> tileCoords;
};

struct RebuildResult
{
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
	Ref<Texture2D> texture;
	Colour tint;
	TileAnimation animation;
	bool ySorted = false;
	uint32_t rebuildId = 0;
};

struct RebuildState
{
	std::mutex mutex;
	RebuildResult result;
	bool hasResult = false;
	uint32_t currentRebuildId = 0;
};

struct TilemapComponent
{
	enum class Orientation
	{
		orthogonal,
		isometric,
		staggered,
		hexagonal
	};

	// A cell's value is its tile's index + 1 (0 for none), with Tiled's flip bits on top
	static constexpr uint32_t s_FlipHorizontal = 0x80000000u;
	static constexpr uint32_t s_FlipVertical = 0x40000000u;
	// Swaps the image's x and y, before the other two flips
	static constexpr uint32_t s_FlipDiagonal = 0x20000000u;
	static constexpr uint32_t s_FlipBits = s_FlipHorizontal | s_FlipVertical | s_FlipDiagonal;

	Ref<Tileset> tileset;
	Colour tint{ 1.0f, 1.0f,1.0f,1.0f };
	bool visible = true;
	bool ySort = false;

	std::vector<std::vector<uint32_t>> tiles;
	uint32_t tilesWide = 0;
	uint32_t tilesHigh = 0;

	uint32_t tileWidth = 32;
	uint32_t tileHeight = 32;

	Orientation orientation = Orientation::orthogonal;

	bool isTrigger = false;
	uint16_t layer = CollisionLayers::s_DefaultLayer;
	uint16_t mask = CollisionLayers::s_Everything;

	Ref<Mesh> mesh;
	// Whether the mesh's vertices hold Y sort points, which can lag ySort until a rebuild finishes
	bool meshYSorted = false;

	// The body in the scene's physics world, while the scene runs with collision
	OwnedPhysicsHandle<PhysicsBodyHandle> runtimeBody;
	// The tiles changed since the body was made, so it's rebuilt before the next physics step
	bool collisionChanged = false;
	// The tiles changed from Lua, so the mesh is rebuilt when the scene is next drawn
	bool meshChanged = false;

	Ref<RebuildState> rebuildState;

	// The animated tiles of this tilemap's own mesh; a copy has none, so it builds its own mesh before animating
	Ref<TileAnimation> animation;
	// Seconds the tiles have animated for, one clock for the whole tilemap
	double animationTime = 0.0;

	// Counts Lua's terrain paints, seeding their random tile choices
	uint32_t terrainStroke = 0;

	TilemapComponent() = default;
	TilemapComponent(const TilemapComponent& other)
		: tileset(other.tileset), tint(other.tint), visible(other.visible), ySort(other.ySort), tiles(other.tiles),
		  tilesWide(other.tilesWide), tilesHigh(other.tilesHigh),
		  tileWidth(other.tileWidth), tileHeight(other.tileHeight),
		  orientation(other.orientation), isTrigger(other.isTrigger), layer(other.layer), mask(other.mask),
		  mesh(other.mesh), meshYSorted(other.meshYSorted), rebuildState(nullptr), animation(nullptr), m_PathfindingGrid(nullptr)
	{
	}

	TilemapComponent& operator=(const TilemapComponent& other)
	{
		if (this == &other)
			return *this;

		tileset = other.tileset;
		tint = other.tint;
		visible = other.visible;
		ySort = other.ySort;
		tiles = other.tiles;
		tilesWide = other.tilesWide;
		tilesHigh = other.tilesHigh;
		tileWidth = other.tileWidth;
		tileHeight = other.tileHeight;
		orientation = other.orientation;
		isTrigger = other.isTrigger;
		layer = other.layer;
		mask = other.mask;
		mesh = other.mesh;
		meshYSorted = other.meshYSorted;
		runtimeBody = PhysicsBodyHandle();
		rebuildState = nullptr;
		animation = nullptr;
		animationTime = 0.0;
		m_PathfindingGrid = nullptr;

		return *this;
	}

	// A move keeps rebuildState, which a copy nulls, so a moved tilemap still picks up its background rebuild
	TilemapComponent(TilemapComponent&& other) noexcept
		: tileset(std::move(other.tileset)), tint(other.tint), visible(other.visible), ySort(other.ySort), tiles(std::move(other.tiles)),
		  tilesWide(other.tilesWide), tilesHigh(other.tilesHigh),
		  tileWidth(other.tileWidth), tileHeight(other.tileHeight),
		  orientation(other.orientation), isTrigger(other.isTrigger), layer(other.layer), mask(other.mask),
		  mesh(std::move(other.mesh)), meshYSorted(other.meshYSorted), runtimeBody(std::move(other.runtimeBody)), rebuildState(std::move(other.rebuildState)),
		  animation(std::move(other.animation)), animationTime(other.animationTime), m_PathfindingGrid(std::move(other.m_PathfindingGrid))
	{
	}

	TilemapComponent& operator=(TilemapComponent&& other) noexcept
	{
		if (this == &other)
			return *this;

		tileset = std::move(other.tileset);
		tint = other.tint;
		visible = other.visible;
		ySort = other.ySort;
		tiles = std::move(other.tiles);
		tilesWide = other.tilesWide;
		tilesHigh = other.tilesHigh;
		tileWidth = other.tileWidth;
		tileHeight = other.tileHeight;
		orientation = other.orientation;
		isTrigger = other.isTrigger;
		layer = other.layer;
		mask = other.mask;
		mesh = std::move(other.mesh);
		meshYSorted = other.meshYSorted;
		runtimeBody = std::move(other.runtimeBody);
		rebuildState = std::move(other.rebuildState);
		animation = std::move(other.animation);
		animationTime = other.animationTime;
		m_PathfindingGrid = std::move(other.m_PathfindingGrid);

		return *this;
	}

	TilemapComponent(Orientation orientation, uint32_t tilesWide, uint32_t tilesHigh)
		:tiles(tilesHigh), tilesWide(tilesWide), tilesHigh(tilesHigh),
		orientation(orientation)
	{
		for (auto& row : tiles)
		{
			row.resize(tilesWide);
		}
	}

	void Rebuild();
	void UpdateRebuild();
	// Moves the clock on and shows each animated tile's frame, rewriting only the tiles whose frame changed;
	// returns how many quads it rewrote
	size_t Animate(float deltaTime);

	// Built on first use from the tileset's collision shapes, with regions labelled; cleared whenever the tiles change
	const Astar::AstarGrid& GetPathfindingGrid();
	// The same grid, shared; it's freed, so weak pointers to it expire, when the tiles change
	Ref<const Astar::AstarGrid> SharePathfindingGrid();

	// A cell is 1 unit wide and TileHeight / TileWidth high: a rectangle, a diamond or a flat-top hex
	Vector2f GetCellSize() const;

	// A local-space point's column and row, unrounded on orthogonal and isometric maps, the hex containing it on hex maps
	Vector2f LocalToGrid(Vector2f local) const;

	// Tile containing a point in the tilemap's local space, set even off the map; false if off the map or the layout has no cells
	bool LocalToCell(Vector2f local, Astar::GridCoord& cell) const;

	// A point in grid space (columns across, rows down, cells 1 apart) in local space, on orthogonal and isometric maps
	static Vector2f GridToLocal(Orientation orientation, float cellHeight, Vector2f grid);

	// Centre of a tile's ground (its cell, not the whole image) in local space
	Vector2f CellToLocal(Astar::GridCoord cell) const;

	// A cell's corners on TileOutlines' lattice, anticlockwise
	TileOutlines::Cell GetCellLattice(Astar::GridCoord cell) const;
	Vector2f LatticeToLocal(const TileOutlines::Point& point) const;
	// A cell's corners in local space, anticlockwise
	std::vector<Vector2f> GetCellOutline(Astar::GridCoord cell) const;
	// The cells sharing an edge with one: 4, or 6 on hex maps, in or out of the map
	std::vector<Astar::GridCoord> GetCellNeighbours(Astar::GridCoord cell) const;

	// A tile image's size in local space: its pixels / TileWidth, width and height swapped by a diagonal flip
	Vector2f GetTileImageSize(uint32_t flips = 0) const;
	// Bottom-left of a cell's bounds, where its tile image's bottom-left is drawn; larger images overhang up and right
	Vector2f GetTileImageOrigin(Astar::GridCoord cell) const;
	// A point in a cell's tile image (0 to 1 across, y down from its top left), shown with the flips, in local space
	Vector2f TileImageToLocal(Astar::GridCoord cell, Vector2f point, uint32_t flips = 0) const;

	// The tile index + 1 in a cell value, 0 for none
	static uint32_t TileOf(uint32_t cell) { return cell & ~s_FlipBits; }
	static uint32_t FlipsOf(uint32_t cell) { return cell & s_FlipBits; }
	// The flips as letters: "h", "v" and "d", in that order
	static std::string FlipsToText(uint32_t flips);
	// Letters h, v and d in any order; false for any other character
	static bool FlipsFromText(std::string_view text, uint32_t& flips);
	// A cell value as saved: the number, then its flips' letters, e.g. "12hv"
	static std::string CellToText(uint32_t cell);
	// False if it isn't a number followed by flip letters
	static bool CellFromText(std::string_view text, uint32_t& cell);
	// Where a point in a tile image (0 to 1 across, y down) is shown once flipped, and back
	static Vector2f FlipImagePoint(Vector2f point, uint32_t flips);
	static Vector2f UnflipImagePoint(Vector2f point, uint32_t flips);
	// The flips after turning the shown tile 90 degrees, as Tiled's Z and Shift+Z do
	static uint32_t RotateFlips(uint32_t flips, bool clockwise);

	bool SupportsPathfinding() const { return orientation != Orientation::staggered; }
	// Call after changing the tiles, so pathfinding and collision are made again from them
	void TilesChanged() { m_PathfindingGrid.reset(); collisionChanged = true; }

	static void Describe(Reflection::Builder<TilemapComponent>& c);

private:
	Ref<Astar::AstarGrid> m_PathfindingGrid;
};
