# Prismatic Joint 2D

Lets this entity's physics body slide along a line on another body, without turning, like a piston
or a lift.

The joint connects this entity's body to the rigid body or tilemap of its `ConnectedEntity`, which
can be any entity in the scene. With no `ConnectedEntity`, it connects to its parent's rigid body
or tilemap, or to the world if it has no parent. `Anchor` is the point on this body the line runs through, in this entity's local space, and `Axis` the line's direction, also in this entity's local space. The line is fixed to the connected body, so it turns as that body does.

With `EnableLimit`, the body only slides between `LowerTranslation` and `UpperTranslation` along
the axis, measured from where it was when the joint was made. With `EnableMotor`, the joint slides
the body at `MotorSpeed` units a second along the axis, using up to `MaxMotorForce`.

The joint is made when Play starts. If the `ConnectedEntity` isn't in the scene, is this entity
itself, or has no rigid body or tilemap body, there's no joint, and the console says why. Changing
`ConnectedEntity`, `Anchor`, `CollideConnected` or `Axis` while the scene is playing, from a script or the
Properties panel, replaces the joint with a new one, holding the two bodies where they are at that
moment. The other settings change the joint as it is.

## Scene file

Saved as a `<PrismaticJoint2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<PrismaticJoint2D CollideConnected="false" EnableLimit="true" LowerTranslation="0" UpperTranslation="3"
                  EnableMotor="true" MotorSpeed="1" MaxMotorForce="500">
    <Axis X="0" Y="1"/>
</PrismaticJoint2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `ConnectedEntity` | child element | entity, see [Scene Files](../../scene-files.md#values) | none: the parent, or the world |
| `Anchor` | child element | vector2, in this entity's local space | `0, 0` |
| `CollideConnected` | attribute | bool, whether the two bodies collide with each other | `false` |
| `Axis` | child element | vector2, in this entity's local space | `1, 0` |
| `EnableLimit` | attribute | bool | `false` |
| `LowerTranslation` | attribute | float | `0` |
| `UpperTranslation` | attribute | float | `0` |
| `EnableMotor` | attribute | bool | `false` |
| `MotorSpeed` | attribute | float, in units per second | `0` |
| `MaxMotorForce` | attribute | float | `0` |

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) or a collider for the joint to
attach to.

--8<-- "LuaAPI/_fragments/PrismaticJoint2DComponent.md"
