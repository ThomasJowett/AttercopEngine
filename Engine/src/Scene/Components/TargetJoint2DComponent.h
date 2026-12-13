#pragma once

#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

// Pulls the anchor on this body towards a target point in the world with a spring, like dragging it with the mouse
struct TargetJoint2DComponent : Joint2D
{
	// In the world
	Vector2f target;
	// The target starts where the anchor is, so the body holds still until the target moves
	bool startAtAnchor = true;
	// The most force the spring pulls with, in newtons
	float maxForce = 1000.0f;
	// Spring frequency in hertz
	float frequency = 5.0f;
	float dampingRatio = 0.7f;

	// The target has been set from the anchor, so a rebuilt joint keeps the target it had
	bool targetStarted = false;

	Vector2f GetReactionForce(Scene& scene);

	static void Describe(Reflection::Builder<TargetJoint2DComponent>& c);
};
