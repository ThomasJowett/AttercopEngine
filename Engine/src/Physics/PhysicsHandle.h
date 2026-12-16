#pragma once

#include <cstdint>

// An index into the physics world's table plus that slot's generation, so a handle to a destroyed object is refused
template<typename Tag>
struct PhysicsHandle
{
	static constexpr uint32_t s_NullIndex = UINT32_MAX;

	uint32_t index = s_NullIndex;
	uint32_t generation = 0;

	bool IsNull() const { return index == s_NullIndex; }
	explicit operator bool() const { return !IsNull(); }

	bool operator==(const PhysicsHandle& other) const { return index == other.index && generation == other.generation; }
	bool operator!=(const PhysicsHandle& other) const { return !(*this == other); }
};

using PhysicsBodyHandle = PhysicsHandle<struct PhysicsBodyTag>;
using PhysicsJointHandle = PhysicsHandle<struct PhysicsJointTag>;
using PhysicsRopeHandle = PhysicsHandle<struct PhysicsRopeTag>;

// A handle held by one component: a copy of the component starts without one, assigning a copy keeps the
// component's own, and moves transfer it
template<typename Handle>
class OwnedPhysicsHandle
{
public:
	OwnedPhysicsHandle() = default;
	OwnedPhysicsHandle(const OwnedPhysicsHandle&) {}
	OwnedPhysicsHandle& operator=(const OwnedPhysicsHandle&) { return *this; }

	OwnedPhysicsHandle(OwnedPhysicsHandle&& other) noexcept
		: m_Handle(other.m_Handle)
	{
		other.m_Handle = Handle();
	}

	OwnedPhysicsHandle& operator=(OwnedPhysicsHandle&& other) noexcept
	{
		if (this != &other)
		{
			m_Handle = other.m_Handle;
			other.m_Handle = Handle();
		}
		return *this;
	}

	OwnedPhysicsHandle& operator=(const Handle& handle)
	{
		m_Handle = handle;
		return *this;
	}

	const Handle& Get() const { return m_Handle; }
	operator const Handle&() const { return m_Handle; }
	explicit operator bool() const { return !m_Handle.IsNull(); }

private:
	Handle m_Handle;
};
