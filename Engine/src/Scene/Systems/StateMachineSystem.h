#pragma once

#include "Scene/Systems/SceneSystem.h"

#include <vector>

class Entity;
class Scene;

// Binds state machines to their entities and updates them each frame
class StateMachineSystem : public SceneSystem
{
public:
	explicit StateMachineSystem(Scene& scene) : SceneSystem(scene) {}

	void OnRuntimeStart() override;
	void OnEntitiesAdded(const std::vector<Entity>& roots) override;

	void OnUpdate(float deltaTime) override;
};
