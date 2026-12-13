#pragma once

#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

class Scene;

struct WeldJoint2DComponent : Joint2D
{
	float damping = 0.0f;
	float stiffness = 0.0f;

	// The force the joint pushes this body with in the last step; zero without a joint
	Vector2f GetReactionForce(Scene& scene);

	static void Describe(Reflection::Builder<WeldJoint2DComponent>& c);
};
