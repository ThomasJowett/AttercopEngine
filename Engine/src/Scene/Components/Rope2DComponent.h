#pragma once

#include "Asset/Texture.h"
#include "Core/Colour.h"
#include "Core/core.h"
#include "Physics/PhysicsHandle.h"
#include "Scene/Components/Joint2D.h"
#include "math/Vector2f.h"
#include "Reflection/ReflectionFwd.h"

#include <vector>

class Scene;

// A rope of small bodies joined end to end, from this entity's body to the connected entity's, or its parent's, or a
// fixed point in the world. The physics world owns the bodies, so they aren't entities
struct Rope2DComponent : Joint2D
{
	// In the connected entity's local space, or in the world when joined to the world; with a free end, the point
	// in this entity's local space the rope is laid towards
	Vector2f connectedAnchor;
	// 0 is the anchors' distance when the rope is made
	float length = 5.0f;
	int segments = 20;
	float width = 0.1f;
	float density = 1.0f;
	// Ties only this entity's end, leaving the connected entity unused; the rest hangs loose
	bool freeEnd = false;
	Colour colour{ 1.0f, 1.0f, 1.0f, 1.0f };
	// Repeats along the rope, its height fitted to the width
	Ref<Texture2D> texture;

	// The rope in the scene's physics world, while the scene runs
	OwnedPhysicsHandle<PhysicsRopeHandle> runtimeRope;

	// Each piece of the rope from this entity's end, as the points between its segments; one piece until it's cut
	std::vector<std::vector<Vector2f>> GetPoints(Scene& scene);
	// Cuts the rope after this segment, counting from 1 at this entity's end; 0 frees it from this body and Segments
	// from the connected end. False if it's out of range, already cut or the rope isn't made
	bool Cut(Scene& scene, int segment);

	// Points evenly along a rope of this length from start towards end, sagging along down where it's longer than
	// their distance, and stopping short of end where it's shorter
	static std::vector<Vector2f> Lay(const Vector2f& start, const Vector2f& end, float length, int segments, Vector2f down);

	static void Describe(Reflection::Builder<Rope2DComponent>& c);
};
