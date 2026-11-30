#include "PointLightComponent.h"

#include "Reflection/Describe.h"

void PointLightComponent::Describe(Reflection::Builder<PointLightComponent>& c)
{
	c.Name("PointLight").Category("Rendering 3D")
		.Description("A light that shines in every direction from the entity's position");

	c.Field<&PointLightComponent::colour>("Colour", "Colour of the light");
	c.Field<&PointLightComponent::intensity>("Intensity", "Brightness in lumens, the number on a bulb's box: a 60 W bulb is about 800")
		.Range(0.0f, 1000000.0f).Speed(10.0f);
	c.Field<&PointLightComponent::range>("Range", "Distance in metres where the light reaches zero")
		.Range(0.0f, 1000.0f).Speed(0.1f);
	c.Field<&PointLightComponent::castsShadows>("CastShadows", "Whether the light casts shadows. Shadows aren't drawn yet");
}
