-- A box pushed along a tile floor stays level over the seams between tiles, a box jumps up through a one-way
-- platform and lands on it, a box resting on that platform stays on it, and a tile set from Lua catches a box.

local step = 0
local sliderBump = 0
local sliderRest = 0
local sliderStart = 0
local sliderTilt = 0
local resterLowest = math.huge
local jumperHighest = -math.huge

local function Find(name)
	return CurrentScene:FindEntity(name)
end

local function Position(name)
	return Find(name):GetTransformComponent().Position
end

local function Near(actual, expected, tolerance, message)
	Test.Expect(math.abs(actual - expected) <= tolerance, message .. " (expected " .. expected .. ", got " .. actual .. ")")
end

function OnFixedUpdate()
	step = step + 1

	if step == 1 then
		-- Fills the gap under the falling box, before the next step
		Find("Bridge"):GetTilemapComponent():SetTile(1, 0, 2)
	end

	-- Settles first, then is pushed across the seams
	local slider = Find("Slider"):GetRigidBody2DComponent()
	if step == 30 then
		sliderRest = Position("Slider").y
		sliderStart = Position("Slider").x
	elseif step > 30 and step <= 150 then
		local velocity = slider:GetLinearVelocity()
		slider:SetLinearVelocity(Vec2.new(3, velocity.y))
		local transform = Find("Slider"):GetTransformComponent()
		sliderBump = math.max(sliderBump, math.abs(transform.Position.y - sliderRest))
		sliderTilt = math.max(sliderTilt, math.abs(transform.Rotation.z))
	end

	if step == 30 then
		Find("Jumper"):GetRigidBody2DComponent():SetLinearVelocity(Vec2.new(0, 10))
	end
	jumperHighest = math.max(jumperHighest, Position("Jumper").y)
	resterLowest = math.min(resterLowest, Position("Rester").y)

	if step == 180 then
		Test.Expect(Position("Slider").x - sliderStart > 3, "the slider was pushed across at least three seams (moved " .. Position("Slider").x - sliderStart .. ")")
		Test.Expect(sliderBump < 0.001, "the slider stays on the floor over the seams (off by " .. sliderBump .. ")")
		Test.Expect(sliderTilt < 0.01, "the slider doesn't trip on the seams (tilted " .. sliderTilt .. ")")
		Test.Expect(jumperHighest > 5, "the jumper went up through the platform (highest " .. jumperHighest .. ")")
		Near(Position("Jumper").y, 4.5, 0.02, "the jumper landed on the platform")
		Near(resterLowest, 4.5, 0.02, "the box resting on the platform never sank into it")
		Near(Position("Faller").y, 3.25, 0.02, "the tile set from Lua caught the falling box")
		Test.Pass("Tilemap collision: seams, one-way platforms and SetTile")
	end
end
