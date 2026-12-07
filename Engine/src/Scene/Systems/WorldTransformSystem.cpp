#include "WorldTransformSystem.h"

#include "Logging/Instrumentor.h"
#include "Scene/Scene.h"
#include "Scene/SceneGraph.h"

void WorldTransformSystem::OnFixedUpdate()
{
	PROFILE_FUNCTION();
	SceneGraph::UpdateWorldTransforms(m_Scene.GetRegistry());
}
