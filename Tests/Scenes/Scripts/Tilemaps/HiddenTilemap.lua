-- A tilemap with Visible off, built from flipped tiles, still catches a falling box and blocks a path through its wall.

local step = 0

local function Find(name)
	return CurrentScene:FindEntity(name)
end

local function Near(a, b)
	return math.abs(a.x - b.x) < 0.01 and math.abs(a.y - b.y) < 0.01
end

function OnFixedUpdate()
	step = step + 1
	if step ~= 120 then
		return
	end

	local level = Find("Level")
	Test.Expect(not level:GetTilemapComponent().Visible, "the level is hidden")

	local box = Find("Box"):GetTransformComponent().Position
	Test.Expect(math.abs(box.y - (-1.0)) < 0.02, "the hidden floor caught the box (at " .. box.y .. ", expected -1)")

	-- The wall in column 4 only has a gap in row 1
	local path = Pathfinding.FindPath(Pathfinding.GetTileCentre(level, 2, 3), Pathfinding.GetTileCentre(level, 6, 3), level)
	Test.Expect(#path > 0, "a path goes round the hidden wall")
	local throughGap = false
	for _, point in ipairs(path) do
		Test.Expect(not Near(point, Pathfinding.GetTileCentre(level, 4, 2)) and not Near(point, Pathfinding.GetTileCentre(level, 4, 3)),
			"the path doesn't go through the hidden wall")
		throughGap = throughGap or Near(point, Pathfinding.GetTileCentre(level, 4, 1))
	end
	Test.Expect(throughGap, "the path goes through the gap at the top of the wall")

	local boxed = Pathfinding.FindPath(Pathfinding.GetTileCentre(level, 2, 3), Pathfinding.GetTileCentre(level, 8, 3), level)
	Test.Expect(#boxed == 0, "there's no path into the walled-off corner")

	Test.Pass("Hidden tilemap: it collides and blocks paths without being drawn")
end
