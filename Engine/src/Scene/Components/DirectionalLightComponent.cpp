#include "DirectionalLightComponent.h"

#include "Reflection/Describe.h"

void DirectionalLightComponent::Describe(Reflection::Builder<DirectionalLightComponent>& c)
{
	c.Name("DirectionalLight").Category("Rendering 3D")
		.Description("A light that shines along the entity's -Z from far away, like the sun");

	c.Field<&DirectionalLightComponent::colour>("Colour", "Colour of the light");
	c.Field<&DirectionalLightComponent::intensity>("Intensity", "Brightness in lux on a surface facing the light: the sun is about 100,000")
		.Range(0.0f, 200000.0f).Speed(100.0f);
	c.Field<&DirectionalLightComponent::castsShadows>("CastShadows", "Whether the light casts shadows. Shadows aren't drawn yet");
}
