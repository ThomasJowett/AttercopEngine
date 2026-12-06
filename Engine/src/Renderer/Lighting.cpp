#include "Lighting.h"

#include "Math/Frustum.h"

#include "math/Quaternion.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Lighting
{
	float ExposureFromEV100(float ev100)
	{
		return 1.0f / (1.2f * std::exp2(ev100));
	}

	float LumensToCandela(float lumens)
	{
		return lumens / (4.0f * (float)PI);
	}

	float RangeWindow(float distance, float range)
	{
		if (range <= 0.0f)
			return 0.0f;
		const float ratio = distance / range;
		const float ratio2 = ratio * ratio;
		const float window = std::clamp(1.0f - ratio2 * ratio2, 0.0f, 1.0f);
		return window * window;
	}

	float MaxSpotAngle()
	{
		return 89.0f * (float)PI / 180.0f;
	}

	Vector2f SpotCosines(float innerAngle, float outerAngle)
	{
		const float cosOuter = std::cos(outerAngle);
		const float cosInner = std::cos(innerAngle);
		return Vector2f(cosOuter, 1.0f / std::max(cosInner - cosOuter, 1e-4f));
	}

	float SrgbToLinear(float value)
	{
		return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
	}

	float LinearToSrgb(float value)
	{
		return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
	}

	Choice Choose(const std::vector<SceneLight>& lights, const Frustum& frustum, const Vector3f& eye, ViewportShadingMode shading)
	{
		Choice choice;
		if (shading == ViewportShadingMode::Unlit)
			return choice;

		// Distance from the eye to the range sphere's surface, 0 inside it
		std::vector<std::pair<float, size_t>> local;
		for (size_t i = 0; i < lights.size(); ++i)
		{
			const SceneLight& light = lights[i];
			if (light.type == LightType::Directional)
			{
				choice.drawn.push_back(i);
				continue;
			}
			if (light.range <= 0.0f || !frustum.Intersects(light.position, light.range))
				continue;
			const float distance = std::max(Vector3f::Distance(eye, light.position) - light.range, 0.0f);
			local.emplace_back(distance, i);
		}

		std::stable_sort(local.begin(), local.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		for (const auto& [distance, index] : local)
			choice.drawn.push_back(index);

		choice.inView = choice.drawn.size();
		if (choice.drawn.size() > k_MaxLights)
			choice.drawn.resize(k_MaxLights);
		return choice;
	}

	bool IsLit(const std::vector<SceneLight>& lights, ViewportShadingMode shading)
	{
		return shading == ViewportShadingMode::Lit && !lights.empty();
	}

	GpuLighting Build(const std::vector<SceneLight>& lights, const std::vector<size_t>& chosen, const LightingSettings& settings, bool lit)
	{
		GpuLighting buffer = {};
		if (!lit)
			return buffer;
		buffer.lit = 1;
		const Colour& ambient = settings.ambientColour;
		buffer.ambient[0] = SrgbToLinear(ambient.r) * settings.ambientIlluminance;
		buffer.ambient[1] = SrgbToLinear(ambient.g) * settings.ambientIlluminance;
		buffer.ambient[2] = SrgbToLinear(ambient.b) * settings.ambientIlluminance;
		buffer.exposure = ExposureFromEV100(settings.exposure);

		for (size_t index : chosen)
		{
			if ((size_t)buffer.lightCount >= k_MaxLights)
				break;
			const SceneLight& light = lights[index];
			GpuLight& gpu = buffer.lights[buffer.lightCount++];

			// Lux for directional lights, candela for point and spot lights
			const float intensity = light.type == LightType::Directional ? light.intensity : LumensToCandela(light.intensity);
			gpu.positionRange[0] = light.position.x;
			gpu.positionRange[1] = light.position.y;
			gpu.positionRange[2] = light.position.z;
			gpu.positionRange[3] = light.range;
			gpu.directionType[0] = light.direction.x;
			gpu.directionType[1] = light.direction.y;
			gpu.directionType[2] = light.direction.z;
			gpu.directionType[3] = (float)light.type;
			gpu.colourIntensity[0] = SrgbToLinear(light.colour.r) * intensity;
			gpu.colourIntensity[1] = SrgbToLinear(light.colour.g) * intensity;
			gpu.colourIntensity[2] = SrgbToLinear(light.colour.b) * intensity;
			if (light.type == LightType::Spot)
			{
				const Vector2f cosines = SpotCosines(light.innerAngle, light.outerAngle);
				gpu.spotCosines[0] = cosines.x;
				gpu.spotCosines[1] = cosines.y;
			}
		}
		return buffer;
	}
}
