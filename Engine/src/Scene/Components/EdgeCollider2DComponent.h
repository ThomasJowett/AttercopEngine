#pragma once

#include "math/Vector2f.h"

#include <vector>
#include <cstdint>
#include "Physics/CollisionLayers.h"
#include "Physics/PhysicsHandle.h"
#include "Reflection/ReflectionFwd.h"
#include "Core/core.h"

class PhysicsMaterial;

// A line of connected edges, solid on its left walking from the first point to the last
struct EdgeCollider2DComponent
{
	std::vector<Vector2f> points =
	{
		{-1.0f, 0.0f},
		{1.0f, 0.0f}
	};

	Vector2f offset;
	// Joins the last point back to the first
	bool loop = false;
	bool isTrigger = false;
	uint16_t layer = CollisionLayers::s_DefaultLayer;
	uint16_t mask = CollisionLayers::s_Everything;

	Ref<PhysicsMaterial> physicsMaterial;

	// The body in the scene's physics world, while the scene runs
	OwnedPhysicsHandle<PhysicsBodyHandle> runtimeBody;

	EdgeCollider2DComponent() = default;
	static void Describe(Reflection::Builder<EdgeCollider2DComponent>& c);
};
