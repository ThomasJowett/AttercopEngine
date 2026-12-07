#include "SceneSystem.h"

#include "Scene/Entity.h"
#include "Scene/SceneGraph.h"

#include <cstddef>

std::vector<Entity> SceneSystem::WithDescendants(const std::vector<Entity>& roots)
{
	std::vector<Entity> entities = roots;
	for (size_t i = 0; i < entities.size(); ++i)
	{
		std::vector<Entity> children = SceneGraph::GetChildren(entities[i]);
		entities.insert(entities.end(), children.begin(), children.end());
	}
	return entities;
}
