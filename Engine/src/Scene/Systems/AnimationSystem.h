#pragma once

#include "Scene/Systems/SceneSystem.h"

class Scene;

// Advances animated sprites and tilemaps, then sends the animation events sprites fired to their scripts
class AnimationSystem : public SceneSystem
{
public:
	explicit AnimationSystem(Scene& scene) : SceneSystem(scene) {}

	void OnUpdate(float deltaTime) override;
};
