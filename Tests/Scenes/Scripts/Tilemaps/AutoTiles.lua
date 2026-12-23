-- Paints a lake with a grass island, a hole, a bay, a one-cell island, a diagonal touch and a path by auto tiling, then takes the screenshot
local frame = 0

function OnCreate()
	local ground = CurrentScene:FindEntity("Ground"):GetTilemapComponent()
	local path = CurrentScene:FindEntity("Path"):GetTilemapComponent()

	for y = 0, 10 do
		for x = 0, 19 do
			ground:PaintTerrain(x, y, "Ground", "Water")
		end
	end
	for y = 2, 8 do
		for x = 2, 11 do
			ground:PaintTerrain(x, y, "Ground", "Grass")
		end
	end
	-- A hole, and a bay cut into the island's edge
	ground:PaintTerrain(6, 6, "Ground", "Water")
	ground:PaintTerrain(11, 5, "Ground", "Water")
	-- A one-cell island, and two touching at a corner
	ground:PaintTerrain(15, 2, "Ground", "Grass")
	ground:PaintTerrain(15, 6, "Ground", "Grass")
	ground:PaintTerrain(16, 7, "Ground", "Grass")

	-- A path across the island that turns down, a short spur and a lone stone
	for x = 3, 9 do
		path:PaintTerrain(x, 4, "Paths", "Path")
	end
	for y = 5, 7 do
		path:PaintTerrain(9, y, "Paths", "Path")
	end
	path:PaintTerrain(5, 3, "Paths", "Path")
	path:PaintTerrain(3, 7, "Paths", "Path")

	Test.Expect(ground:GetTerrain(6, 6, "Ground") == "Water", "the hole is water")
	Test.Expect(ground:GetTerrain(4, 4, "Ground") == "Grass", "the island is grass")
	Test.Expect(path:GetTerrain(9, 7, "Paths") == "Path", "the path turns down")
	-- The bend is blob tile 80 (South and West), in the path sheet's second row, eighth column
	Test.Expect(path:GetTile(9, 4) == 2 * 16 + 7 + 1, "the bend joins left and down")
end

function OnUpdate(deltaTime)
	frame = frame + 1
	if frame == 5 then
		local name = CurrentEntity:GetName()
		Test.Screenshot(name)
		Test.Pass("screenshot " .. name)
	end
end
