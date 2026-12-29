#include "Pathfinding.h"

#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneGraph.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Logging/Logger.h"
#include "AI/Astar.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

namespace Pathfinding
{
namespace
{
	// 2D affine map between world space and the tilemap's local space
	struct TilemapSpace
	{
		Matrix4x4 matrix;
		Vector2f origin;
		Vector2f axisX;
		Vector2f axisY;
		float determinant;

		explicit TilemapSpace(Entity entity)
		{
			SceneGraph::UpdateWorldTransform(entity.GetScene()->GetRegistry(), entity.GetHandle());
			matrix = entity.GetComponent<TransformComponent>().GetWorldMatrix();
			Vector3f o = matrix * Vector3f(0.0f, 0.0f, 0.0f);
			origin = Vector2f(o.x, o.y);
			axisX = Vector2f(matrix * Vector3f(1.0f, 0.0f, 0.0f)) - origin;
			axisY = Vector2f(matrix * Vector3f(0.0f, 1.0f, 0.0f)) - origin;
			determinant = axisX.x * axisY.y - axisY.x * axisX.y;
		}

		bool IsValid() const { return std::abs(determinant) > 1e-6f; }

		Vector2f WorldToLocal(Vector2f world) const
		{
			Vector2f d = world - origin;
			return Vector2f((d.x * axisY.y - axisY.x * d.y) / determinant, (axisX.x * d.y - d.x * axisX.y) / determinant);
		}

		Vector2f LocalToWorld(Vector2f local) const
		{
			return origin + axisX * local.x + axisY * local.y;
		}
	};

	// Area between neighbouring cell centres in local space
	float CellArea(const TilemapComponent& tilemap)
	{
		const float cellHeight = tilemap.GetCellSize().y;
		switch (tilemap.orientation)
		{
		case TilemapComponent::Orientation::isometric:
			return 0.5f * cellHeight;
		case TilemapComponent::Orientation::hexagonal:
			return 0.75f * cellHeight;
		default:
			return cellHeight;
		}
	}

	struct CachedMap
	{
		entt::entity handle;
		Matrix4x4 world;
		// Expires when the map's tiles change
		std::weak_ptr<const Astar::AstarGrid> grid;
	};

	struct CacheEntry
	{
		const Scene* scene = nullptr;
		std::vector<CachedMap> maps;
		Ref<const CombinedGrid> combined;
		uint64_t lastUse = 0;
		bool warnedStaggered = false;
		bool warnedFiner = false;
	};

	static constexpr size_t s_MaxCachedLists = 4;
	// Over this the combined grid isn't built: about 80 MB
	static constexpr size_t s_MaxCells = 16u * 1024u * 1024u;

	static uint64_t s_UseCount = 0;

	// Never destroyed, so scenes destroyed at exit can still clear it
	std::vector<CacheEntry>& Cache()
	{
		static std::vector<CacheEntry>* s_Cache = new std::vector<CacheEntry>();
		return *s_Cache;
	}

	struct ListedMap
	{
		Entity entity;
		TilemapComponent* tilemap;
		TilemapSpace space;
	};

	// The listed tilemaps, or false after logging why the list can't be pathfound
	bool ReadMaps(const char* function, const std::vector<Entity>& entities, std::vector<ListedMap>& maps)
	{
		if (entities.empty())
		{
			CLIENT_ERROR("{0}: no tilemap entities", function);
			return false;
		}

		const Scene* scene = nullptr;
		for (Entity entity : entities)
		{
			if (!entity.IsSceneValid() || (scene && entity.GetScene() != scene))
			{
				CLIENT_ERROR("{0}: invalid tilemap entity", function);
				return false;
			}
			scene = entity.GetScene();

			TilemapComponent* tilemap = entity.TryGetComponent<TilemapComponent>();
			if (!tilemap)
			{
				CLIENT_ERROR("{0}: entity has no TilemapComponent", function);
				return false;
			}
			maps.push_back({ entity, tilemap, TilemapSpace(entity) });
		}

		if (!maps.front().tilemap->SupportsPathfinding())
		{
			CLIENT_ERROR("{0}: staggered tilemaps are not supported", function);
			return false;
		}
		return maps.front().space.IsValid();
	}

	bool IsCurrent(const CacheEntry& entry, const std::vector<ListedMap>& maps)
	{
		for (size_t i = 0; i < maps.size(); ++i)
		{
			const CachedMap& cached = entry.maps[i];
			if (cached.grid.expired() || std::memcmp(cached.world.m16, maps[i].space.matrix.m16, sizeof(cached.world.m16)) != 0)
				return false;
		}
		return true;
	}

	Ref<const CombinedGrid> Build(CacheEntry& entry, const std::vector<ListedMap>& maps)
	{
		const ListedMap& first = maps.front();
		const float firstArea = CellArea(*first.tilemap) * std::abs(first.space.determinant);

		// The maps used, with their own grids
		std::vector<const ListedMap*> used;
		std::vector<Ref<const Astar::AstarGrid>> grids;
		entry.maps.clear();
		for (const ListedMap& map : maps)
		{
			Ref<const Astar::AstarGrid> grid = map.tilemap->SharePathfindingGrid();
			entry.maps.push_back({ map.entity.GetHandle(), map.space.matrix, grid });

			if (!map.tilemap->SupportsPathfinding())
			{
				if (!entry.warnedStaggered)
					CLIENT_WARN("Pathfinding.FindPath: staggered tilemaps are not supported, so one is left out");
				entry.warnedStaggered = true;
				continue;
			}
			if (!map.space.IsValid() || map.tilemap->tilesWide == 0 || map.tilemap->tilesHigh == 0)
				continue;

			if (CellArea(*map.tilemap) * std::abs(map.space.determinant) < firstArea * 0.99f)
			{
				if (!entry.warnedFiner)
					CLIENT_WARN("Pathfinding.FindPath: a tilemap has smaller cells than the first, so its small obstacles can be missed; put the finest map first");
				entry.warnedFiner = true;
			}
			used.push_back(&map);
			grids.push_back(grid);
		}

		// The corner cells' corners of every map, in the first map's grid space
		float minX = std::numeric_limits<float>::max(), minY = minX;
		float maxX = std::numeric_limits<float>::lowest(), maxY = maxX;
		for (const ListedMap* map : used)
		{
			const int lastColumn = (int)map->tilemap->tilesWide - 1;
			const int lastRow = (int)map->tilemap->tilesHigh - 1;
			for (Astar::GridCoord corner : { Astar::GridCoord(0, 0), Astar::GridCoord(lastColumn, 0), Astar::GridCoord(0, lastRow), Astar::GridCoord(lastColumn, lastRow) })
			{
				for (Vector2f point : map->tilemap->GetCellOutline(corner))
				{
					const Vector2f grid = first.tilemap->LocalToGrid(first.space.WorldToLocal(map->space.LocalToWorld(point)));
					minX = std::min(minX, grid.x);
					minY = std::min(minY, grid.y);
					maxX = std::max(maxX, grid.x);
					maxY = std::max(maxY, grid.y);
				}
			}
		}
		if (used.empty() || !std::isfinite(minX) || !std::isfinite(minY) || !std::isfinite(maxX) || !std::isfinite(maxY))
			return nullptr;

		// A cell of margin each side
		Astar::GridCoord origin((int)std::floor(minX) - 1, (int)std::floor(minY) - 1);
		const int lastX = (int)std::floor(maxX) + 1;
		const int lastY = (int)std::floor(maxY) + 1;
		const bool hex = first.tilemap->orientation == TilemapComponent::Orientation::hexagonal;
		// Hex neighbours depend on the column's parity, so it's kept
		if (hex && (origin.x & 1))
			origin.x--;

		const int width = lastX - origin.x + 1;
		const int height = lastY - origin.y + 1;
		if ((size_t)width * (size_t)height > s_MaxCells)
		{
			CLIENT_ERROR("Pathfinding.FindPath: the tilemaps cover {0} x {1} of the first map's cells, too many to search", width, height);
			return nullptr;
		}

		Ref<CombinedGrid> combined = CreateRef<CombinedGrid>(CombinedGrid{ Astar::AstarGrid(width, height), origin });
		if (hex)
			combined->grid.topology = Astar::Topology::Hex;

		for (int y = 0; y < height; ++y)
		{
			for (int x = 0; x < width; ++x)
			{
				const Vector2f world = first.space.LocalToWorld(first.tilemap->CellToLocal(Astar::GridCoord(x, y) + origin));
				bool inside = false;
				bool blocked = false;
				for (size_t i = 0; i < used.size() && !blocked; ++i)
				{
					Astar::GridCoord cell;
					if (used[i]->tilemap->LocalToCell(used[i]->space.WorldToLocal(world), cell))
					{
						inside = true;
						blocked = grids[i]->DetectCollision(cell);
					}
				}
				if (blocked || !inside)
					combined->grid.collisions[combined->grid.Index({ x, y })] = 1;
			}
		}

		combined->grid.LabelRegions();
		return combined;
	}

	Ref<const CombinedGrid> CombinedGridOf(const std::vector<ListedMap>& maps)
	{
		Entity firstEntity = maps.front().entity;
		const Scene* scene = firstEntity.GetScene();
		std::vector<CacheEntry>& cache = Cache();
		CacheEntry* entry = nullptr;
		for (CacheEntry& candidate : cache)
		{
			if (candidate.scene != scene || candidate.maps.size() != maps.size())
				continue;
			if (std::equal(maps.begin(), maps.end(), candidate.maps.begin(),
				[](const ListedMap& map, const CachedMap& cached) { return map.entity.GetHandle() == cached.handle; }))
			{
				entry = &candidate;
				break;
			}
		}

		if (!entry)
		{
			if (cache.size() >= s_MaxCachedLists)
				cache.erase(std::min_element(cache.begin(), cache.end(),
					[](const CacheEntry& a, const CacheEntry& b) { return a.lastUse < b.lastUse; }));
			entry = &cache.emplace_back();
			entry->scene = scene;
		}

		entry->lastUse = ++s_UseCount;
		if (!entry->combined || !IsCurrent(*entry, maps))
			entry->combined = Build(*entry, maps);
		return entry->combined;
	}
}

std::vector<Vector2f> FindPath(Vector2f start, Vector2f goal, Entity tilemapEntity, bool diagonalMovement)
{
	std::vector<Vector2f> path;

	if (!tilemapEntity.IsSceneValid())
	{
		CLIENT_ERROR("Pathfinding.FindPath: invalid tilemap entity");
		return path;
	}

	TilemapComponent* tilemap = tilemapEntity.TryGetComponent<TilemapComponent>();
	if (!tilemap)
	{
		CLIENT_ERROR("Pathfinding.FindPath: entity has no TilemapComponent");
		return path;
	}

	if (!tilemap->SupportsPathfinding())
	{
		CLIENT_ERROR("Pathfinding.FindPath: staggered tilemaps are not supported");
		return path;
	}

	TilemapSpace space(tilemapEntity);
	if (!space.IsValid())
		return path;

	Astar::GridCoord startCell, goalCell;
	if (!tilemap->LocalToCell(space.WorldToLocal(start), startCell) || !tilemap->LocalToCell(space.WorldToLocal(goal), goalCell))
		return path;

	std::vector<Astar::GridCoord> cells = Astar::FindPath(tilemap->GetPathfindingGrid(), startCell, goalCell, diagonalMovement);
	path.reserve(cells.size());
	for (const Astar::GridCoord& cell : cells)
		path.push_back(space.LocalToWorld(tilemap->CellToLocal(cell)));

	return path;
}

std::vector<Vector2f> FindPath(Vector2f start, Vector2f goal, const std::vector<Entity>& tilemapEntities, bool diagonalMovement)
{
	if (tilemapEntities.size() == 1)
		return FindPath(start, goal, tilemapEntities.front(), diagonalMovement);

	std::vector<Vector2f> path;
	std::vector<ListedMap> maps;
	if (!ReadMaps("Pathfinding.FindPath", tilemapEntities, maps))
		return path;

	Ref<const CombinedGrid> combined = CombinedGridOf(maps);
	if (!combined)
		return path;

	// Out of the grid or on no map counts as blocked, so gives no path
	const ListedMap& first = maps.front();
	auto toCell = [&](Vector2f world)
	{
		const Vector2f grid = first.tilemap->LocalToGrid(first.space.WorldToLocal(world));
		return Astar::GridCoord((int)std::floor(grid.x), (int)std::floor(grid.y)) - combined->origin;
	};

	std::vector<Astar::GridCoord> cells = Astar::FindPath(combined->grid, toCell(start), toCell(goal), diagonalMovement);
	path.reserve(cells.size());
	for (const Astar::GridCoord& cell : cells)
		path.push_back(first.space.LocalToWorld(first.tilemap->CellToLocal(cell + combined->origin)));

	return path;
}

Ref<const CombinedGrid> GetCombinedGrid(const std::vector<Entity>& tilemapEntities)
{
	std::vector<ListedMap> maps;
	if (!ReadMaps("Pathfinding.GetCombinedGrid", tilemapEntities, maps))
		return nullptr;
	return CombinedGridOf(maps);
}

void ClearCache(const Scene* scene)
{
	std::vector<CacheEntry>& cache = Cache();
	cache.erase(std::remove_if(cache.begin(), cache.end(), [scene](const CacheEntry& entry) { return entry.scene == scene; }), cache.end());
}

Vector2f GetTileCentre(Entity tilemapEntity, int column, int row)
{
	if (!tilemapEntity.IsSceneValid())
	{
		CLIENT_ERROR("Pathfinding.GetTileCentre: invalid tilemap entity");
		return Vector2f();
	}

	TilemapComponent* tilemap = tilemapEntity.TryGetComponent<TilemapComponent>();
	if (!tilemap || !tilemap->SupportsPathfinding())
	{
		CLIENT_ERROR("Pathfinding.GetTileCentre: entity has no orthogonal, isometric or hexagonal TilemapComponent");
		return Vector2f();
	}

	TilemapSpace space(tilemapEntity);
	return space.LocalToWorld(tilemap->CellToLocal(Astar::GridCoord(column, row)));
}
}
