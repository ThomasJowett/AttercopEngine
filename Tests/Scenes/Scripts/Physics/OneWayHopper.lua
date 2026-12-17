-- The hopper's contacts: no begin or end for a one-way platform it jumps up through, and it's only grounded
-- standing on something, never while passing up
local step = 0
local events = {}
local passingSteps = 0
local groundedPassing = 0

function OnBeginContact(other, normal, point)
	events[#events + 1] = "begin " .. other:GetName()
end

function OnEndContact(other)
	events[#events + 1] = "end " .. other:GetName()
end

function OnFixedUpdate()
	step = step + 1
	local body = CurrentEntity:GetRigidBody2DComponent()
	-- Rising across a platform's top, at -4 and 0, with the hopper's half height of 0.5 either side
	local y = CurrentEntity:GetTransformComponent().Position.y
	if body:GetLinearVelocity().y > 1 and (math.abs(y + 4) < 0.5 or math.abs(y) < 0.5) then
		passingSteps = passingSteps + 1
		if body:IsGrounded() then
			groundedPassing = groundedPassing + 1
		end
	end

	if step == 80 then
		Test.Expect(body:IsGrounded(), "the hopper is grounded on the floor")
	elseif step == 380 then
		Test.Expect(body:IsGrounded(), "the hopper is grounded on the low platform")
	elseif step == 700 then
		Test.Expect(body:IsGrounded(), "the hopper is grounded on the high platform")
		Test.Expect(passingSteps > 0 and groundedPassing == 0, "the hopper wasn't grounded passing up through a platform ("
			.. groundedPassing .. " of " .. passingSteps .. " steps)")
		local got = table.concat(events, ", ")
		Test.Expect(got == "begin Floor, end Floor, begin Low Platform, end Low Platform, begin High Platform",
			"the hopper's contacts skip the platforms it jumped up through (got " .. got .. ")")
	end
end
