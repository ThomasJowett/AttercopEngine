#include "Rope2DComponent.h"

#include "Physics/PhysicsEngine2D.h"
#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scripting/Lua/LuaBindings.h"

std::vector<std::vector<Vector2f>> Rope2DComponent::GetPoints(Scene& scene)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	return physics ? physics->GetRopePoints(runtimeRope) : std::vector<std::vector<Vector2f>>();
}

bool Rope2DComponent::Cut(Scene& scene, int segment)
{
	PhysicsEngine2D* physics = Joint2DReflection::Physics(scene);
	return physics && physics->CutRope(runtimeRope, segment);
}

namespace Rope2DComponentReflection
{
	void Rebuild(Entity entity, Rope2DComponent&)
	{
		if (PhysicsEngine2D* physics = Joint2DReflection::Physics(*entity.GetScene()))
			physics->RebuildRope(entity);
	}

	REFLECT_LUA_BEGIN(Rope2DComponent)
		REFLECT_LUA_SCENE_FUNCTION_CUSTOM("GetPoints", "A table of the rope's pieces from this entity's end, each a table of the Vec2 points between its segments; one piece until it's cut, and none until the rope is made",
			[](Self& c, Scene& scene) { return sol::nested<std::vector<std::vector<Vector2f>>>(c.GetPoints(scene)); })
		REFLECT_LUA_SCENE_FUNCTION_CUSTOM("Cut", "Cut the rope after a segment, counting from 1 at this entity's end; 0 frees it from this body and Segments from the connected end. False if there's nothing there to cut",
			[](Self& c, Scene& scene, int segment) { return c.Cut(scene, segment); })
	REFLECT_LUA_END()
}

void Rope2DComponent::Describe(Reflection::Builder<Rope2DComponent>& c)
{
	using namespace Rope2DComponentReflection;
	using Self = Rope2DComponent;
	c.LuaFunctions(&Rope2DComponentReflection::RegisterLuaFunctions);

	c.Name("Rope2D").Category("Physics 2D")
		.Description("A rope of small bodies joined end to end, from the entity's body to the connected entity's, or its parent's, or a point in the world");

	c.Field<&Self::connectedEntity>("ConnectedEntity", "The body the rope's other end is tied to. Empty ties it to the parent, or to a point in the world if it has none")
		.RequiresAny<RigidBody2DComponent, TilemapComponent>().OnChanged(&Rebuild);
	c.Field<&Self::anchor>("Anchor", "Where the rope is tied to this body, in this entity's local space")
		.Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::collideConnected>("CollideConnected", "Whether the rope collides with the two bodies it's tied to")
		.OnChanged(&Rebuild);
	c.Field<&Self::connectedAnchor>("ConnectedAnchor",
		"Where the other end is tied, in the connected body's local space, or in the world when tied to the world")
		.Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::freeEnd>("FreeEnd",
		"Whether the far end hangs loose instead of being tied; the rope is laid from the anchor towards where it would be tied")
		.OnChanged(&Rebuild);
	c.Field<&Self::length>("Length", "How long the rope is; 0 is the anchors' distance when the rope is made")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::segments>("Segments", "How many bodies the rope is made of; more bend more smoothly but cost more")
		.Range(1.0f, 1000.0f).OnChanged(&Rebuild);
	c.Field<&Self::width>("Width", "How thick the rope is, drawn and colliding")
		.Range(0.001f, 100.0f).Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::density>("Density", "The mass of each square unit of rope")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::colour>("Colour", "The rope's colour, multiplied over its texture");
	c.Field<&Self::texture>("Texture", "Drawn along the rope, its height fitted to the width; none draws a plain line");
}
