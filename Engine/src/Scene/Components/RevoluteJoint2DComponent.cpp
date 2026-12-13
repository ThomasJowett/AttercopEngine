#include "RevoluteJoint2DComponent.h"

#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scripting/Lua/LuaBindings.h"

float RevoluteJoint2DComponent::GetJointAngle(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	const float angle = physics ? physics->GetJointAngle(joint) : 0.0f;
	return mirrored ? -angle : angle;
}

float RevoluteJoint2DComponent::GetJointSpeed(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	const float speed = physics ? physics->GetJointSpeed(joint) : 0.0f;
	return mirrored ? -speed : speed;
}

Vector2f RevoluteJoint2DComponent::GetReactionForce(Scene& scene)
{
	return Joint2DReflection::ReactionForce(scene, *this);
}

namespace RevoluteJoint2DComponentReflection
{
	bool LimitEnabled(const RevoluteJoint2DComponent& c) { return c.enableLimit; }
	bool MotorEnabled(const RevoluteJoint2DComponent& c) { return c.enableMotor; }

	REFLECT_LUA_BEGIN(RevoluteJoint2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(GetJointAngle, "This body's angle relative to the connected body, in radians from where the joint was made")
		REFLECT_LUA_SCENE_FUNCTION(GetJointSpeed, "How fast this body turns relative to the connected body, in radians per second")
		REFLECT_LUA_SCENE_FUNCTION(GetReactionForce, "The force the joint pushed this body with in the last physics step")
	REFLECT_LUA_END()
}

void RevoluteJoint2DComponent::Describe(Reflection::Builder<RevoluteJoint2DComponent>& c)
{
	using namespace Joint2DReflection;
	using namespace RevoluteJoint2DComponentReflection;
	using Self = RevoluteJoint2DComponent;
	c.LuaFunctions(&RevoluteJoint2DComponentReflection::RegisterLuaFunctions);

	c.Name("RevoluteJoint2D").Category("Physics 2D")
		.Description("Pins the entity's body to the connected entity's body at the anchor, or to its parent's, or the world's, leaving it free to turn");

	DescribeShared(c, "The body this one is pinned to. Empty pins it to the parent, or to the world if it has none");
	c.Field<&Self::enableLimit>("EnableLimit", "Keep the joint's angle between Lower Angle and Upper Angle")
		.OnChanged(&Apply<Self>);
	c.Field<&Self::lowerAngle>("LowerAngle", "The lowest angle, from the bodies' angle when the joint is made")
		.Degrees().SavedInDegrees().Range(-360.0f, 360.0f).Speed(1.0f).ShowIf(&LimitEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::upperAngle>("UpperAngle", "The highest angle, from the bodies' angle when the joint is made")
		.Degrees().SavedInDegrees().Range(-360.0f, 360.0f).Speed(1.0f).ShowIf(&LimitEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::enableMotor>("EnableMotor", "Turn the body at Motor Speed, with up to Max Motor Torque")
		.OnChanged(&Apply<Self>);
	c.Field<&Self::motorSpeed>("MotorSpeed", "The speed the motor turns this body at, anticlockwise; per second")
		.Degrees().SavedInDegrees().Range(-3600.0f, 3600.0f).Speed(1.0f).ShowIf(&MotorEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::maxMotorTorque>("MaxMotorTorque", "The most torque the motor can use")
		.Range(0.0f, 100000.0f).Speed(1.0f).ShowIf(&MotorEnabled).OnChanged(&Apply<Self>);
}
