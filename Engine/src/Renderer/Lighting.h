#pragma once

#include "Core/Colour.h"
#include "Core/core.h"

#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class Frustum;

// How a viewport draws the scene; the camera preview, Play and the runtime are always lit
enum class ViewportShadingMode { Lit, Unlit };

// The scene's lighting settings, used by every camera
struct LightingSettings
{
	// sRGB
	Colour ambientColour = Colours::WHITE;
	// Lux
	float ambientIlluminance = 10000.0f;
	// EV100
	float exposure = 15.0f;

	bool operator==(const LightingSettings& other) const
	{
		return ambientColour == other.ambientColour && ambientIlluminance == other.ambientIlluminance && exposure == other.exposure;
	}
	bool operator!=(const LightingSettings& other) const { return !(*this == other); }
};

namespace Lighting
{
	constexpr size_t k_MaxLights = 16;

	enum class LightType : int { Directional = 0, Point = 1, Spot = 2 };

	// A light gathered from the scene, in world space
	struct SceneLight
	{
		LightType type = LightType::Point;
		Vector3f position;
		// The way the light shines, unit length
		Vector3f direction = Vector3f(0.0f, 0.0f, -1.0f);
		// sRGB, as picked
		Colour colour = Colours::WHITE;
		// Lux for directional lights, lumens for point and spot lights
		float intensity = 0.0f;
		float range = 0.0f;
		// Half-angles in radians, already clamped
		float innerAngle = 0.0f;
		float outerAngle = 0.0f;
	};

	// Light in Engine/shaders/Common/Lighting.slang, 64 bytes
	struct GpuLight
	{
		float positionRange[4];
		float directionType[4];
		float colourIntensity[4];
		float spotCosines[4];
	};

	// Lighting in Engine/shaders/Common/Lighting.slang
	ALIGNED_TYPE(struct, 16)
	{
		float ambient[4];
		float exposure;
		int lightCount;
		// 0 draws unlit: the Unlit shading mode, or a scene with no lights
		int lit;
		float padding;
		GpuLight lights[k_MaxLights];
	}GpuLighting;

	static_assert(sizeof(GpuLight) == 64, "Must match Light in Engine/shaders/Common/Lighting.slang");
	static_assert(offsetof(GpuLighting, exposure) == 16, "Must match Lighting in Engine/shaders/Common/Lighting.slang");
	static_assert(offsetof(GpuLighting, lightCount) == 20, "Must match Lighting in Engine/shaders/Common/Lighting.slang");
	static_assert(offsetof(GpuLighting, lit) == 24, "Must match Lighting in Engine/shaders/Common/Lighting.slang");
	static_assert(offsetof(GpuLighting, lights) == 32, "Must match Lighting in Engine/shaders/Common/Lighting.slang");
	static_assert(sizeof(GpuLighting) == 32 + 64 * k_MaxLights, "Must match Lighting in Engine/shaders/Common/Lighting.slang");

	// 1 / (1.2 x 2^EV100), the saturation-based exposure
	float ExposureFromEV100(float ev100);
	// Luminous intensity of a light shining equally in every direction
	float LumensToCandela(float lumens);
	// saturate(1 - (distance / range)^4)^2, 1 at the light and 0 from range on
	float RangeWindow(float distance, float range);
	// cos outer, and 1 / (cos inner - cos outer) with the difference kept above zero
	Vector2f SpotCosines(float innerAngle, float outerAngle);
	// The largest outer angle, 89 degrees in radians
	float MaxSpotAngle();

	float SrgbToLinear(float value);
	float LinearToSrgb(float value);

	struct Choice
	{
		// Indices into the gathered lights, in the order they're drawn
		std::vector<size_t> drawn;
		// Directional lights plus point and spot lights touching the view, before the limit
		size_t inView = 0;
	};

	// Every directional light in order, then the point and spot lights whose range touches the frustum, nearest first,
	// up to k_MaxLights; none when Unlit
	Choice Choose(const std::vector<SceneLight>& lights, const Frustum& frustum, const Vector3f& eye,
		ViewportShadingMode shading = ViewportShadingMode::Lit);

	// The uniform buffer's contents for the chosen lights; unlit leaves everything zero
	GpuLighting Build(const std::vector<SceneLight>& lights, const std::vector<size_t>& chosen, const LightingSettings& settings, bool lit = true);

	// Lit unless Unlit or the scene has no lights, whether or not any are in view
	bool IsLit(const std::vector<SceneLight>& lights, ViewportShadingMode shading);
}
