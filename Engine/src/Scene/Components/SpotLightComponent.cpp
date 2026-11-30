#include "SpotLightComponent.h"

#include "Reflection/Describe.h"
#include "Renderer/Lighting.h"

#include <algorithm>

float SpotLightComponent::GetClampedOuterAngle() const
{
	return std::clamp(outerAngle, 0.0f, Lighting::MaxSpotAngle());
}

float SpotLightComponent::GetClampedInnerAngle() const
{
	return std::clamp(innerAngle, 0.0f, GetClampedOuterAngle());
}

void SpotLightComponent::Describe(Reflection::Builder<SpotLightComponent>& c)
{
	c.Name("SpotLight").Category("Rendering 3D")
		.Description("A light that shines in a cone along the entity's -Z");

	c.Field<&SpotLightComponent::colour>("Colour", "Colour of the light");
	c.Field<&SpotLightComponent::intensity>("Intensity", "Brightness in lumens, as a point light masked by the cone: a 60 W bulb is about 800")
		.Range(0.0f, 1000000.0f).Speed(10.0f);
	c.Field<&SpotLightComponent::range>("Range", "Distance in metres where the light reaches zero")
		.Range(0.0f, 1000.0f).Speed(0.1f);
	c.Field<&SpotLightComponent::innerAngle>("InnerAngle", "Half-angle from the axis inside which the light is at full brightness, at most the outer angle")
		.Degrees().SavedInDegrees().Range(0.0f, 89.0f).Speed(0.5f);
	c.Field<&SpotLightComponent::outerAngle>("OuterAngle", "Half-angle from the axis where the light fades to zero, at most 89 degrees")
		.Degrees().SavedInDegrees().Range(0.0f, 89.0f).Speed(0.5f);
	c.Field<&SpotLightComponent::castsShadows>("CastShadows", "Whether the light casts shadows. Shadows aren't drawn yet");
}
