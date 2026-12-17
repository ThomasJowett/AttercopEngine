-- Falls for one second at the rate SceneTest's --steps-per-second sets, which changes the step but not how far it falls
local StartHeight = 10
local Gravity = 9.81
local steps = 0

function OnFixedUpdate()
	steps = steps + 1
	local interval = App.GetFixedUpdateInterval()
	if steps == math.floor(1 / interval + 0.5) then
		Test.Expect(math.abs(interval - 0.01) > 0.001, "the rate came from --steps-per-second, not the project (" .. interval .. ")")
		local fallen = StartHeight - CurrentEntity:GetTransformComponent().Position.y
		local expected = 0.5 * Gravity
		-- A step's integration adds about g * dt / 2: 0.1 at 50 steps a second
		Test.Expect(math.abs(fallen - expected) < 0.12, "after one second it fell " .. fallen .. ", expected " .. expected)
		Test.Pass("PhysicsRate: " .. steps .. " steps in one second")
	end
end
