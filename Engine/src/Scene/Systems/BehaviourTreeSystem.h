#pragma once

#include "Scene/Systems/SceneSystem.h"

#include <vector>

class Entity;
class Scene;

// Binds behaviour trees to their entities and ticks them each frame
class BehaviourTreeSystem : public SceneSystem
{
public:
	explicit BehaviourTreeSystem(Scene& scene) : SceneSystem(scene) {}

	void OnRuntimeStart() override;
	void OnEntitiesAdded(const std::vector<Entity>& roots) override;

	void OnUpdate(float deltaTime) override;
};
