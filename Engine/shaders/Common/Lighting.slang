// Lights for Standard.slang (Lighting::GpuLighting in Engine/src/Renderer/Lighting.h)
#include "ShaderBindings.h"

#define LIGHT_MAX 16
#define LIGHT_DIRECTIONAL 0
#define LIGHT_POINT 1
#define LIGHT_SPOT 2

#define LIGHTING_PI 3.14159265358979

struct Light
{
	float4 positionRange;   // world position, Range
	float4 directionType;   // world direction the light shines, type
	float4 colourIntensity; // linear colour x lux, or x candela for point and spot
	float4 spotCosines;     // cos outer, 1 / (cos inner - cos outer), unused, unused
};

struct Lighting
{
	float4 ambient;         // linear colour x lux
	float exposure;         // 1 / (1.2 x 2^EV100)
	int lightCount;
	int lit;                // 0 draws unlit: the Unlit shading mode, or a scene with no lights
	float padding;
	Light lights[LIGHT_MAX];
};

[[vk::binding(BINDING_LIGHTS)]] ConstantBuffer<Lighting> u_Lighting;

float3 SrgbToLinear(float3 colour)
{
	float3 low = colour / 12.92;
	float3 high = pow((colour + 0.055) / 1.055, 2.4);
	return select(colour <= 0.04045, low, high);
}

float3 LinearToSrgb(float3 colour)
{
	float3 low = colour * 12.92;
	float3 high = 1.055 * pow(colour, 1.0 / 2.4) - 0.055;
	return select(colour <= 0.0031308, low, high);
}

// Khronos PBR Neutral tone mapping
float3 PbrNeutral(float3 colour)
{
	const float startCompression = 0.8 - 0.04;
	const float desaturation = 0.15;

	float x = min(colour.r, min(colour.g, colour.b));
	float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
	colour -= offset;

	float peak = max(colour.r, max(colour.g, colour.b));
	if (peak < startCompression)
		return colour;

	const float d = 1.0 - startCompression;
	float newPeak = 1.0 - d * d / (peak + d - startCompression);
	colour *= newPeak / peak;

	float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
	return lerp(colour, float3(newPeak, newPeak, newPeak), g);
}

// saturate(1 - (d / range)^4)^2
float RangeWindow(float distance, float range)
{
	float ratio = distance / max(range, 0.0001);
	float ratio2 = ratio * ratio;
	float window = saturate(1.0 - ratio2 * ratio2);
	return window * window;
}

// Illuminance reaching a surface at position with unit normal n, in linear colour x lux
float3 LightIlluminance(Light light, float3 position, float3 n)
{
	int type = int(light.directionType.w);
	float3 direction = light.directionType.xyz;
	if (type == LIGHT_DIRECTIONAL)
		return light.colourIntensity.rgb * max(dot(n, -direction), 0.0);

	float3 toLight = light.positionRange.xyz - position;
	float distance2 = dot(toLight, toLight);
	float distance = sqrt(distance2);
	float3 l = distance > 0.0 ? toLight / distance : float3(0.0, 0.0, 0.0);

	float attenuation = RangeWindow(distance, light.positionRange.w) / max(distance2, 0.0001);
	if (type == LIGHT_SPOT)
	{
		float cosTheta = dot(-l, direction);
		float t = saturate((cosTheta - light.spotCosines.x) * light.spotCosines.y);
		attenuation *= t * t;
	}
	return light.colourIntensity.rgb * attenuation * max(dot(n, l), 0.0);
}

// Lambert diffuse plus ambient, exposed and tone mapped, from encoded albedo to encoded colour
float3 Shade(float3 albedo, float3 position, float3 n)
{
	float3 illuminance = u_Lighting.ambient.rgb;
	int count = min(u_Lighting.lightCount, LIGHT_MAX);
	for (int i = 0; i < count; ++i)
		illuminance += LightIlluminance(u_Lighting.lights[i], position, n);

	float3 radiance = SrgbToLinear(albedo) / LIGHTING_PI * illuminance;
	return LinearToSrgb(saturate(PbrNeutral(radiance * u_Lighting.exposure)));
}
