#include "WorldTransformSystem.h"

#include "Logging/Instrumentor.h"
#include "Scene/Scene.h"
#include "Scene/SceneGraph.h"

void WorldTransformSystem::OnFixedUpdate()
{
	PROFILE_SCOPE("WorldTransformSystem::OnFixedUpdate");
	SceneGraph::UpdateWorldTransforms(m_Scene.GetRegistry());
}
