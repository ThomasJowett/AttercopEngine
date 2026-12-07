#pragma once

#include "Scene/Systems/SceneSystem.h"

#include <vector>

class Entity;
class Scene;

// Runs the entities' Lua scripts: OnCreate, OnUpdate with the frame's input actions, and OnFixedUpdate with contacts
class ScriptSystem : public SceneSystem
{
public:
	explicit ScriptSystem(Scene& scene) : SceneSystem(scene) {}

	// Parses every script and calls its OnCreate
	void OnRuntimeStart() override;
	// Parses the scripts; OnCreate waits for their first update
	void OnEntitiesAdded(const std::vector<Entity>& roots) override;
	void OnRuntimeStop() override;

	void OnUpdate(float deltaTime) override;
	void OnFixedUpdate() override;
};
