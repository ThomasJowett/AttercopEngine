#pragma once

#include "EnTT/entt.hpp"
#include "math/Vector2f.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

// Two entities' shapes touching. World space: the normal points from A towards B, and the point is the average of the
// contact points
struct Contact2D
{
	entt::entity entityA = entt::null;
	entt::entity entityB = entt::null;

	Vector2f normal;
	Vector2f point;
};

// One side of a contact: a shape in the physics world's shape table
struct ContactShape
{
	uint32_t id = 0;
	entt::entity entity = entt::null;
	// Made in this order within its body; an entity's contacts are sent in the order of its shapes
	uint32_t order = 0;
	// Made while the entity's script listened for contacts, so the script is sent its contacts
	bool reportsContacts = false;
};

// The world's contacts, keyed by the pair of shapes and indexed by entity. A contact that ends stays until
// RemoveEnded, so its end can still be sent
class ContactMap2D
{
public:
	void Begin(const ContactShape& a, const ContactShape& b);
	void End(uint32_t shapeA, uint32_t shapeB);
	// Sets a contact's normal and point
	void Update(uint32_t shapeA, uint32_t shapeB, Vector2f normal, Vector2f point);
	// The entity's body and its shapes are going: ends their contacts at once
	void OnBodyDestroyed(entt::entity entity);
	void RemoveEnded();

	bool Empty() const { return m_Count == 0; }

	// Sends the entity its contacts, one shape at a time: a begin it hasn't had, if the other entity still exists,
	// then the end of each one that began
	template<typename IsValid, typename OnBegin, typename OnEnd>
	void Dispatch(entt::entity entity, IsValid isValid, OnBegin onBegin, OnEnd onEnd);

private:
	struct Side
	{
		ContactShape shape;
		// Cleared when the shape is destroyed
		bool live = true;
		bool beginSent = false;
	};

	struct Record
	{
		Contact2D contact;
		Side sides[2];
		bool ended = false;
		// Still found by its pair of shapes
		bool keyed = true;
	};

	static uint64_t Key(uint32_t shapeA, uint32_t shapeB) { return ((uint64_t)shapeA << 32) | shapeB; }
	Record* Find(uint32_t shapeA, uint32_t shapeB);
	void MarkEnded(uint32_t id);
	void Unkey(uint32_t id);

	std::vector<Record> m_Records;
	std::vector<uint32_t> m_FreeRecords;
	uint32_t m_Count = 0;

	std::unordered_map<uint64_t, uint32_t> m_ByShapes;
	// Each entity's contacts in the order they began
	std::unordered_map<entt::entity, std::vector<uint32_t>> m_ByEntity;
	std::vector<uint32_t> m_Ended;
};

template<typename IsValid, typename OnBegin, typename OnEnd>
void ContactMap2D::Dispatch(entt::entity entity, IsValid isValid, OnBegin onBegin, OnEnd onEnd)
{
	auto found = m_ByEntity.find(entity);
	if (found == m_ByEntity.end())
		return;

	// Copied, as the callbacks may end contacts
	std::vector<uint32_t> order = found->second;
	auto ownSide = [this, entity](uint32_t id) { return m_Records[id].sides[0].shape.entity == entity ? 0 : 1; };
	std::stable_sort(order.begin(), order.end(), [this, &ownSide](uint32_t a, uint32_t b)
		{
			return m_Records[a].sides[ownSide(a)].shape.order < m_Records[b].sides[ownSide(b)].shape.order;
		});

	for (uint32_t id : order)
	{
		const int own = ownSide(id);
		Side& side = m_Records[id].sides[own];
		if (!side.live || !side.shape.reportsContacts)
			continue;

		const entt::entity other = m_Records[id].sides[1 - own].shape.entity;
		if (!side.beginSent && isValid(other))
		{
			const Contact2D& contact = m_Records[id].contact;
			const Vector2f normal = own == 0 ? contact.normal : contact.normal * -1.0f;
			const Vector2f point = contact.point;
			side.beginSent = true;
			onBegin(other, normal, point);
		}

		// Read again: the begin may have ended it
		if (m_Records[id].ended && m_Records[id].sides[own].beginSent)
			onEnd(other);
	}
}
