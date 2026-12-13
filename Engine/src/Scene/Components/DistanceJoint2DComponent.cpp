#include "DistanceJoint2DComponent.h"

#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scripting/Lua/LuaBindings.h"

Vector2f DistanceJoint2DComponent::GetReactionForce(Scene& scene)
{
	return Joint2DReflection::ReactionForce(scene, *this);
}

namespace DistanceJoint2DComponentReflection
{
	REFLECT_LUA_BEGIN(DistanceJoint2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(GetReactionForce, "The force the joint pulled this body with in the last physics step")
	REFLECT_LUA_END()
}

void DistanceJoint2DComponent::Describe(Reflection::Builder<DistanceJoint2DComponent>& c)
{
	using namespace Joint2DReflection;
	using Self = DistanceJoint2DComponent;
	c.LuaFunctions(&DistanceJoint2DComponentReflection::RegisterLuaFunctions);

	c.Name("DistanceJoint2D").Category("Physics 2D")
		.Description("Keeps a point on the entity's body a set distance from a point on the connected entity's body, or its parent's, or the world's");

	DescribeShared(c, "The body this one is held to. Empty holds it to the parent, or to the world if it has none");
	c.Field<&Self::connectedAnchor>("ConnectedAnchor",
		"The point on the connected body, in its local space, or in the world when joined to the world")
		.Speed(0.01f).OnChanged(&Rebuild<Self>);
	c.Field<&Self::length>("Length", "The distance to hold the anchors apart; 0 takes their distance when the joint is made")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::minLength>("MinLength", "The closest the anchors can come. With it, Max Length and Frequency all 0, Length is held rigidly")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::maxLength>("MaxLength", "The furthest apart the anchors can go; 0 is no limit")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::frequency>("Frequency", "How fast the spring bounces, in hertz; 0 is no spring")
		.Range(0.0f, 30.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::dampingRatio>("DampingRatio", "How quickly the spring stops bouncing; 1 stops it without overshooting")
		.Range(0.0f, 2.0f).Speed(0.01f).OnChanged(&Apply<Self>);
}
