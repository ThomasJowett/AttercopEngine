#pragma once

#include "Scene/Systems/SceneSystem.h"

class Scene;

// Advances animated sprites, then sends the animation events they fired to their scripts
class AnimationSystem : public SceneSystem
{
public:
	explicit AnimationSystem(Scene& scene) : SceneSystem(scene) {}

	void OnUpdate(float deltaTime) override;
};
