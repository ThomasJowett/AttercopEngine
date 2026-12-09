#include "PhysicsSyncSystem.h"

#include "Logging/Instrumentor.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"

void PhysicsSyncSystem::OnFixedUpdate()
{
	PROFILE_SCOPE("PhysicsSyncSystem::OnFixedUpdate");
	if (PhysicsEngine2D* physics = m_Scene.GetSystem<PhysicsSystem>().GetEngine())
		physics->RemoveOldContacts();
}
