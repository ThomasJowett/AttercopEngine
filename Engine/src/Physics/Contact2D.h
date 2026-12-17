#pragma once

#include "EnTT/entt.hpp"
#include "math/Vector2f.h"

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
	// Made while the entity's script listened for contacts, so the script is sent its contacts
	bool reportsContacts = false;
};

// The world's contacts, keyed by the pair of shapes and indexed by entity. A contact that ends stays until
// RemoveEnded, so its end can still be sent. A solid contact's begin is only sent once a step first collides it,
// so one a one-way tile turns off before then is never sent
class ContactMap2D
{
public:
	// A sensor's contact begins at once; a solid one waits for SetEnabled
	void Begin(const ContactShape& a, const ContactShape& b, bool solid);
	void End(uint32_t shapeA, uint32_t shapeB);
	// Sets a contact's normal and point
	void Update(uint32_t shapeA, uint32_t shapeB, Vector2f normal, Vector2f point);
	// Whether a solid contact collides this step; the first time it does, it begins
	void SetEnabled(uint32_t shapeA, uint32_t shapeB, bool enabled);
	// Whether the entity has a colliding contact whose normal, pointing out of the other shape, is at least minDot
	// along up
	bool HasSupport(entt::entity entity, Vector2f up, float minDot) const;
	// The entity's body and its shapes are going: ends their contacts at once
	void OnBodyDestroyed(entt::entity entity);
	void RemoveEnded();

	bool Empty() const { return m_Count == 0; }

	// Sends each side that reports contacts, if its entity can receive them, the begins in the order they were
	// reported, if the other entity exists, then the end of each one that began
	template<typename CanReceive, typename Exists, typename OnBegin, typename OnEnd>
	void Dispatch(CanReceive canReceive, Exists exists, OnBegin onBegin, OnEnd onEnd);

private:
	struct Side
	{
		ContactShape shape;
		// Cleared when the shape is destroyed
		bool live = true;
		bool beginSent = false;
		bool endSent = false;
	};

	struct Record
	{
		Contact2D contact;
		Side sides[2];
		bool solid = true;
		// Collided in the last step that updated it
		bool enabled = false;
		bool begun = false;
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
	// Begun since the last dispatch, in the order they were reported
	std::vector<uint32_t> m_Begun;
	std::vector<uint32_t> m_Ended;
};

template<typename CanReceive, typename Exists, typename OnBegin, typename OnEnd>
void ContactMap2D::Dispatch(CanReceive canReceive, Exists exists, OnBegin onBegin, OnEnd onEnd)
{
	std::vector<uint32_t> begun;
	begun.swap(m_Begun);
	for (uint32_t id : begun)
	{
		for (int own = 0; own < 2; ++own)
		{
			Side& side = m_Records[id].sides[own];
			const entt::entity self = side.shape.entity;
			const entt::entity other = m_Records[id].sides[1 - own].shape.entity;
			if (!side.live || !side.shape.reportsContacts || side.beginSent || !canReceive(self) || !exists(other))
				continue;
			side.beginSent = true;
			const Contact2D& contact = m_Records[id].contact;
			onBegin(self, other, own == 0 ? contact.normal : contact.normal * -1.0f, contact.point);
		}
	}

	// By index, as the callbacks may end more
	for (size_t i = 0; i < m_Ended.size(); ++i)
	{
		const uint32_t id = m_Ended[i];
		for (int own = 0; own < 2; ++own)
		{
			Side& side = m_Records[id].sides[own];
			if (!side.live || !side.beginSent || side.endSent || !canReceive(side.shape.entity))
				continue;
			side.endSent = true;
			onEnd(side.shape.entity, m_Records[id].sides[1 - own].shape.entity);
		}
	}
}
