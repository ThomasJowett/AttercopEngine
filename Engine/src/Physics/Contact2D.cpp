#include "Contact2D.h"

#include <algorithm>

void ContactMap2D::Begin(const ContactShape& a, const ContactShape& b, bool solid)
{
	// Box2D has one contact per pair, so one still keyed is over
	if (Record* existing = Find(a.id, b.id))
	{
		const uint32_t existingId = (uint32_t)(existing - m_Records.data());
		MarkEnded(existingId);
		Unkey(existingId);
	}

	uint32_t id;
	if (!m_FreeRecords.empty())
	{
		id = m_FreeRecords.back();
		m_FreeRecords.pop_back();
	}
	else
	{
		id = (uint32_t)m_Records.size();
		m_Records.emplace_back();
	}

	Record& record = m_Records[id];
	record = Record();
	record.contact.entityA = a.entity;
	record.contact.entityB = b.entity;
	record.sides[0].shape = a;
	record.sides[1].shape = b;
	record.solid = solid;
	++m_Count;

	m_ByShapes[Key(a.id, b.id)] = id;
	m_ByEntity[a.entity].push_back(id);
	m_ByEntity[b.entity].push_back(id);
	if (!solid)
	{
		record.begun = true;
		m_Begun.push_back(id);
	}
}

void ContactMap2D::End(uint32_t shapeA, uint32_t shapeB)
{
	if (Record* record = Find(shapeA, shapeB))
		MarkEnded((uint32_t)(record - m_Records.data()));
}

void ContactMap2D::Update(uint32_t shapeA, uint32_t shapeB, Vector2f normal, Vector2f point)
{
	if (Record* record = Find(shapeA, shapeB))
	{
		record->contact.normal = normal;
		record->contact.point = point;
	}
}

void ContactMap2D::SetEnabled(uint32_t shapeA, uint32_t shapeB, bool enabled)
{
	Record* record = Find(shapeA, shapeB);
	if (!record)
		return;
	record->enabled = enabled;
	if (enabled && !record->begun)
	{
		record->begun = true;
		m_Begun.push_back((uint32_t)(record - m_Records.data()));
	}
}

bool ContactMap2D::HasSupport(entt::entity entity, Vector2f up, float minDot) const
{
	auto found = m_ByEntity.find(entity);
	if (found == m_ByEntity.end())
		return false;
	for (uint32_t id : found->second)
	{
		const Record& record = m_Records[id];
		if (record.ended || !record.solid || !record.enabled)
			continue;
		// The normal points from A to B, so out of the other shape when this entity is B
		const Vector2f normal = record.sides[1].shape.entity == entity ? record.contact.normal : record.contact.normal * -1.0f;
		if (normal.x * up.x + normal.y * up.y >= minDot)
			return true;
	}
	return false;
}

void ContactMap2D::OnBodyDestroyed(entt::entity entity)
{
	auto found = m_ByEntity.find(entity);
	if (found == m_ByEntity.end())
		return;

	for (uint32_t id : found->second)
	{
		for (Side& side : m_Records[id].sides)
		{
			if (side.shape.entity != entity || !side.live)
				continue;
			side.live = false;
			MarkEnded(id);
			// Its shape's id is free for the next shape made
			Unkey(id);
		}
	}
}

void ContactMap2D::RemoveEnded()
{
	for (uint32_t id : m_Ended)
	{
		m_Begun.erase(std::remove(m_Begun.begin(), m_Begun.end(), id), m_Begun.end());
		Unkey(id);
		for (const Side& side : m_Records[id].sides)
		{
			auto found = m_ByEntity.find(side.shape.entity);
			if (found == m_ByEntity.end())
				continue;
			std::vector<uint32_t>& contacts = found->second;
			auto position = std::find(contacts.begin(), contacts.end(), id);
			if (position != contacts.end())
				contacts.erase(position);
			if (contacts.empty())
				m_ByEntity.erase(found);
		}
		m_FreeRecords.push_back(id);
		--m_Count;
	}
	m_Ended.clear();
}

ContactMap2D::Record* ContactMap2D::Find(uint32_t shapeA, uint32_t shapeB)
{
	auto found = m_ByShapes.find(Key(shapeA, shapeB));
	return found == m_ByShapes.end() ? nullptr : &m_Records[found->second];
}

void ContactMap2D::MarkEnded(uint32_t id)
{
	if (m_Records[id].ended)
		return;
	m_Records[id].ended = true;
	m_Ended.push_back(id);
}

void ContactMap2D::Unkey(uint32_t id)
{
	Record& record = m_Records[id];
	if (!record.keyed)
		return;
	record.keyed = false;
	m_ByShapes.erase(Key(record.sides[0].shape.id, record.sides[1].shape.id));
}
