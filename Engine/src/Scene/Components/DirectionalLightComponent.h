#pragma once

#include "Core/Colour.h"
#include "Reflection/ReflectionFwd.h"

// Shines along the entity's -Z from infinitely far away, like the sun
struct DirectionalLightComponent
{
	Colour colour = Colours::WHITE;
	// Lux
	float intensity = 100000.0f;
	bool castsShadows = true;
	DirectionalLightComponent() = default;
	DirectionalLightComponent(const DirectionalLightComponent&) = default;
	DirectionalLightComponent& operator=(const DirectionalLightComponent&) = default;

	static void Describe(Reflection::Builder<DirectionalLightComponent>& c);
};
