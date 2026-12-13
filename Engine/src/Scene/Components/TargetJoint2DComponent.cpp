#include "TargetJoint2DComponent.h"

#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scripting/Lua/LuaBindings.h"

Vector2f TargetJoint2DComponent::GetReactionForce(Scene& scene)
{
	return Joint2DReflection::ReactionForce(scene, *this);
}

namespace TargetJoint2DComponentReflection
{
	REFLECT_LUA_BEGIN(TargetJoint2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(GetReactionForce, "The force the joint pulled this body with in the last physics step")
	REFLECT_LUA_END()
}

void TargetJoint2DComponent::Describe(Reflection::Builder<TargetJoint2DComponent>& c)
{
	using namespace Joint2DReflection;
	using Self = TargetJoint2DComponent;
	c.LuaFunctions(&TargetJoint2DComponentReflection::RegisterLuaFunctions);

	c.Name("TargetJoint2D").Category("Physics 2D")
		.Description("Pulls a point on the entity's body towards a target in the world with a spring, like dragging it with the mouse");

	c.Field<&Self::anchor>("Anchor", "The point on this body that's pulled, in this entity's local space")
		.Speed(0.01f).OnChanged(&Rebuild<Self>);
	c.Field<&Self::target>("Target", "The point in the world the anchor is pulled towards. Set it from a script to move the body")
		.Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::startAtAnchor>("StartAtAnchor", "Whether the target starts where the anchor is, so the body holds still until the target moves")
		.OnChanged(&Rebuild<Self>);
	c.Field<&Self::maxForce>("MaxForce", "The most force the spring pulls with, in newtons")
		.Range(0.0f, 100000.0f).Speed(1.0f).OnChanged(&Apply<Self>);
	c.Field<&Self::frequency>("Frequency", "How fast the spring pulls the body to the target, in hertz")
		.Range(0.0f, 30.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::dampingRatio>("DampingRatio", "How quickly the spring stops bouncing; 1 stops it without overshooting")
		.Range(0.0f, 2.0f).Speed(0.01f).OnChanged(&Apply<Self>);
}
