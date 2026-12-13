#include "PrismaticJoint2DComponent.h"

#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scripting/Lua/LuaBindings.h"

float PrismaticJoint2DComponent::GetJointTranslation(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	return physics ? physics->GetJointTranslation(joint) : 0.0f;
}

float PrismaticJoint2DComponent::GetJointSpeed(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	return physics ? physics->GetJointSpeed(joint) : 0.0f;
}

Vector2f PrismaticJoint2DComponent::GetReactionForce(Scene& scene)
{
	return Joint2DReflection::ReactionForce(scene, *this);
}

namespace PrismaticJoint2DComponentReflection
{
	bool LimitEnabled(const PrismaticJoint2DComponent& c) { return c.enableLimit; }
	bool MotorEnabled(const PrismaticJoint2DComponent& c) { return c.enableMotor; }

	REFLECT_LUA_BEGIN(PrismaticJoint2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(GetJointTranslation, "How far this body has slid along the axis since the joint was made")
		REFLECT_LUA_SCENE_FUNCTION(GetJointSpeed, "How fast this body slides along the axis, in units per second")
		REFLECT_LUA_SCENE_FUNCTION(GetReactionForce, "The force the joint pushed this body with in the last physics step")
	REFLECT_LUA_END()
}

void PrismaticJoint2DComponent::Describe(Reflection::Builder<PrismaticJoint2DComponent>& c)
{
	using namespace Joint2DReflection;
	using namespace PrismaticJoint2DComponentReflection;
	using Self = PrismaticJoint2DComponent;
	c.LuaFunctions(&PrismaticJoint2DComponentReflection::RegisterLuaFunctions);

	c.Name("PrismaticJoint2D").Category("Physics 2D")
		.Description("Lets the entity's body slide along an axis relative to the connected entity's body, or its parent's, or the world, without turning");

	DescribeShared(c, "The body this one slides on. Empty slides on the parent, or on the world if it has none");
	c.Field<&Self::axis>("Axis", "The direction the body slides in, in this entity's local space")
		.Speed(0.01f).OnChanged(&Rebuild<Self>);
	c.Field<&Self::enableLimit>("EnableLimit", "Keep the body between Lower Translation and Upper Translation along the axis")
		.OnChanged(&Apply<Self>);
	c.Field<&Self::lowerTranslation>("LowerTranslation", "The furthest back along the axis, from where the joint is made")
		.Range(-1000.0f, 1000.0f).Speed(0.01f).ShowIf(&LimitEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::upperTranslation>("UpperTranslation", "The furthest forward along the axis, from where the joint is made")
		.Range(-1000.0f, 1000.0f).Speed(0.01f).ShowIf(&LimitEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::enableMotor>("EnableMotor", "Slide the body at Motor Speed, with up to Max Motor Force")
		.OnChanged(&Apply<Self>);
	c.Field<&Self::motorSpeed>("MotorSpeed", "The speed the motor slides this body at along the axis, in units per second")
		.Range(-1000.0f, 1000.0f).Speed(0.01f).ShowIf(&MotorEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::maxMotorForce>("MaxMotorForce", "The most force the motor can use")
		.Range(0.0f, 100000.0f).Speed(1.0f).ShowIf(&MotorEnabled).OnChanged(&Apply<Self>);
}
