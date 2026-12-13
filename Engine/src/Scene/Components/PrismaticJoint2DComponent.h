#pragma once

#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

// Lets this body slide along an axis relative to the connected body, without turning
struct PrismaticJoint2DComponent : Joint2D
{
	// In this entity's local space
	Vector2f axis = Vector2f(1.0f, 0.0f);
	bool enableLimit = false;
	float lowerTranslation = 0.0f;
	float upperTranslation = 0.0f;
	bool enableMotor = false;
	// Units per second
	float motorSpeed = 0.0f;
	float maxMotorForce = 0.0f;

	// How far this body has slid along the axis since the joint was made
	float GetJointTranslation(Scene& scene);
	float GetJointSpeed(Scene& scene);
	Vector2f GetReactionForce(Scene& scene);

	static void Describe(Reflection::Builder<PrismaticJoint2DComponent>& c);
};
