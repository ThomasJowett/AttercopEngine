#include "RigidBody2DComponent.h"

#include "Reflection/Describe.h"
#include "Scripting/Lua/LuaBindings.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"

#include "Reflection/Reflection.h"

#include <tuple>

namespace
{
	// Null while the scene has no physics world
	PhysicsEngine2D* Physics(Scene& scene) { return scene.GetSystem<PhysicsSystem>().GetEngine(); }
}

void RigidBody2DComponent::ApplyImpulse(Scene& scene, Vector2f impulse)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->ApplyImpulse(runtimeBody, impulse);
}

void RigidBody2DComponent::ApplyImpulseAtPoint(Scene& scene, Vector2f impulse, Vector2f center)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->ApplyImpulse(runtimeBody, impulse, center);
}

void RigidBody2DComponent::ApplyForce(Scene& scene, Vector2f force)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->ApplyForce(runtimeBody, force);
}

void RigidBody2DComponent::ApplyForceAtPoint(Scene& scene, Vector2f force, Vector2f center)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->ApplyForce(runtimeBody, force, center);
}

void RigidBody2DComponent::ApplyTorque(Scene& scene, float torque)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->ApplyTorque(runtimeBody, torque);
}

void RigidBody2DComponent::SetLinearVelocity(Scene& scene, Vector2f velocity)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->SetLinearVelocity(runtimeBody, velocity);
}

Vector2f RigidBody2DComponent::GetLinearVelocity(Scene& scene)
{
	// No body until physics starts, e.g. in OnCreate or just after AddRigidBody2DComponent
	PhysicsEngine2D* physics = Physics(scene);
	return physics ? physics->GetLinearVelocity(runtimeBody) : Vector2f(0.0f, 0.0f);
}

bool RigidBody2DComponent::IsGrounded(Scene& scene, float maxSlope)
{
	PhysicsEngine2D* physics = Physics(scene);
	return physics && physics->IsGrounded(runtimeBody, maxSlope);
}

void RigidBody2DComponent::SetAngularVelocity(Scene& scene, float velocity)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->SetAngularVelocity(runtimeBody, velocity);
}

float RigidBody2DComponent::GetAngularVelocity(Scene& scene)
{
	PhysicsEngine2D* physics = Physics(scene);
	return physics ? physics->GetAngularVelocity(runtimeBody) : 0.0f;
}

void RigidBody2DComponent::SetTransform(Scene& scene, const Vector2f& position, const float& angle)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->TeleportBody(runtimeBody, position, angle);
}

void RigidBody2DComponent::GetTransform(Scene& scene, Vector2f& position, float& rotation)
{
	if (PhysicsEngine2D* physics = Physics(scene))
		physics->GetBodyTransform(runtimeBody, position, rotation);
}

namespace RigidBody2DComponentReflection
{
	bool IsDynamic(const RigidBody2DComponent& c) { return c.type == RigidBody2DComponent::BodyType::DYNAMIC; }
	bool IsMoving(const RigidBody2DComponent& c) { return c.type != RigidBody2DComponent::BodyType::STATIC; }

	void ApplyToBody(Entity entity, RigidBody2DComponent& c) { entity.GetScene()->GetSystem<PhysicsSystem>().ApplyRigidBodySettings(c); }
}

namespace RigidBody2DComponentReflection
{
	REFLECT_LUA_BEGIN(RigidBody2DComponent)
		REFLECT_LUA_SCENE_FUNCTION(ApplyImpulse, "Apply an instant change in momentum at the body's centre")
		REFLECT_LUA_SCENE_FUNCTION(ApplyImpulseAtPoint, "Apply an instant change in momentum at a world-space point")
		REFLECT_LUA_SCENE_FUNCTION(ApplyForce, "Apply a force at the body's centre for this physics step")
		REFLECT_LUA_SCENE_FUNCTION(ApplyForceAtPoint, "Apply a force at a world-space point for this physics step")
		REFLECT_LUA_SCENE_FUNCTION(ApplyTorque, "Apply a rotational force for this physics step")
		REFLECT_LUA_SCENE_FUNCTION(GetLinearVelocity, "Get the body's velocity")
		REFLECT_LUA_SCENE_FUNCTION(SetLinearVelocity, "Set the body's velocity")
		REFLECT_LUA_SCENE_FUNCTION(GetAngularVelocity, "Get the body's spin speed, in radians per second")
		REFLECT_LUA_SCENE_FUNCTION(SetAngularVelocity, "Set the body's spin speed, in radians per second")
		REFLECT_LUA_SCENE_FUNCTION_CUSTOM("IsGrounded", "Whether the body stands on something: a contact pushing it up, against the gravity it feels, no steeper than an optional slope in radians, default pi / 4. Contacts a one-way tile lets it pass through don't count", [](Self& c, Scene& scene, sol::optional<float> maxSlope) {
			return c.IsGrounded(scene, maxSlope.value_or(Self::s_DefaultMaxSlope));
		})
		REFLECT_LUA_SCENE_FUNCTION(SetTransform, "Teleport the body to a position and angle (radians)")
		REFLECT_LUA_SCENE_FUNCTION_CUSTOM("GetTransform", "Get the body's position and angle (radians) as two return values", [](Self& c, Scene& scene) {
			Vector2f position;
			float rotation = 0.0f;
			c.GetTransform(scene, position, rotation);
			return std::make_tuple(position, rotation);
		})
	REFLECT_LUA_END()
}

void RigidBody2DComponent::Describe(Reflection::Builder<RigidBody2DComponent>& c)
{
	c.LuaFunctions(&RigidBody2DComponentReflection::RegisterLuaFunctions);
	using namespace RigidBody2DComponentReflection;

	Reflection::Enum<BodyType>("BodyType", "Rigid body types, for RigidBody2DComponent.Type", {
		{ "Static", BodyType::STATIC },
		{ "Kinematic", BodyType::KINEMATIC },
		{ "Dynamic", BodyType::DYNAMIC },
	});

	c.Name("RigidBody2D").Category("Physics 2D")
		.Description("Makes the entity a Box2D body that moves under physics");

	c.Field<&RigidBody2DComponent::type>("Type", "How the body moves: static never moves, kinematic moves only at its set velocity, dynamic is moved by forces and collisions").Label("Body Type");
	c.Field<&RigidBody2DComponent::fixedRotation>("FixedRotation", "Stop the body from rotating").ShowIf(&IsDynamic);
	c.Field<&RigidBody2DComponent::gravityScale>("GravityScale", "Multiplier on the scene's gravity for this body")
		.Range(-1.0f, 2.0f).Speed(0.01f).ShowIf(&IsDynamic);
	c.Field<&RigidBody2DComponent::angularDamping>("AngularDamping", "How quickly the body's spin slows down")
		.Range(0.0f, 1.0f).Speed(0.01f).ShowIf(&IsDynamic);
	c.Field<&RigidBody2DComponent::linearDamping>("LinearDamping", "How quickly the body's movement slows down")
		.Range(0.0f, 1.0f).Speed(0.01f).ShowIf(&IsDynamic);
	c.Field<&RigidBody2DComponent::interpolate>("Interpolate",
		"Draw the body between physics steps so it moves smoothly, up to one step behind; off draws it where physics last put it")
		.ShowIf(&IsMoving);

	c.OnChanged(&ApplyToBody);
}
