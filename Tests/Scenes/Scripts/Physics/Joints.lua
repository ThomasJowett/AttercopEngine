-- A pendulum pinned to the world by a revolute joint swings on its pin, a motor turns at the speed set in the scene
-- and then at the one this script sets, and springy welds anchored where planks meet keep a chain joined.

local step = 0
local lowest = 0
local widestGap = 0
local furthest = 0

local function Find(name)
	return CurrentScene:FindEntity(name)
end

local function Near(actual, expected, tolerance, message)
	Test.Expect(math.abs(actual - expected) <= tolerance, message .. " (expected " .. expected .. ", got " .. actual .. ")")
end

-- The plank's left (-1) or right (1) end
local function PlankEnd(index, side)
	local transform = Find("Plank " .. index):GetTransformComponent()
	local angle = transform.Rotation.z
	return transform.Position.x + math.cos(angle) * 0.5 * side, transform.Position.y + math.sin(angle) * 0.5 * side
end

function OnFixedUpdate()
	step = step + 1

	local bob = Find("Pendulum"):GetTransformComponent().Position
	lowest = math.min(lowest, bob.y)
	furthest = math.max(furthest, math.abs(math.sqrt(bob.x * bob.x + bob.y * bob.y) - 3))

	for i = 1, 5 do
		local ax, ay = PlankEnd(i - 1, 1)
		local bx, by = PlankEnd(i, -1)
		widestGap = math.max(widestGap, math.sqrt((ax - bx) ^ 2 + (ay - by) ^ 2))
	end

	local motor = Find("Motor"):GetRevoluteJoint2DComponent()
	if step == 60 then
		Near(motor:GetJointSpeed(), math.pi / 2, 0.01, "the motor turns at the scene's 90 degrees a second")
		motor.MotorSpeed = -math.pi
	elseif step == 120 then
		Near(motor:GetJointSpeed(), -math.pi, 0.01, "the motor turns at the speed the script set")
		Test.Expect(lowest < -2.9, "the pendulum swings down (lowest " .. lowest .. ")")
		Test.Expect(furthest < 0.05, "the pendulum stays on its pin's circle (off by " .. furthest .. ")")
		Test.Expect(widestGap < 0.01, "the welded planks stay joined (widest gap " .. widestGap .. ")")
		Test.Pass("Joints: a pendulum, a motor and a welded chain")
	end
end
