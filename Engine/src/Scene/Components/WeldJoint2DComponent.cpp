#include "WeldJoint2DComponent.h"

#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scripting/Lua/LuaBindings.h"

Vector2f WeldJoint2DComponent::GetReactionForce(Scene& scene)
{
	return Joint2DReflection::ReactionForce(scene, *this);
}

namespace WeldJoint2DComponentReflection
{
	REFLECT_LUA_BEGIN(WeldJoint2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(GetReactionForce, "The force the joint pushed this body with in the last physics step")
	REFLECT_LUA_END()
}

void WeldJoint2DComponent::Describe(Reflection::Builder<WeldJoint2DComponent>& c)
{
	using namespace Joint2DReflection;
	c.LuaFunctions(&WeldJoint2DComponentReflection::RegisterLuaFunctions);

	c.Name("WeldJoint2D").Category("Physics 2D")
		.Description("Welds the entity's body to the connected entity's body, or to its parent's if none is set, or to the world if it has no parent");

	DescribeShared(c, "The body this one is welded to. Empty welds it to the parent, or to the world if it has none");
	c.Field<&WeldJoint2DComponent::damping>("Damping", "Damping of the joint's spring, if Stiffness is above 0")
		.Range(0.0f, 1.0f).Speed(0.01f).OnChanged(&Apply<WeldJoint2DComponent>);
	c.Field<&WeldJoint2DComponent::stiffness>("Stiffness", "Spring stiffness of the weld; 0 makes it rigid")
		.Range(0.0f, 100.0f).Speed(0.01f).OnChanged(&Apply<WeldJoint2DComponent>);
}
