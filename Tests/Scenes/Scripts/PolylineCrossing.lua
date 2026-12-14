-- Poly lines that cross themselves, half transparent so a pixel drawn twice would show
function OnDebugRender()
	Debug.DrawPolyline({ Vec3.new(-15, -6, 0), Vec3.new(-7, 2, 0), Vec3.new(-7, -6, 0), Vec3.new(-15, 2, 0) }, 10, Colour.new(0.2, 0.7, 1, 0.5), true)

	local star = {}
	for i = 0, 4 do
		local angle = math.pi / 2 + i * 4 * math.pi / 5
		star[#star + 1] = Vec3.new(1 + math.cos(angle) * 5.5, -1 + math.sin(angle) * 5.5, 0)
	end
	Debug.DrawPolyline(star, 8, Colour.new(1, 0.8, 0.2, 0.5), true)

	Debug.DrawPolyline({ Vec3.new(8, -7, 0), Vec3.new(14, 4, 0), Vec3.new(15.5, -2, 0), Vec3.new(8, 0, 0), Vec3.new(13, -7, 0) }, 8, Colour.new(1, 0.4, 0.2, 0.5), false)
end
