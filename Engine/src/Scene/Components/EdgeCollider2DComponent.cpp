#include "EdgeCollider2DComponent.h"

#include "Reflection/Describe.h"
#include "Scripting/Lua/LuaBindings.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "Asset/PhysicsMaterial.h"

namespace EdgeCollider2DComponentReflection
{
	void RebuildBody(Entity entity, EdgeCollider2DComponent&)
	{
		entity.GetScene()->GetSystem<PhysicsSystem>().RebuildBody(entity);
	}
}

namespace EdgeCollider2DComponentReflection
{
	REFLECT_LUA_BEGIN(EdgeCollider2DComponent)
		REFLECT_LUA_COLLISION_FILTER()
	REFLECT_LUA_END()
}

void EdgeCollider2DComponent::Describe(Reflection::Builder<EdgeCollider2DComponent>& c)
{
	c.LuaFunctions(&EdgeCollider2DComponentReflection::RegisterLuaFunctions);
	using namespace EdgeCollider2DComponentReflection;

	c.Name("EdgeCollider2D").Category("Physics 2D")
		.Description("A line of connected edges, such as the outline of terrain. Bodies collide with it from the left, walking from the first point to the last");

	c.Field<&EdgeCollider2DComponent::physicsMaterial>("PhysicsMaterial", "Density, friction and restitution of the edges, or nil for the defaults");
	c.Field<&EdgeCollider2DComponent::offset>("Offset", "Offset of the line from the entity's position");
	c.Field<&EdgeCollider2DComponent::points>("Points", "The line's points, relative to the entity's position. Points left to right make a line solid from above").Item("Point");
	c.Field<&EdgeCollider2DComponent::loop>("Loop", "Whether the last point joins back to the first. Anticlockwise points keep bodies inside, clockwise keep them out");
	c.Field<&EdgeCollider2DComponent::isTrigger>("IsTrigger", "Whether the edges only report bodies crossing them instead of physically blocking");
	c.Layer<&EdgeCollider2DComponent::layer>("Layer", "The collision layer this collider is on");
	c.Mask<&EdgeCollider2DComponent::mask>("Mask", "The collision layers this collider collides with");

	c.OnChanged(&RebuildBody);
}
