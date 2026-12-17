# Rigid Body 2D

Makes an entity a 2D physics body that can be moved by gravity, forces and collisions.

A rigid body needs at least one collider on the same entity to collide with anything:
[Box](BoxCollider2DComponent.md), [Circle](CircleCollider2DComponent.md),
[Capsule](CapsuleCollider2DComponent.md) or [Polygon](PolygonCollider2DComponent.md). When the
game starts, the body takes its position and Z rotation from the transform. From then on,
physics moves the entity.

- **Static** bodies never move, which suits floors and walls.
- **Kinematic** bodies move only when a script sets their velocity or position, and aren't
  pushed by collisions.
- **Dynamic** bodies are moved by gravity, forces and collisions.

## Scene file

Saved as a `<RigidBody2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<RigidBody2D Type="Dynamic" FixedRotation="true" GravityScale="1"
             AngularDamping="0" LinearDamping="0" Interpolate="true"/>
```

--8<-- "LuaAPI/_fragments/RigidBody2DComponent.properties.md"

`FixedRotation`, `GravityScale` and both damping values only affect Dynamic bodies. Entities
with a rigid body are detached from their parent when the game starts or they are spawned,
keeping their place in the world, so physics can move them freely. Their children stay
attached and move with them.

## Interpolation

Physics steps 100 times a second by default, which rarely matches the frame rate. Set the rate
from 30 to 240 in **Project Settings → Physics → Steps Per Second**; it takes effect the next
time Play or Simulate starts, and exported games use it too. With `Interpolate` on, a Dynamic or
Kinematic body is drawn each frame between its pose before and after the last step, so it moves
smoothly. It is drawn up to one step (10 ms at 100 steps a second) behind where physics has it.
`OnUpdate` sees this drawn pose. `OnFixedUpdate` and contacts see the true pose. Turn it off
for a body that a script steers from its own position every frame, so the script reads where
physics put it. Moving the body from a script or the editor, or calling `SetTransform`, puts it
straight there.

## Ground check

`IsGrounded()` is true while something solid pushes the body up, where up is against the gravity
it feels: the world's gravity, turned over if its `GravityScale` is negative. A contact counts if
its surface is no steeper than a slope angle in radians, pi / 4 (45 degrees) unless given, so walls
and ceilings don't. Triggers don't count, nor does a one-way tile the body is passing up through.
With no gravity it is always false. It reads the contacts from the last physics step, so call it
from `OnFixedUpdate`.

```lua
function OnFixedUpdate()
    local body = CurrentEntity:GetRigidBody2DComponent()
    -- Jump only from the ground, counting slopes up to 60 degrees
    if Input.IsKeyPressed(' ') and body:IsGrounded(math.rad(60)) then
        body:SetLinearVelocity(Vec2.new(body:GetLinearVelocity().x, 8))
    end
end
```

## Sleeping

A body that has come to rest goes to sleep. Physics then skips it until something touches it,
or a script moves it, applies a force or sets its velocity. A sleeping body still reports
the end of its contacts.

```lua
function OnFixedUpdate()
    local body = CurrentEntity:GetRigidBody2DComponent()
    -- Thrust upwards while space is held
    if Input.IsKeyPressed(' ') then
        body:ApplyForce(Vec2.new(0, 20))
    end
end
```

--8<-- "LuaAPI/_fragments/RigidBody2DComponent.md"
