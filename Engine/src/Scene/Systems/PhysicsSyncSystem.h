#pragma once

#include "Scene/Systems/SceneSystem.h"

class Scene;

// Ends each fixed step: drops the contacts that ended, once scripts have had them
class PhysicsSyncSystem : public SceneSystem
{
public:
	explicit PhysicsSyncSystem(Scene& scene) : SceneSystem(scene) {}

	void OnFixedUpdate() override;
};
