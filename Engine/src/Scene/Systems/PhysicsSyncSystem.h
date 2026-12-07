#pragma once

#include "Scene/Systems/SceneSystem.h"

class Scene;

// Ends each fixed step: drops the contacts that ended, then moves every Box2D body to its transform
class PhysicsSyncSystem : public SceneSystem
{
public:
	explicit PhysicsSyncSystem(Scene& scene) : SceneSystem(scene) {}

	void OnFixedUpdate() override;
};
