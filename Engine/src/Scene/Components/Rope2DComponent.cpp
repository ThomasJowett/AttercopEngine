#include "Rope2DComponent.h"

#include "Physics/PhysicsEngine2D.h"
#include "Reflection/Describe.h"
#include "Scene/Components/Joint2DReflection.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scripting/Lua/LuaBindings.h"

#include <algorithm>
#include <cmath>
#include <vector>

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

std::vector<Vector2f> Rope2DComponent::Lay(const Vector2f& start, const Vector2f& end, float length, int segments, Vector2f down)
{
	segments = std::max(segments, 1);
	std::vector<Vector2f> points(segments + 1);
	const Vector2f span = end - start;
	const float distance = std::sqrt(span.x * span.x + span.y * span.y);
	const Vector2f along = distance > 1e-6f ? span * (1.0f / distance) : Vector2f(1.0f, 0.0f);
	// Straight, as far as it reaches
	if (length <= distance + 0.005f)
	{
		for (int i = 0; i <= segments; ++i)
			points[i] = start + along * (length * (float)i / segments);
		return points;
	}

	// Sags across the span, so a rope hanging straight down bows to the side
	const float downLength = std::sqrt(down.x * down.x + down.y * down.y);
	down = downLength > 1e-6f ? down * (1.0f / downLength) : Vector2f(0.0f, -1.0f);
	Vector2f sag = down - along * (down.x * along.x + down.y * along.y);
	const float sagLength = std::sqrt(sag.x * sag.x + sag.y * sag.y);
	sag = sagLength >= 0.1f ? sag * (1.0f / sagLength) : Vector2f(-along.y, along.x);

	const int samples = std::max(64, segments * 4);
	auto pointAt = [&](float t, float depth) { return start + span * t + sag * (4.0f * depth * t * (1.0f - t)); };
	auto distanceBetween = [](const Vector2f& a, const Vector2f& b) { return std::hypot(b.x - a.x, b.y - a.y); };
	auto curveLength = [&](float depth)
		{
			float total = 0.0f;
			for (int i = 0; i < samples; ++i)
				total += distanceBetween(pointAt((float)i / samples, depth), pointAt((float)(i + 1) / samples, depth));
			return total;
		};

	// The depth whose parabola is the rope's length
	float low = 0.0f;
	float high = length;
	for (int i = 0; i < 40; ++i)
	{
		const float middle = 0.5f * (low + high);
		if (curveLength(middle) < length)
			low = middle;
		else
			high = middle;
	}
	const float depth = 0.5f * (low + high);

	// Walks the curve, placing a point at every segment's length along it
	const float segmentLength = length / segments;
	points[0] = start;
	int placed = 1;
	float walked = 0.0f;
	Vector2f previous = start;
	for (int i = 1; i <= samples && placed < segments; ++i)
	{
		const Vector2f next = pointAt((float)i / samples, depth);
		const float step = distanceBetween(previous, next);
		while (placed < segments && walked + step >= placed * segmentLength)
		{
			const float t = step > 0.0f ? (placed * segmentLength - walked) / step : 0.0f;
			points[placed++] = previous + (next - previous) * t;
		}
		walked += step;
		previous = next;
	}
	for (; placed <= segments; ++placed)
		points[placed] = end;
	return points;
}

namespace Rope2DComponentReflection
{
	bool IsTied(const Rope2DComponent& c) { return !c.freeEnd; }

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
		.RequiresAny<RigidBody2DComponent, TilemapComponent>().ShowIf(&IsTied).OnChanged(&Rebuild);
	c.Field<&Self::anchor>("Anchor", "Where the rope is tied to this body, in this entity's local space")
		.Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::collideConnected>("CollideConnected", "Whether the rope collides with the two bodies it's tied to")
		.OnChanged(&Rebuild);
	c.Field<&Self::connectedAnchor>("ConnectedAnchor",
		"Where the other end is tied, in the connected body's local space, or in the world when tied to the world; with FreeEnd, the point in this entity's local space the rope is laid towards")
		.Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::freeEnd>("FreeEnd",
		"Whether the far end hangs loose instead of being tied to ConnectedEntity, which is then unused")
		.OnChanged(&Rebuild);
	c.Field<&Self::length>("Length", "How long the rope is, in world units; 0 is the anchors' distance when the rope is made")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::segments>("Segments", "How many bodies the rope is made of; more bend more smoothly but cost more")
		.Range(1.0f, 1000.0f).OnChanged(&Rebuild);
	c.Field<&Self::width>("Width", "How thick the rope is, drawn and colliding, in world units")
		.Range(0.001f, 100.0f).Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::density>("Density", "The mass of each square unit of rope, in kilograms")
		.Range(0.0f, 1000.0f).Speed(0.01f).OnChanged(&Rebuild);
	c.Field<&Self::colour>("Colour", "The rope's colour, multiplied over its texture");
	c.Field<&Self::texture>("Texture", "Drawn along the rope, its height fitted to the width; none draws a plain line");
}
