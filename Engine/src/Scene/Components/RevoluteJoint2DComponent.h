#pragma once

#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

// Pins this body to the connected body at the anchor, leaving it free to turn
struct RevoluteJoint2DComponent : Joint2D
{
	bool enableLimit = false;
	// Radians, from the bodies' angle when the joint is made
	float lowerAngle = 0.0f;
	float upperAngle = 0.0f;
	bool enableMotor = false;
	// Radians per second
	float motorSpeed = 0.0f;
	float maxMotorTorque = 0.0f;

	// This body's angle relative to the connected body, in radians from where the joint was made
	float GetJointAngle(Scene& scene);
	// Radians per second
	float GetJointSpeed(Scene& scene);
	Vector2f GetReactionForce(Scene& scene);

	static void Describe(Reflection::Builder<RevoluteJoint2DComponent>& c);
};
