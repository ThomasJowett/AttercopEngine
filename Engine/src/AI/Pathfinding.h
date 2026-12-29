#pragma once

#include "AI/Astar.h"
#include "Core/core.h"
#include "math/Vector2f.h"

#include <vector>

class Entity;
class Scene;

namespace Pathfinding
{
	// World-space tile centres from start to goal across an orthogonal, isometric or hexagonal tilemap; tiles with a collision shape are blocked
	std::vector<Vector2f> FindPath(Vector2f start, Vector2f goal, Entity tilemapEntity, bool diagonalMovement = true);

	// As above across several tilemaps, on the first map's cells; a colliding tile on any map blocks, and cells on no map are blocked
	std::vector<Vector2f> FindPath(Vector2f start, Vector2f goal, const std::vector<Entity>& tilemapEntities, bool diagonalMovement = true);

	// World-space centre of the tile at the given column and row, or the origin if the entity has no usable tilemap
	Vector2f GetTileCentre(Entity tilemapEntity, int column, int row);

	// The grid searched for a list of tilemaps, on the first map's cells; its cell (0, 0) is the first map's cell origin
	struct CombinedGrid
	{
		Astar::AstarGrid grid;
		Astar::GridCoord origin;
	};

	// Built, or reused while no map has changed tiles or moved; null if the list can't be pathfound
	Ref<const CombinedGrid> GetCombinedGrid(const std::vector<Entity>& tilemapEntities);

	// Drops the combined grids of a scene's tilemaps
	void ClearCache(const Scene* scene);
}
