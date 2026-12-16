-- A weight hangs on a rope from a ceiling: GetPoints follows the rope, Cut splits it in two and the weight falls

local step = 0
local hangingY = nil

local function Find(name)
	return CurrentScene:FindEntity(name)
end

local function Distance(a, b)
	return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2)
end

function OnFixedUpdate()
	step = step + 1
	local rope = Find("Ceiling"):GetRope2DComponent()

	if step == 1 then
		local pieces = rope:GetPoints()
		Test.Equal(#pieces, 1, "an uncut rope is one piece")
		Test.Equal(#pieces[1], rope.Segments + 1, "a point at each end of every segment")
		Test.Expect(Distance(pieces[1][1], Vec2.new(0, 4.5)) < 0.01, "the rope starts at the ceiling's anchor")
	elseif step == 360 then
		local weight = Find("Weight"):GetTransformComponent().Position
		hangingY = weight.y
		local pieces = rope:GetPoints()
		local last = pieces[1][#pieces[1]]
		-- The weight turns as it swings, but its anchor is always half its height from its centre
		Test.Expect(math.abs(Distance(last, weight) - 0.5) < 0.05, "the rope ends at the weight's anchor")
		Test.Expect(Distance(weight, Vec2.new(0, 4.5)) <= rope.Length + 0.5 + 0.05, "the weight is held within the rope's length")

		Test.Expect(not rope:Cut(rope.Segments + 1), "there's nothing to cut past the connected end")
		Test.Expect(rope:Cut(5), "the rope is cut")
		Test.Expect(not rope:Cut(5), "a cut can't be made twice")
		Test.Equal(#rope:GetPoints(), 2, "a cut rope has two ends")
	elseif step == 480 then
		Test.Expect(Find("Weight"):GetTransformComponent().Position.y < hangingY - 2, "the weight falls once the rope is cut")
		Test.Pass("rope")
	end
end
