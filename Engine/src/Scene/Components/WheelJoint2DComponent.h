#pragma once

#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

// A wheel: this body turns freely about the anchor and moves along a sprung axis on the connected body
struct WheelJoint2DComponent : Joint2D
{
	// The suspension's direction, in this entity's local space
	Vector2f axis = Vector2f(1.0f, 0.0f);
	// Suspension spring frequency in hertz; 0 leaves the axis free
	float frequency = 0.0f;
	float dampingRatio = 0.0f;
	bool enableLimit = false;
	float lowerTranslation = 0.0f;
	float upperTranslation = 0.0f;
	bool enableMotor = false;
	// Radians per second
	float motorSpeed = 0.0f;
	float maxMotorTorque = 0.0f;

	// How far the wheel has moved along the axis since the joint was made
	float GetJointTranslation(Scene& scene);
	// Along the axis, in units per second
	float GetJointSpeed(Scene& scene);
	Vector2f GetReactionForce(Scene& scene);

	static void Describe(Reflection::Builder<WheelJoint2DComponent>& c);
};
