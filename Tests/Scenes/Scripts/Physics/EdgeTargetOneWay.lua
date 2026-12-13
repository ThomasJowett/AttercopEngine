-- A ball rolls down an edge line into its valley, boxes kicked inside an edge loop stay in it, a target joint
-- drags a box round a circle and holds another still, and a box jumps up through two one-way platforms.

local step = 0
local penEscape = 0
local followerLag = 0
local heldMoved = 0
local sitterLowest = math.huge
local hopperFirst = nil

local function Find(name)
	return CurrentScene:FindEntity(name)
end

local function Position(name)
	return Find(name):GetTransformComponent().Position
end

local function Near(actual, expected, tolerance, message)
	Test.Expect(math.abs(actual - expected) <= tolerance, message .. " (expected " .. expected .. ", got " .. actual .. ")")
end

-- One lap every 240 steps, round a circle that starts where the follower does
local function FollowerTarget()
	local angle = step * 2 * math.pi / 240
	return Vec2.new(-6 + 2.5 * math.sin(angle), 3.5 + 2.5 * math.cos(angle))
end

function OnFixedUpdate()
	step = step + 1

	local target = FollowerTarget()
	Find("Follower"):GetTargetJoint2DComponent().Target = target
	if step > 60 then
		local follower = Position("Follower")
		followerLag = math.max(followerLag, math.sqrt((follower.x - target.x) ^ 2 + (follower.y - target.y) ^ 2))
	end

	local held = Position("Held")
	heldMoved = math.max(heldMoved, math.sqrt((held.x - 3) ^ 2 + (held.y - 5) ^ 2))

	-- Kicked up and sideways every 120 steps; the diamond is 4 from its centre to each corner
	for i = 0, 2 do
		local name = "Penned " .. i
		if step % 120 == 0 then
			Find(name):GetRigidBody2DComponent():SetLinearVelocity(Vec2.new((i - 1) * 6, 12))
		end
		local p = Position(name)
		penEscape = math.max(penEscape, math.abs(p.x - 1) + math.abs(p.y + 5))
	end

	local hopper = Find("Hopper"):GetRigidBody2DComponent()
	if step == 90 or step == 400 then
		hopper:SetLinearVelocity(Vec2.new(0, 10))
	elseif step == 390 then
		hopperFirst = Position("Hopper").y
	end
	sitterLowest = math.min(sitterLowest, Position("Sitter").y)

	if step == 720 then
		local ball = Position("Ball")
		Test.Expect(ball.x > -16 and ball.x < -12 and ball.y < -7, "the ball rolled down the edge line into its valley (at " .. ball.x .. ", " .. ball.y .. ")")
		Test.Expect(penEscape < 4, "the kicked boxes stayed inside the edge loop (furthest " .. penEscape .. " of 4)")
		Test.Expect(followerLag < 0.6, "the target joint dragged its box round the circle (lagged up to " .. followerLag .. ")")
		Test.Expect(heldMoved < 0.05, "the other target joint held its box still (moved " .. heldMoved .. ")")
		Near(hopperFirst, -3.5, 0.03, "the hopper jumped up through the floor of the low platform and landed on it")
		Near(Position("Hopper").y, 0.5, 0.03, "the hopper jumped up through the high platform and landed on it")
		Near(sitterLowest, 0.5, 0.03, "the box sitting on the high platform never sank into it")
		Test.Pass("Edge colliders, target joints and one-way tiles")
	end
end
