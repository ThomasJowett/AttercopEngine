# Revolute Joint 2D

Pins this entity's physics body to another body at a point, leaving it free to turn, like a hinge
or an axle.

The joint connects this entity's body to the rigid body or tilemap of its `ConnectedEntity`, which
can be any entity in the scene. With no `ConnectedEntity`, it connects to its parent's rigid body
or tilemap, or to the world if it has no parent. `Anchor` is the pin. Use it for doors, flippers, wheels driven by a motor, or a pendulum pinned to the world.

A motor with a `MotorSpeed` of 0 works as a brake.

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

--8<-- "LuaAPI/_fragments/RevoluteJoint2DComponent.properties.md"

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) or a collider for the joint to
attach to.

--8<-- "LuaAPI/_fragments/RevoluteJoint2DComponent.md"
