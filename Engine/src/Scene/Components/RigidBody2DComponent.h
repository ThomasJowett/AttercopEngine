#pragma once

#include "Physics/PhysicsHandle.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

struct RigidBody2DComponent
{
	enum class BodyType 
	{
		STATIC = 0,
		KINEMATIC = 1,
		DYNAMIC = 2,
	};

	BodyType type = BodyType::STATIC;
	bool fixedRotation = false;
	float gravityScale = 1.0f;
	float angularDamping = 0.0f;
	float linearDamping = 0.0f;
	// Drawn between physics steps, up to one step behind; Dynamic and Kinematic bodies only
	bool interpolate = true;

	// The body in the scene's physics world, while the scene runs
	OwnedPhysicsHandle<PhysicsBodyHandle> runtimeBody;

	RigidBody2DComponent() = default;
	RigidBody2DComponent(BodyType type, bool fixedRotation)
		:type(type), fixedRotation(fixedRotation) {}

	// Each forwards to the body in the scene's physics world, and does nothing (or gives zero) before it exists
	void ApplyImpulse(Scene& scene, Vector2f impulse);
	void ApplyImpulseAtPoint(Scene& scene, Vector2f impulse, Vector2f center);
	void ApplyForce(Scene& scene, Vector2f force);
	void ApplyForceAtPoint(Scene& scene, Vector2f force, Vector2f center);
	void ApplyTorque(Scene& scene, float torque);

	void SetLinearVelocity(Scene& scene, Vector2f velocity);
	Vector2f GetLinearVelocity(Scene& scene);

	// Whether the body stands on something no steeper than maxSlope radians, against the gravity it feels
	bool IsGrounded(Scene& scene, float maxSlope = s_DefaultMaxSlope);
	static constexpr float s_DefaultMaxSlope = 0.7853982f;

	void SetAngularVelocity(Scene& scene, float velocity);
	float GetAngularVelocity(Scene& scene);

	void SetTransform(Scene& scene, const Vector2f& position, const float& angle);
	void GetTransform(Scene& scene, Vector2f& position, float& rotation);

	static void Describe(Reflection::Builder<RigidBody2DComponent>& c);
};