#pragma once

#include "Core/Colour.h"
#include "Reflection/ReflectionFwd.h"

// Shines in a cone along the entity's -Z
struct SpotLightComponent
{
	Colour colour = Colours::WHITE;
	// Lumens, as a point light masked by the cone
	float intensity = 800.0f;
	// Metres; the light reaches zero here
	float range = 10.0f;
	// Half-angles from the axis in radians: full brightness inside the inner cone, fading to zero at the outer
	float innerAngle = 0.34906585f;
	float outerAngle = 0.52359878f;
	bool castsShadows = true;
	SpotLightComponent() = default;
	SpotLightComponent(const SpotLightComponent&) = default;
	SpotLightComponent& operator=(const SpotLightComponent&) = default;

	// The outer angle clamped to at most 89 degrees
	float GetClampedOuterAngle() const;
	// The inner angle clamped to at most the clamped outer angle
	float GetClampedInnerAngle() const;

	static void Describe(Reflection::Builder<SpotLightComponent>& c);
};
