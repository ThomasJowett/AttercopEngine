#pragma once

#include "Core/Colour.h"
#include "Renderer/Mesh.h"
#include "AI/Astar.h"
#include "Physics/CollisionLayers.h"
#include "Physics/PhysicsHandle.h"
#include "Physics/TileOutlines.h"

#include <mutex>
#include <vector>
#include <cstdint>
#include <utility>
#include "Reflection/ReflectionFwd.h"
#include "Core/core.h"
#include "math/Vector2f.h"

class Texture2D;
class Tileset;

struct RebuildResult
{
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
	Ref<Texture2D> texture;
	Colour tint;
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

	Ref<Tileset> tileset;
	Colour tint{ 1.0f, 1.0f,1.0f,1.0f };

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

	// The body in the scene's physics world, while the scene runs with collision
	OwnedPhysicsHandle<PhysicsBodyHandle> runtimeBody;
	// The tiles changed since the body was made, so it's rebuilt before the next physics step
	bool collisionChanged = false;
	// The tiles changed from Lua, so the mesh is rebuilt when the scene is next drawn
	bool meshChanged = false;

	Ref<RebuildState> rebuildState;

	TilemapComponent() = default;
	TilemapComponent(const TilemapComponent& other)
		: tileset(other.tileset), tint(other.tint), tiles(other.tiles),
		  tilesWide(other.tilesWide), tilesHigh(other.tilesHigh),
		  tileWidth(other.tileWidth), tileHeight(other.tileHeight),
		  orientation(other.orientation), isTrigger(other.isTrigger), layer(other.layer), mask(other.mask),
		  mesh(other.mesh), rebuildState(nullptr), m_PathfindingGrid(nullptr)
	{
	}

	TilemapComponent& operator=(const TilemapComponent& other)
	{
		if (this == &other)
			return *this;

		tileset = other.tileset;
		tint = other.tint;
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
		runtimeBody = PhysicsBodyHandle();
		rebuildState = nullptr;
		m_PathfindingGrid = nullptr;

		return *this;
	}

	// A move keeps rebuildState, which a copy nulls, so a moved tilemap still picks up its background rebuild
	TilemapComponent(TilemapComponent&& other) noexcept
		: tileset(std::move(other.tileset)), tint(other.tint), tiles(std::move(other.tiles)),
		  tilesWide(other.tilesWide), tilesHigh(other.tilesHigh),
		  tileWidth(other.tileWidth), tileHeight(other.tileHeight),
		  orientation(other.orientation), isTrigger(other.isTrigger), layer(other.layer), mask(other.mask),
		  mesh(std::move(other.mesh)), runtimeBody(std::move(other.runtimeBody)), rebuildState(std::move(other.rebuildState)),
		  m_PathfindingGrid(std::move(other.m_PathfindingGrid))
	{
	}

	TilemapComponent& operator=(TilemapComponent&& other) noexcept
	{
		if (this == &other)
			return *this;

		tileset = std::move(other.tileset);
		tint = other.tint;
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
		runtimeBody = std::move(other.runtimeBody);
		rebuildState = std::move(other.rebuildState);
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

	// Built on first use from the tileset's collision shapes, with regions labelled; cleared whenever the tiles change
	const Astar::AstarGrid& GetPathfindingGrid();

	// A cell is 1 unit wide and TileHeight / TileWidth high: a rectangle, a diamond or a flat-top hex
	Vector2f GetCellSize() const;

	// Tile containing a point in the tilemap's local space, set even off the map; false if off the map or the layout has no cells
	bool LocalToCell(Vector2f local, Astar::GridCoord& cell) const;

	// Centre of a tile's ground (its cell, not the whole image) in local space
	Vector2f CellToLocal(Astar::GridCoord cell) const;

	// A cell's corners on TileOutlines' lattice, anticlockwise
	TileOutlines::Cell GetCellLattice(Astar::GridCoord cell) const;
	Vector2f LatticeToLocal(const TileOutlines::Point& point) const;
	// A cell's corners in local space, anticlockwise
	std::vector<Vector2f> GetCellOutline(Astar::GridCoord cell) const;

	// A tile image's size in local space: its pixels / TileWidth
	Vector2f GetTileImageSize() const;
	// Bottom-left of a cell's bounds, where its tile image's bottom-left is drawn; larger images overhang up and right
	Vector2f GetTileImageOrigin(Astar::GridCoord cell) const;
	// A point in a cell's tile image (0 to 1 across, y down from its top left) in local space
	Vector2f TileImageToLocal(Astar::GridCoord cell, Vector2f point) const;

	bool SupportsPathfinding() const { return orientation != Orientation::staggered; }
	// Call after changing the tiles, so pathfinding and collision are made again from them
	void TilesChanged() { m_PathfindingGrid.reset(); collisionChanged = true; }

	static void Describe(Reflection::Builder<TilemapComponent>& c);

private:
	Ref<Astar::AstarGrid> m_PathfindingGrid;
};
