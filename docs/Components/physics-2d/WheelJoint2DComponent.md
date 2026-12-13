# Wheel Joint 2D

Makes this entity's physics body a wheel on another body: free to turn about `Anchor`, and held on a
spring along `Axis`, the suspension.

The joint connects this entity's body to the rigid body or tilemap of its `ConnectedEntity`, which
can be any entity in the scene. With no `ConnectedEntity`, it connects to its parent's rigid body
or tilemap, or to the world if it has no parent. Put it on each wheel and connect it to the vehicle's body. `Anchor` is the axle, in this entity's local space, and `Axis` the direction the suspension moves in, also in this entity's local space; it's fixed to the connected body, so it turns as that body does.

`Frequency` is how many times a second the suspension bounces, and `DampingRatio` how quickly the
bouncing dies away: 1 stops it without overshooting. With a `Frequency` of 0 there's no spring and
the wheel is free to move along the axis, so set one for a vehicle; 4 and 0.7 are a good start.
With `EnableLimit`, the wheel only moves between `LowerTranslation` and `UpperTranslation` along the
axis. With `EnableMotor`, the joint turns the wheel at `MotorSpeed`, anticlockwise for positive
speeds, using up to `MaxMotorTorque`. Speeds are in degrees per second in the Properties panel and
scene files, and in radians per second in Lua.

If this entity is flipped, with a negative scale on one axis, its motor turns the other way.

The joint is made when Play starts. If the `ConnectedEntity` isn't in the scene, is this entity
itself, or has no rigid body or tilemap body, there's no joint, and the console says why. Changing
`ConnectedEntity`, `Anchor`, `CollideConnected` or `Axis` while the scene is playing, from a script or the
Properties panel, replaces the joint with a new one, holding the two bodies where they are at that
moment. The other settings change the joint as it is.

## Scene file

Saved as a `<WheelJoint2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<WheelJoint2D CollideConnected="false" Frequency="4" DampingRatio="0.7" EnableLimit="false"
              LowerTranslation="0" UpperTranslation="0" EnableMotor="true" MotorSpeed="-360" MaxMotorTorque="50">
    <ConnectedEntity ID="6224437299739697637-3911424271900435661" Name="Car"/>
    <Axis X="0" Y="1"/>
</WheelJoint2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `ConnectedEntity` | child element | entity, see [Scene Files](../../scene-files.md#values) | none: the parent, or the world |
| `Anchor` | child element | vector2, in this entity's local space | `0, 0` |
| `CollideConnected` | attribute | bool, whether the two bodies collide with each other | `false` |
| `Axis` | child element | vector2, in this entity's local space | `1, 0` |
| `Frequency` | attribute | float, in hertz; 0 for no spring | `0` |
| `DampingRatio` | attribute | float | `0` |
| `EnableLimit` | attribute | bool | `false` |
| `LowerTranslation` | attribute | float | `0` |
| `UpperTranslation` | attribute | float | `0` |
| `EnableMotor` | attribute | bool | `false` |
| `MotorSpeed` | attribute | float, in degrees per second | `0` |
| `MaxMotorTorque` | attribute | float | `0` |

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) or a collider for the joint to
attach to.

--8<-- "LuaAPI/_fragments/WheelJoint2DComponent.md"
