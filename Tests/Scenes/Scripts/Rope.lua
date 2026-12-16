-- Cuts the hook's rope part way down, then takes a screenshot named after this entity at a fixed step
local step = 0

function OnFixedUpdate()
	step = step + 1
	if step == 30 then
		Test.Expect(CurrentScene:FindEntity("Hook"):GetRope2DComponent():Cut(8), "the hook's rope is cut")
	elseif step == 60 then
		local name = CurrentEntity:GetName()
		-- Threshold is set to one for rounding differences between the backends in the sampled texture
		Test.Screenshot(name, {PixelThreshold = 1})
		Test.Pass("screenshot " .. name)
	end
end
