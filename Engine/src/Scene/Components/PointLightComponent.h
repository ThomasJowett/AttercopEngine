#pragma once

#include "Core/Colour.h"
#include "Reflection/ReflectionFwd.h"

// Shines in every direction from the entity's position
struct PointLightComponent
{
	Colour colour = Colours::WHITE;
	// Lumens
	float intensity = 800.0f;
	// Metres; the light reaches zero here
	float range = 10.0f;
	bool castsShadows = true;
	PointLightComponent() = default;
	PointLightComponent(const PointLightComponent&) = default;
	PointLightComponent& operator=(const PointLightComponent&) = default;

	static void Describe(Reflection::Builder<PointLightComponent>& c);
};
