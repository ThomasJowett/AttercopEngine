#include "LuaBindings.h"

#include "Logging/Instrumentor.h"
#include "LuaManager.h"
#include "Logging/Logger.h"
#include "AI/Pathfinding.h"
#include "Scene/Entity.h"
#include "math/Vector2f.h"
#include "sol/sol.hpp"

#include <cstddef>
#include <vector>

namespace Lua
{
void BindPathfinding(sol::state& state)
{
	PROFILE_FUNCTION();

	sol::table pathfinding = state.create_table("Pathfinding");
	LuaManager::AddIdentifier("Pathfinding", "A* pathfinding");

	SetFunction(pathfinding, "Pathfinding", "FindPath",
		"FindPath(start, goal, tilemaps, [allowDiagonal = true]) - array of Vector2f tile centres from start to goal around the colliding tiles of an orthogonal, isometric or hexagonal tilemap entity, or a table of them: "
		"the path follows the first map's cells, the tiles of every map block, and cells on no map are blocked (allowDiagonal is ignored on hex maps), empty if there is no path",
		[](Vector2f start, Vector2f goal, sol::object tilemaps, sol::optional<bool> allowDiagonal)
		{
			const bool diagonal = allowDiagonal.value_or(true);
			if (tilemaps.is<Entity>())
				return sol::as_table(Pathfinding::FindPath(start, goal, tilemaps.as<Entity>(), diagonal));

			std::vector<Entity> entities;
			if (tilemaps.is<sol::table>())
			{
				const sol::table table = tilemaps.as<sol::table>();
				for (size_t i = 1; i <= table.size(); ++i)
				{
					const sol::object entry = table[i];
					if (!entry.is<Entity>())
					{
						CLIENT_ERROR("Pathfinding.FindPath: tilemaps[{0}] is not an entity", i);
						return sol::as_table(std::vector<Vector2f>());
					}
					entities.push_back(entry.as<Entity>());
				}
			}
			else
			{
				CLIENT_ERROR("Pathfinding.FindPath: tilemaps must be an entity or a table of entities");
				return sol::as_table(std::vector<Vector2f>());
			}
			return sol::as_table(Pathfinding::FindPath(start, goal, entities, diagonal));
		});

	SetFunction(pathfinding, "Pathfinding", "GetTileCentre", Params{ "tilemapEntity, column, row" },
		"The world position of the centre of a tile of an orthogonal, isometric or hexagonal tilemap; columns and rows start at 0 in the top left",
		[](Entity tilemapEntity, int column, int row)
		{
			return Pathfinding::GetTileCentre(tilemapEntity, column, row);
		});
}
}
