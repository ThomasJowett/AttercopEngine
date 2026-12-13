#pragma once

#include "Physics/PhysicsHandle.h"

#include "math/Vector2f.h"
#include "Physics/CollisionLayers.h"
#include "Reflection/ReflectionFwd.h"
#include "Core/core.h"

#include <cstdint>

class PhysicsMaterial;

struct CircleCollider2DComponent
{
  Vector2f offset = { 0.0f,0.0f };

  float radius = 0.5f;

  bool isTrigger = false;
  uint16_t layer = CollisionLayers::s_DefaultLayer;
  uint16_t mask = CollisionLayers::s_Everything;

  Ref<PhysicsMaterial> physicsMaterial;

  // The body in the scene's physics world, while the scene runs
  OwnedPhysicsHandle<PhysicsBodyHandle> runtimeBody;

  CircleCollider2DComponent() = default;

  static void Describe(Reflection::Builder<CircleCollider2DComponent>& c);
};