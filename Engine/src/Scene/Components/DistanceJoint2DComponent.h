#pragma once

#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

// Keeps a point on this body a set distance from a point on the connected body, rigidly or as a spring
struct DistanceJoint2DComponent : Joint2D
{
	// In the connected entity's local space, or in the world when joined to the world
	Vector2f connectedAnchor;
	// 0 takes the anchors' distance when the joint is made
	float length = 0.0f;
	// With no spring, the anchors are free between these; both 0 holds them at length
	float minLength = 0.0f;
	// 0 is no maximum
	float maxLength = 0.0f;
	// Spring frequency in hertz; 0 is no spring
	float frequency = 0.0f;
	float dampingRatio = 0.0f;

	Vector2f GetReactionForce(Scene& scene);

	static void Describe(Reflection::Builder<DistanceJoint2DComponent>& c);
};
