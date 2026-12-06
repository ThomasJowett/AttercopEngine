#pragma once

#include "box2d/box2d.h"
#include "EnTT/entt.hpp"
#include "math/Vector2f.h"

#include <vector>
#include <algorithm>

struct Contact2D
{
	// Null once that fixture's body is destroyed; the entity handles below stay for reporting
	b2Fixture* fixtureA;
	b2Fixture* fixtureB;

	entt::entity entityA;
	entt::entity entityB;

	bool triggeredA = false;
	bool triggeredB = false;
	bool old = false;

	// World space; the normal points from A towards B, and the point is the average of the contact points
	Vector2f normal;
	Vector2f point;

	Contact2D(b2Fixture* A, b2Fixture* B)
		:fixtureA(A), fixtureB(B),
		entityA((entt::entity)A->GetUserData().pointer), entityB((entt::entity)B->GetUserData().pointer)
	{}

	bool operator==(const Contact2D& other) const
	{
		return (fixtureA == other.fixtureA) && (fixtureB == other.fixtureB);
	}
};

class ContactListener2D : public b2ContactListener
{
	
public:
	ContactListener2D() = default;
	~ContactListener2D() = default;

	std::vector<Contact2D> m_Contacts;

	virtual void BeginContact(b2Contact* contact) override
	{
		m_Contacts.push_back(Contact2D(contact->GetFixtureA(), contact->GetFixtureB()));
		UpdateWorldManifold(m_Contacts.back(), contact);
	}
	virtual void EndContact(b2Contact* contact) override
	{
		Contact2D oldContact(contact->GetFixtureA(), contact->GetFixtureB());

		auto currentContact = std::find(m_Contacts.begin(), m_Contacts.end(), oldContact);
		if (currentContact != m_Contacts.end())
			currentContact->old = true;
	}
	virtual void PreSolve(b2Contact* contact, const b2Manifold* oldManifold) override
	{
		auto currentContact = std::find(m_Contacts.begin(), m_Contacts.end(), Contact2D(contact->GetFixtureA(), contact->GetFixtureB()));
		if (currentContact != m_Contacts.end())
			UpdateWorldManifold(*currentContact, contact);
	}

	static void UpdateWorldManifold(Contact2D& contact2D, b2Contact* contact)
	{
		int32 pointCount = contact->GetManifold()->pointCount;
		if (pointCount == 0)
			return;

		b2WorldManifold worldManifold;
		contact->GetWorldManifold(&worldManifold);
		contact2D.normal = Vector2f(worldManifold.normal.x, worldManifold.normal.y);

		b2Vec2 point = worldManifold.points[0];
		if (pointCount > 1)
			point = 0.5f * (worldManifold.points[0] + worldManifold.points[1]);
		contact2D.point = Vector2f(point.x, point.y);
	}

	// Call before destroying a body: ends its contacts and forgets its fixtures before they are freed
	void OnBodyDestroyed(const b2Body* body)
	{
		for (Contact2D& contact : m_Contacts)
		{
			if (contact.fixtureA && contact.fixtureA->GetBody() == body)
			{
				contact.fixtureA = nullptr;
				contact.old = true;
			}
			if (contact.fixtureB && contact.fixtureB->GetBody() == body)
			{
				contact.fixtureB = nullptr;
				contact.old = true;
			}
		}
	}

	void RemoveOld()
	{
		if (!m_Contacts.empty())
			m_Contacts.erase(std::remove_if(m_Contacts.begin(), m_Contacts.end(), [](const Contact2D& c) {return c.old; }), m_Contacts.end());
	}
};