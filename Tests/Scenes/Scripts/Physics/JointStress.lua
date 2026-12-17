-- A grid of rigs, each a static anchor holding one body on every kind of joint and a rope with a weight.
-- Checks the joints still hold every body near its anchor after a few seconds of steps.

local Columns = 10
local Rows = 10
local Spacing = Vec2.new(12, 14)
local HalfSize = 0.4
local RopeSegments = 10
local MaxReach = 10
local Steps = 300

local rigs = {}
local steps = 0

local function SpawnBox(name, x, y, bodyType, tint)
	local box = CurrentScene:CreateEntity(name)
	box:AddTransformComponent().Position = Vec3.new(x, y, 0)
	box:AddSpriteComponent().Tint = tint
	box:AddRigidBody2DComponent().Type = bodyType
	box:AddBoxCollider2DComponent().Size = Vec2.new(HalfSize, HalfSize)
	return box
end

local function SpawnRig(x, y)
	local anchor = SpawnBox("Anchor", x, y, BodyType.Static, Colour.new(0.6, 0.6, 0.6, 1))
	local bodies = {}
	local function Body(name, dx, dy, tint)
		local body = SpawnBox(name, x + dx, y + dy, BodyType.Dynamic, tint)
		table.insert(bodies, body)
		return body
	end

	local weld = Body("Weld", 0, -1, Colour.new(1, 0.3, 0.3, 1)):AddWeldJoint2DComponent()
	weld.Stiffness = 50
	weld.Damping = 0.5
	weld.ConnectedEntity = anchor

	-- An arm the motor swings round the anchor
	local revolute = Body("Revolute", 2, 0, Colour.new(1, 0.6, 0.2, 1)):AddRevoluteJoint2DComponent()
	revolute.Anchor = Vec2.new(-2, 0)
	revolute.EnableMotor = true
	revolute.MotorSpeed = 90
	revolute.MaxMotorTorque = 1000
	revolute.ConnectedEntity = anchor

	local prismatic = Body("Prismatic", 0, -4, Colour.new(1, 1, 0.3, 1)):AddPrismaticJoint2DComponent()
	prismatic.Axis = Vec2.new(1, 0)
	prismatic.EnableLimit = true
	prismatic.LowerTranslation = -2
	prismatic.UpperTranslation = 2
	prismatic.EnableMotor = true
	prismatic.MotorSpeed = 2
	prismatic.MaxMotorForce = 50
	prismatic.ConnectedEntity = anchor

	local wheel = Body("Wheel", 0, -6, Colour.new(0.3, 1, 0.3, 1)):AddWheelJoint2DComponent()
	wheel.Axis = Vec2.new(0, 1)
	wheel.Frequency = 4
	wheel.DampingRatio = 0.7
	wheel.EnableMotor = true
	wheel.MotorSpeed = 180
	wheel.MaxMotorTorque = 100
	wheel.ConnectedEntity = anchor

	local distance = Body("Distance", -3, 0, Colour.new(0.3, 1, 1, 1)):AddDistanceJoint2DComponent()
	distance.Length = 3
	distance.ConnectedEntity = anchor

	local target = Body("Target", -3, -3, Colour.new(0.3, 0.5, 1, 1)):AddTargetJoint2DComponent()
	target.StartAtAnchor = false
	target.Target = Vec2.new(x - 3, y - 2)

	local weight = Body("Weight", 4, -1, Colour.new(0.8, 0.5, 1, 1))
	local rope = anchor:AddRope2DComponent()
	rope.Length = 5
	rope.Segments = RopeSegments
	rope.Width = 0.1
	rope.Anchor = Vec2.new(HalfSize, 0)
	rope.ConnectedAnchor = Vec2.new(0, HalfSize)
	rope.ConnectedEntity = weight

	table.insert(rigs, { anchor = Vec2.new(x, y), bodies = bodies })
end

function OnCreate()
	for row = 0, Rows - 1 do
		for column = 0, Columns - 1 do
			SpawnRig((column - (Columns - 1) / 2) * Spacing.x, row * Spacing.y)
		end
	end
	Log.Info("JointStress: spawned " .. #rigs .. " rigs, each with 6 joints and a rope of " .. RopeSegments .. " segments")
end

function OnFixedUpdate()
	steps = steps + 1
	if steps ~= Steps then
		return
	end

	local farthest = 0
	local strays = {}
	for _, rig in ipairs(rigs) do
		for _, body in ipairs(rig.bodies) do
			local position = body:GetTransformComponent().Position
			local reach = math.sqrt((position.x - rig.anchor.x) ^ 2 + (position.y - rig.anchor.y) ^ 2)
			-- NaN fails the comparison too
			if not (reach <= MaxReach) then
				table.insert(strays, body:GetName() .. " at " .. reach)
			else
				farthest = math.max(farthest, reach)
			end
		end
	end

	Test.Expect(#strays == 0, "every body stayed near its anchor (strays: " .. table.concat(strays, ", ") .. ")")
	Log.Info("JointStress: the farthest body is " .. farthest .. " from its anchor")
	Test.Pass("JointStress: " .. steps .. " steps of " .. #rigs .. " rigs")
end
