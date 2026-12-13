#pragma once

#include "math/Vector2f.h"

#include <vector>
#include <cstdint>
#include "Physics/CollisionLayers.h"
#include "Physics/PhysicsHandle.h"
#include "Reflection/ReflectionFwd.h"
#include "Core/core.h"

class PhysicsMaterial;

struct PolygonCollider2DComponent
{
	std::vector<Vector2f> vertices = 
	{
		{0.0f, 1.0f},
		{-0.9510565f, 0.309017f},
		{-0.5877852f, -0.8090171f},
		{0.5877854f,-0.8090169f},
		{0.9510565f, 0.3090171f}
	};

	Vector2f offset;
	bool isTrigger = false;
	uint16_t layer = CollisionLayers::s_DefaultLayer;
	uint16_t mask = CollisionLayers::s_Everything;

	Ref<PhysicsMaterial> physicsMaterial;

	// The body in the scene's physics world, while the scene runs
	OwnedPhysicsHandle<PhysicsBodyHandle> runtimeBody;

	PolygonCollider2DComponent() = default;
	static void Describe(Reflection::Builder<PolygonCollider2DComponent>& c);
};
