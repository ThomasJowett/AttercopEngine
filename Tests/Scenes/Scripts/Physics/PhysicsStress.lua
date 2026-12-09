-- A few thousand boxes over a large tilemap with collision: half start resting on it, half fall onto them.
-- Checks the physics still moves them as expected after a few seconds of steps.

local Columns = 250
local RestingLayers = 4
local FallingRows = 4
local HalfSize = 0.4
local Steps = 300

local resting = {}
local falling = {}
local steps = 0

local function SpawnBox(name, x, y, tint)
	local box = CurrentScene:CreateEntity(name)
	local transform = box:AddTransformComponent()
	transform.Position = Vec3.new(x, y, 0)
	transform.Scale = Vec3.new(2 * HalfSize, 2 * HalfSize, 1)
	box:AddSpriteComponent().Tint = tint
	box:AddRigidBody2DComponent().Type = BodyType.Dynamic
	-- Half the unit quad, scaled by the transform
	box:AddBoxCollider2DComponent().Size = Vec2.new(0.5, 0.5)
	return box
end

function OnCreate()
	for layer = 0, RestingLayers - 1 do
		for column = 0, Columns - 1 do
			table.insert(resting, SpawnBox("Resting Box", -124.5 + column, HalfSize + layer * 2 * HalfSize, Colour.new(0.3, 0.5, 1, 1)))
		end
	end
	for row = 0, FallingRows - 1 do
		for column = 0, Columns - 1 do
			table.insert(falling, SpawnBox("Falling Box", -124.5 + column, 40 + row * 5, Colour.new(1, 0.6, 0.2, 1)))
		end
	end
	Log.Info("PhysicsStress: spawned " .. #resting .. " resting and " .. #falling .. " falling boxes")
end

function OnFixedUpdate()
	steps = steps + 1
	if steps ~= Steps then
		return
	end

	local lowestFalling = math.huge
	for _, box in ipairs(falling) do
		lowestFalling = math.min(lowestFalling, box:GetTransformComponent().Position.y)
	end
	local highestResting = -math.huge
	local lowestResting = math.huge
	for _, box in ipairs(resting) do
		local y = box:GetTransformComponent().Position.y
		highestResting = math.max(highestResting, y)
		lowestResting = math.min(lowestResting, y)
	end

	Test.Expect(lowestFalling < 10, "the falling boxes fell (lowest y=" .. lowestFalling .. ")")
	Test.Expect(lowestResting > 0, "no resting box fell through the tilemap (lowest y=" .. lowestResting .. ")")
	Test.Expect(highestResting < 20, "the resting boxes stayed near the ground (highest y=" .. highestResting .. ")")
	Test.Pass("PhysicsStress: " .. steps .. " steps of " .. (#resting + #falling) .. " boxes")
end
