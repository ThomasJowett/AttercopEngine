#pragma once

#include <vector>

class Entity;
class Scene;

// One part of a running scene's update; the scene creates its systems and runs them in a fixed order
class SceneSystem
{
public:
	explicit SceneSystem(Scene& scene) : m_Scene(scene) {}
	virtual ~SceneSystem() = default;

	SceneSystem(const SceneSystem&) = delete;
	SceneSystem& operator=(const SceneSystem&) = delete;

	virtual void OnRuntimeStart() {}
	// Roots instantiated while running, each with everything below it
	virtual void OnEntitiesAdded(const std::vector<Entity>& roots) {}
	virtual void OnRuntimeStop() {}

	// Called once per frame
	virtual void OnUpdate(float deltaTime) {}
	// Called 100 times a second
	virtual void OnFixedUpdate() {}

protected:
	// The roots, then everything below them
	static std::vector<Entity> WithDescendants(const std::vector<Entity>& roots);

	Scene& m_Scene;
};
