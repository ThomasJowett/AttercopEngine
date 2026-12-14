-- Textured poly lines around sharp corners, a U-turn and a smooth curve
local letter = AssetManager.GetTexture("Sprites/Letter.png")

function OnDebugRender()
	Debug.DrawTexturedPolyline({ Vec3.new(-15, 6, 0), Vec3.new(-11, 1, 0), Vec3.new(-7, 6, 0), Vec3.new(-3, 1, 0) }, 1.5, letter, 1.5, false)
	Debug.DrawTexturedPolyline({ Vec3.new(1, 1, 0), Vec3.new(1, 6, 0), Vec3.new(7, 6, 0), Vec3.new(7, 1, 0) }, 1.5, letter, 1.5, false)
	Debug.DrawTexturedPolyline({ Vec3.new(-15, -2, 0), Vec3.new(-3, -3, 0), Vec3.new(-15, -5, 0) }, 1.5, letter, 1.5, false)

	local curve = {}
	for i = 0, 16 do
		local angle = math.pi * i / 16
		curve[#curve + 1] = Vec3.new(6 - math.cos(angle) * 5, -7 + math.sin(angle) * 5, 0)
	end
	Debug.DrawTexturedPolyline(curve, 1.5, letter, 1.5, false)
end
