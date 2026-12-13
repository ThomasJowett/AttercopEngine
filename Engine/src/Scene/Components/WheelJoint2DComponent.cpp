#include "WheelJoint2DComponent.h"

#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scripting/Lua/LuaBindings.h"

float WheelJoint2DComponent::GetJointTranslation(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	return physics ? physics->GetJointTranslation(joint) : 0.0f;
}

float WheelJoint2DComponent::GetJointSpeed(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	return physics ? physics->GetJointSpeed(joint) : 0.0f;
}

Vector2f WheelJoint2DComponent::GetReactionForce(Scene& scene)
{
	return Joint2DReflection::ReactionForce(scene, *this);
}

namespace WheelJoint2DComponentReflection
{
	bool LimitEnabled(const WheelJoint2DComponent& c) { return c.enableLimit; }
	bool MotorEnabled(const WheelJoint2DComponent& c) { return c.enableMotor; }

	REFLECT_LUA_BEGIN(WheelJoint2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(GetJointTranslation, "How far the wheel has moved along the axis since the joint was made")
		REFLECT_LUA_SCENE_FUNCTION(GetJointSpeed, "How fast the wheel moves along the axis, in units per second")
		REFLECT_LUA_SCENE_FUNCTION(GetReactionForce, "The force the joint pushed the wheel with in the last physics step")
	REFLECT_LUA_END()
}

void WheelJoint2DComponent::Describe(Reflection::Builder<WheelJoint2DComponent>& c)
{
	using namespace Joint2DReflection;
	using namespace WheelJoint2DComponentReflection;
	using Self = WheelJoint2DComponent;
	c.LuaFunctions(&WheelJoint2DComponentReflection::RegisterLuaFunctions);

	c.Name("WheelJoint2D").Category("Physics 2D")
		.Description("Makes the entity's body a wheel on the connected entity's body, or its parent's, or the world: free to turn and sprung along an axis");

	DescribeShared(c, "The body the wheel is on. Empty puts it on the parent, or on the world if it has none");
	c.Field<&Self::axis>("Axis", "The direction of the suspension, in this entity's local space")
		.Speed(0.01f).OnChanged(&Rebuild<Self>);
	c.Field<&Self::frequency>("Frequency", "How fast the suspension bounces, in hertz; 0 leaves the wheel free along the axis")
		.Range(0.0f, 30.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::dampingRatio>("DampingRatio", "How quickly the suspension stops bouncing; 1 stops it without overshooting")
		.Range(0.0f, 2.0f).Speed(0.01f).OnChanged(&Apply<Self>);
	c.Field<&Self::enableLimit>("EnableLimit", "Keep the wheel between Lower Translation and Upper Translation along the axis")
		.OnChanged(&Apply<Self>);
	c.Field<&Self::lowerTranslation>("LowerTranslation", "The furthest back along the axis, from where the joint is made")
		.Range(-1000.0f, 1000.0f).Speed(0.01f).ShowIf(&LimitEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::upperTranslation>("UpperTranslation", "The furthest forward along the axis, from where the joint is made")
		.Range(-1000.0f, 1000.0f).Speed(0.01f).ShowIf(&LimitEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::enableMotor>("EnableMotor", "Turn the wheel at Motor Speed, with up to Max Motor Torque")
		.OnChanged(&Apply<Self>);
	c.Field<&Self::motorSpeed>("MotorSpeed", "The speed the motor turns the wheel at, anticlockwise; per second")
		.Degrees().SavedInDegrees().Range(-3600.0f, 3600.0f).Speed(1.0f).ShowIf(&MotorEnabled).OnChanged(&Apply<Self>);
	c.Field<&Self::maxMotorTorque>("MaxMotorTorque", "The most torque the motor can use")
		.Range(0.0f, 100000.0f).Speed(1.0f).ShowIf(&MotorEnabled).OnChanged(&Apply<Self>);
}
