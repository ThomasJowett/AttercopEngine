#pragma once

#include "EnTT/entt.hpp"

#include <cstdint>
#include <vector>

// Objects the physics world owns, found by handle; removing one bumps its slot's generation so old handles are refused
template<typename Handle, typename T>
class PhysicsTable
{
public:
	Handle Add(T* object, entt::entity owner)
	{
		uint32_t index;
		if (!m_Free.empty())
		{
			index = m_Free.back();
			m_Free.pop_back();
		}
		else
		{
			index = (uint32_t)m_Slots.size();
			m_Slots.emplace_back();
		}
		Slot& slot = m_Slots[index];
		slot.object = object;
		slot.owner = owner;
		++m_Count;

		Handle handle;
		handle.index = index;
		handle.generation = slot.generation;
		return handle;
	}

	void Remove(const Handle& handle)
	{
		if (!Get(handle))
			return;
		Slot& slot = m_Slots[handle.index];
		slot.object = nullptr;
		slot.owner = entt::null;
		++slot.generation;
		m_Free.push_back(handle.index);
		--m_Count;
	}

	// Null for a null or stale handle
	T* Get(const Handle& handle) const
	{
		if (handle.index >= m_Slots.size())
			return nullptr;
		const Slot& slot = m_Slots[handle.index];
		return slot.generation == handle.generation ? slot.object : nullptr;
	}

	// The live handle in a slot, for an object that stores its slot's index
	Handle At(uint32_t index) const
	{
		Handle handle;
		if (index < m_Slots.size() && m_Slots[index].object)
		{
			handle.index = index;
			handle.generation = m_Slots[index].generation;
		}
		return handle;
	}

	entt::entity GetOwner(const Handle& handle) const
	{
		return Get(handle) ? m_Slots[handle.index].owner : entt::null;
	}

	uint32_t Size() const { return m_Count; }

private:
	struct Slot
	{
		T* object = nullptr;
		entt::entity owner = entt::null;
		// Starts at 1, so a default handle never matches
		uint32_t generation = 1;
	};

	std::vector<Slot> m_Slots;
	std::vector<uint32_t> m_Free;
	uint32_t m_Count = 0;
};
