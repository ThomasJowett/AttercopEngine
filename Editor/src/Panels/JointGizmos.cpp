#include "JointGizmos.h"

#include "Physics/JointComponents.h"
#include "Physics/PhysicsEngine2D.h"
#include "Renderer/Renderer2D.h"
#include "Scene/Components/HierarchyComponent.h"
#include "Scene/Components/Joint2D.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/Rope2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Matrix.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Helpers for DrawJointGizmos
namespace JointGizmoDrawing
{
	const Colour anchorColour(1.0f, 0.55f, 0.1f, 1.0f);
	const Colour connectedColour(0.3f, 0.6f, 1.0f, 1.0f);
	const Colour jointLineColour(0.5f, 0.8f, 0.8f, 1.0f);
	const Colour limitColour(0.9f, 0.9f, 0.3f, 1.0f);
	const Colour freeAxisColour(0.5f, 0.5f, 0.5f, 1.0f);
	constexpr float dotPixels = 8.0f;
	// In world units
	constexpr float gizmoRadius = 0.5f;

	// What one joint is drawn with
	struct Gizmo
	{
		Entity entity;
		const Joint2D& joint;
		PhysicsEngine2D* physics;
		int entityId;
		float z;
		Matrix4x4 world;
		// Where the joint holds this body and the connected one, in the world
		Vector2f anchor;
		Vector2f connectedAnchor;
		// Read from the joint in the physics world, while the scene runs
		bool live = false;
	};

	Vector3f At(const Gizmo& gizmo, const Vector2f& point) { return Vector3f(point.x, point.y, gizmo.z); }

	void Line(const Gizmo& gizmo, const Vector2f& from, const Vector2f& to, const Colour& colour)
	{
		Renderer2D::DrawHairLine(At(gizmo, from), At(gizmo, to), colour, gizmo.entityId);
	}

	void Dot(const Gizmo& gizmo, const Vector2f& point, const Colour& colour)
	{
		const Vector3f at = At(gizmo, point);
		Renderer2D::DrawLine(at, at, dotPixels, colour, Renderer2D::LineWidth::Pixels, gizmo.entityId);
	}

	Vector2f Direction(float angle) { return Vector2f(std::cos(angle), std::sin(angle)); }

	// Anticlockwise from one angle to the other, in radians
	void Arc(const Gizmo& gizmo, const Vector2f& centre, float from, float to, const Colour& colour)
	{
		constexpr int segments = 24;
		Vector2f previous = centre + Direction(from) * gizmoRadius;
		for (int i = 1; i <= segments; ++i)
		{
			const Vector2f next = centre + Direction(from + (to - from) * (float)i / segments) * gizmoRadius;
			Line(gizmo, previous, next, colour);
			previous = next;
		}
	}

	// The entity whose body the joint holds this one to, or none for the world
	Entity FindConnected(Entity entity, const Joint2D& joint)
	{
		Scene* scene = entity.GetScene();
		if (joint.connectedEntity.IsSet())
			return joint.connectedEntity.Resolve(scene);

		// The parent the joint was made with while it exists, else the current one
		entt::entity parent = joint.parent;
		if (!joint.joint)
		{
			const HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();
			parent = hierarchyComp ? hierarchyComp->parent : entt::null;
		}
		entt::registry& registry = scene->GetRegistry();
		if (parent == entt::null || !registry.valid(parent) || !registry.any_of<RigidBody2DComponent, TilemapComponent>(parent))
			return Entity();
		return Entity(parent, scene);
	}

	Vector2f Origin(Entity entity) { return Vector2f(entity.GetComponent<TransformComponent>().GetWorldMatrix().ExtractTranslation()); }

	// The angle of the entity's local x axis in the world
	float XAxisAngle(const Gizmo& gizmo) { return std::atan2(gizmo.world(1, 0), gizmo.world(0, 0)); }

	bool Mirrored(const Gizmo& gizmo)
	{
		if (gizmo.live)
			return gizmo.joint.mirrored;
		return gizmo.world(0, 0) * gizmo.world(1, 1) - gizmo.world(1, 0) * gizmo.world(0, 1) < 0.0f;
	}

	// Lower first, turned the other way for a mirrored body, as the physics world does
	std::pair<float, float> Range(float lower, float upper, bool mirrored = false)
	{
		if (lower > upper)
			std::swap(lower, upper);
		if (mirrored)
			return { -upper, -lower };
		return { lower, upper };
	}

	// The entity whose body the joint holds this one to; a target joint pulls towards a point in the world
	template<typename T>
	Entity ConnectedEntity(Entity entity, const T& joint) { return FindConnected(entity, joint); }
	Entity ConnectedEntity(Entity, const TargetJoint2DComponent&) { return Entity(); }
	Entity ConnectedEntity(Entity entity, const Rope2DComponent& rope) { return rope.freeEnd ? Entity() : FindConnected(entity, rope); }

	// Whether the connected anchor is in this entity's space, as a free rope end's is
	template<typename T>
	bool ConnectedAnchorIsOwn(const T&) { return false; }
	bool ConnectedAnchorIsOwn(const Rope2DComponent& rope) { return rope.freeEnd; }

	// Lines from each body to its anchor and between the anchors, and a dot on each anchor
	void DrawAnchors(const Gizmo& gizmo, Entity connected)
	{
		Line(gizmo, Origin(gizmo.entity), gizmo.anchor, jointLineColour);
		if (connected)
			Line(gizmo, Origin(connected), gizmo.connectedAnchor, jointLineColour);
		Line(gizmo, gizmo.anchor, gizmo.connectedAnchor, jointLineColour);
		Dot(gizmo, gizmo.connectedAnchor, connectedColour);
		Dot(gizmo, gizmo.anchor, anchorColour);
	}

	// The axis through the connected anchor, between the limits if they're on
	void DrawAxis(const Gizmo& gizmo, const Vector2f& localAxis, bool enableLimit, float lower, float upper)
	{
		Vector2f axis;
		if (!gizmo.physics || !gizmo.physics->GetJointAxis(gizmo.joint.joint, axis))
		{
			const Vector3f origin = gizmo.world * Vector3f();
			axis = Vector2f(gizmo.world * Vector3f(localAxis.x, localAxis.y, 0.0f) - origin);
		}
		axis = axis.GetNormalized();
		if (axis.SqrMagnitude() == 0.0f)
			axis = Direction(XAxisAngle(gizmo));

		const Vector2f& origin = gizmo.connectedAnchor;
		if (!enableLimit)
		{
			Line(gizmo, origin - axis, origin + axis, freeAxisColour);
			return;
		}
		const auto [low, high] = Range(lower, upper);
		const Vector2f across = Vector2f(-axis.y, axis.x) * (gizmoRadius * 0.5f);
		const Vector2f lowPoint = origin + axis * low;
		const Vector2f highPoint = origin + axis * high;
		Line(gizmo, lowPoint, highPoint, limitColour);
		Line(gizmo, lowPoint - across, lowPoint + across, limitColour);
		Line(gizmo, highPoint - across, highPoint + across, limitColour);
	}

	void DrawExtras(const Gizmo&, const WeldJoint2DComponent&) {}
	void DrawExtras(const Gizmo&, const DistanceJoint2DComponent&) {}
	void DrawExtras(const Gizmo&, const Rope2DComponent&) {}

	// The body's angle, and the arc it can turn through if the limits are on
	void DrawExtras(const Gizmo& gizmo, const RevoluteJoint2DComponent& revolute)
	{
		const float angle = XAxisAngle(gizmo);
		Line(gizmo, gizmo.anchor, gizmo.anchor + Direction(angle) * gizmoRadius, anchorColour);
		if (!revolute.enableLimit)
			return;

		// The physics world measures from the angle the joint was made at
		const float zero = angle - (gizmo.live ? gizmo.physics->GetJointAngle(revolute.joint) : 0.0f);
		const auto [low, high] = Range(revolute.lowerAngle, revolute.upperAngle, Mirrored(gizmo));
		Arc(gizmo, gizmo.anchor, zero + low, zero + high, limitColour);
		Line(gizmo, gizmo.anchor, gizmo.anchor + Direction(zero + low) * gizmoRadius, limitColour);
		Line(gizmo, gizmo.anchor, gizmo.anchor + Direction(zero + high) * gizmoRadius, limitColour);
	}

	void DrawExtras(const Gizmo& gizmo, const PrismaticJoint2DComponent& prismatic)
	{
		DrawAxis(gizmo, prismatic.axis, prismatic.enableLimit, prismatic.lowerTranslation, prismatic.upperTranslation);
	}

	void DrawExtras(const Gizmo& gizmo, const WheelJoint2DComponent& wheel)
	{
		DrawAxis(gizmo, wheel.axis, wheel.enableLimit, wheel.lowerTranslation, wheel.upperTranslation);
	}

	// A cross on the target
	void DrawExtras(const Gizmo& gizmo, const TargetJoint2DComponent&)
	{
		const float size = gizmoRadius * 0.5f;
		Line(gizmo, gizmo.connectedAnchor - Vector2f(size, 0.0f), gizmo.connectedAnchor + Vector2f(size, 0.0f), connectedColour);
		Line(gizmo, gizmo.connectedAnchor - Vector2f(0.0f, size), gizmo.connectedAnchor + Vector2f(0.0f, size), connectedColour);
	}

	// The distance joint's and rope's own point on the connected body; the others share the anchor
	bool ConnectedAnchor(const WeldJoint2DComponent&, Vector2f&) { return false; }
	bool ConnectedAnchor(const RevoluteJoint2DComponent&, Vector2f&) { return false; }
	bool ConnectedAnchor(const PrismaticJoint2DComponent&, Vector2f&) { return false; }
	bool ConnectedAnchor(const WheelJoint2DComponent&, Vector2f&) { return false; }
	bool ConnectedAnchor(const DistanceJoint2DComponent& distance, Vector2f& local)
	{
		local = distance.connectedAnchor;
		return true;
	}
	bool ConnectedAnchor(const Rope2DComponent& rope, Vector2f& local)
	{
		local = rope.connectedAnchor;
		return true;
	}
	// The target, unless it starts at the anchor
	bool ConnectedAnchor(const TargetJoint2DComponent& target, Vector2f& local)
	{
		local = target.target;
		return !target.startAtAnchor;
	}

	template<typename T>
	void DrawJoint(Entity entity, PhysicsEngine2D* physics)
	{
		const T* jointComp = entity.TryGetComponent<T>();
		if (!jointComp)
			return;

		const Matrix4x4& world = entity.GetComponent<TransformComponent>().GetWorldMatrix();
		Gizmo gizmo{ entity, *jointComp, physics, (int)entity.GetHandle(), world.ExtractTranslation().z + 0.001f, world };
		gizmo.live = physics && physics->GetJointAnchors(jointComp->joint, gizmo.anchor, gizmo.connectedAnchor);
		if (!gizmo.live)
		{
			gizmo.anchor = Vector2f(world * Vector3f(jointComp->anchor.x, jointComp->anchor.y, 0.0f));
			gizmo.connectedAnchor = gizmo.anchor;
			Vector2f local;
			if (ConnectedAnchor(*jointComp, local))
			{
				// In this entity's space, the connected entity's, or the world's
				Entity connected = ConnectedEntity(entity, *jointComp);
				if (ConnectedAnchorIsOwn(*jointComp))
					gizmo.connectedAnchor = Vector2f(world * Vector3f(local.x, local.y, 0.0f));
				else
					gizmo.connectedAnchor = connected
						? Vector2f(connected.GetComponent<TransformComponent>().GetWorldMatrix() * Vector3f(local.x, local.y, 0.0f))
						: local;
			}
		}

		DrawAnchors(gizmo, ConnectedEntity(entity, *jointComp));
		DrawExtras(gizmo, *jointComp);
	}
}

void DrawJointGizmos(Entity entity)
{
	using namespace JointGizmoDrawing;
	if (!entity.HasComponent<TransformComponent>())
		return;
	PhysicsEngine2D* physics = entity.GetScene()->GetSystem<PhysicsSystem>().GetEngine();
	DrawJoint<WeldJoint2DComponent>(entity, physics);
	DrawJoint<DistanceJoint2DComponent>(entity, physics);
	DrawJoint<RevoluteJoint2DComponent>(entity, physics);
	DrawJoint<PrismaticJoint2DComponent>(entity, physics);
	DrawJoint<WheelJoint2DComponent>(entity, physics);
	DrawJoint<TargetJoint2DComponent>(entity, physics);
	DrawJoint<Rope2DComponent>(entity, physics);
}
