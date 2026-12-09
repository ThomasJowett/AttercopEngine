#pragma once

#include "Scene/Entity.h"
#include "math/Vector2f.h"

// What a ray cast hit first, in world space
struct HitResult2D
{
	bool hit = false;
	Entity entity;
	Vector2f hitPoint;
	Vector2f hitNormal;

	operator bool() const { return hit; }
};
