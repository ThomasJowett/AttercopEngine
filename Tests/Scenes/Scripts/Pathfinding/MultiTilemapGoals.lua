-- Pathfinding across several tilemaps: a decoration map's walls, a chunk joined at a seam, a hidden town, a trigger
-- map, a rotated wall and an island past a gap; then a tile opened and a map moved while the scene runs.
require("Scripts/Pathfinding/PathfindingTestCommon")

local function Find(name)
	return CurrentScene:FindEntity(name)
end

local test

function OnCreate()
	local ground, east, decoration, town = Find("Ground"), Find("East"), Find("Decoration"), Find("Town")
	local maps = { ground, east, decoration, town, Find("Trigger"), Find("Rotated"), Find("Island") }

	local goals = {
		{ name = "past the decoration wall", column = 7, row = 1, reachable = true },
		{ name = "inside the decoration pen", column = 9, row = 2, reachable = false },
		{ name = "across the seam and through the trigger map", map = east, column = 5, row = 1, reachable = true },
		{ name = "inside the hidden town", map = east, column = 6, row = 5, reachable = false },
		{ name = "beyond the rotated wall", map = east, column = 10, row = 6, reachable = true },
		{ name = "on the island past the gap", map = Find("Island"), column = 1, row = 1, reachable = false },
		{ name = "into the pen once its door is open", column = 9, row = 2, reachable = true,
			before = function() decoration:GetTilemapComponent():SetTile(9, 3, 0) end },
		{ name = "inside the town once it has moved away", map = east, column = 6, row = 5, reachable = true, walk = false,
			before = function() town:GetTransformComponent().Position = Vec3.new(30, 30, 0) end },
		{ name = "back to the start", column = 1, row = 1, reachable = true },
	}

	test = CreatePathfindingTest(maps, CurrentEntity, goals)
end

function OnUpdate(deltaTime)
	test:Update()
end

function OnDebugRender()
	test:DrawPath()
end
