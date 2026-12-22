-- An animated floor, whose frames have no collision, still catches a falling box with its own tile's shape,
-- and a box jumps up through an animated one-way platform and lands on it.

local step = 0
local jumperHighest = -math.huge

local function Position(name)
	return CurrentScene:FindEntity(name):GetTransformComponent().Position
end

function OnFixedUpdate()
	step = step + 1

	if step == 120 then
		local floor = CurrentScene:FindEntity("Floor"):GetTilemapComponent()
		Test.Expect(floor:GetTile(2, 0) == 1, "the cell still holds the animated tile, not a frame (got " .. floor:GetTile(2, 0) .. ")")
		local box = Position("Box")
		Test.Expect(math.abs(box.y - (-0.5)) < 0.02, "the animated floor caught the box (at " .. box.y .. ", expected -0.5)")

		-- Up through the platform from the floor
		CurrentScene:FindEntity("Jumper"):GetRigidBody2DComponent():SetLinearVelocity(Vec2.new(0, 10))
	end
	if step > 120 then
		jumperHighest = math.max(jumperHighest, Position("Jumper").y)
	end

	if step == 400 then
		Test.Expect(jumperHighest > 3, "the jumper went up through the animated one-way platform (highest " .. jumperHighest .. ")")
		local jumper = Position("Jumper")
		Test.Expect(math.abs(jumper.y - 2.5) < 0.02, "the jumper landed on the animated one-way platform (at " .. jumper.y .. ", expected 2.5)")
		Test.Pass("Animated tilemap: it collides with its tiles' own shapes, one-way included, while their frames change")
	end
end
