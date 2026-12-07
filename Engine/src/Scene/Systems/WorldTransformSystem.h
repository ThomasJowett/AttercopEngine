#pragma once

#include "Scene/Systems/SceneSystem.h"

class Scene;

// Brings world transforms up to date after each physics step
class WorldTransformSystem : public SceneSystem
{
public:
	explicit WorldTransformSystem(Scene& scene) : SceneSystem(scene) {}

	void OnFixedUpdate() override;
};
