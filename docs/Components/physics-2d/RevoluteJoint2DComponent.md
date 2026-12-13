# Revolute Joint 2D

Pins this entity's physics body to another body at a point, leaving it free to turn, like a hinge
or an axle.

The joint connects this entity's body to the rigid body or tilemap of its `ConnectedEntity`, which
can be any entity in the scene. With no `ConnectedEntity`, it connects to its parent's rigid body
or tilemap, or to the world if it has no parent. `Anchor` is the pin, in this entity's local space. Use it for doors, flippers, wheels driven by a motor, or a pendulum pinned to the world.

With `EnableLimit`, the body only turns between `LowerAngle` and `UpperAngle`, measured from the
angle between the two bodies when the joint is made. With `EnableMotor`, the joint turns the body
at `MotorSpeed`, anticlockwise for positive speeds, using up to `MaxMotorTorque`; a motor with
a speed of 0 works as a brake. Angles and speeds are in degrees in the Properties panel and scene
files, and in radians in Lua.

If this entity is flipped, with a negative scale on one axis, its limits and motor turn the other
way, so a mirrored copy of a door swings the mirrored way. `GetJointAngle` and `GetJointSpeed`
are mirrored to match, so a script works the same on either.

The joint is made when Play starts. If the `ConnectedEntity` isn't in the scene, is this entity
itself, or has no rigid body or tilemap body, there's no joint, and the console says why. Changing
`ConnectedEntity`, `Anchor`, `CollideConnected` while the scene is playing, from a script or the
Properties panel, replaces the joint with a new one, holding the two bodies where they are at that
moment. The other settings change the joint as it is.

## Scene file

Saved as a `<RevoluteJoint2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<RevoluteJoint2D CollideConnected="false" EnableLimit="true" LowerAngle="-45" UpperAngle="90"
                 EnableMotor="false" MotorSpeed="0" MaxMotorTorque="0">
    <Anchor X="-0.5" Y="0"/>
</RevoluteJoint2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `ConnectedEntity` | child element | entity, see [Scene Files](../../scene-files.md#values) | none: the parent, or the world |
| `Anchor` | child element | vector2, in this entity's local space | `0, 0` |
| `CollideConnected` | attribute | bool, whether the two bodies collide with each other | `false` |
| `EnableLimit` | attribute | bool | `false` |
| `LowerAngle` | attribute | float, in degrees | `0` |
| `UpperAngle` | attribute | float, in degrees | `0` |
| `EnableMotor` | attribute | bool | `false` |
| `MotorSpeed` | attribute | float, in degrees per second | `0` |
| `MaxMotorTorque` | attribute | float | `0` |

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) or a collider for the joint to
attach to.

--8<-- "LuaAPI/_fragments/RevoluteJoint2DComponent.md"
