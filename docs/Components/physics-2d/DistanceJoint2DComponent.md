# Distance Joint 2D

Keeps a point on this entity's physics body a set distance from a point on another body.

The joint connects this entity's body to the rigid body or tilemap of its `ConnectedEntity`, which
can be any entity in the scene. With no `ConnectedEntity`, it connects to its parent's rigid body
or tilemap, or to the world if it has no parent. `Anchor` is the point on this body, in this entity's local space, and `ConnectedAnchor` the point on the connected body, in the connected entity's local space, or a point in the world when the joint connects to the world.

- With `Frequency`, `MinLength` and `MaxLength` all 0, the anchors are held exactly `Length`
  apart, like a rod. Use it for a pendulum.
- With `Frequency` above 0, the joint is a spring that pulls the anchors back towards `Length`,
  bouncing that many times a second. `DampingRatio` sets how fast the bouncing dies away: 1 stops
  it without overshooting. `MinLength` and `MaxLength` limit how far it can squash and stretch.
- With `Frequency` at 0 and `MinLength` or `MaxLength` set, the anchors are free to move between
  them. A `MaxLength` alone makes a rope, which can go slack but not stretch.

A `Length` of 0 takes the anchors' distance when the joint is made, and a `MaxLength` of 0 is no
limit.

The joint is made when Play starts. If the `ConnectedEntity` isn't in the scene, is this entity
itself, or has no rigid body or tilemap body, there's no joint, and the console says why. Changing
`ConnectedEntity`, `Anchor`, `CollideConnected` or `ConnectedAnchor` while the scene is playing, from a script or the
Properties panel, replaces the joint with a new one, holding the two bodies where they are at that
moment. The other settings change the joint as it is.

## Scene file

Saved as a `<DistanceJoint2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<DistanceJoint2D CollideConnected="false" Length="0" MinLength="0" MaxLength="0" Frequency="0" DampingRatio="0">
    <Anchor X="0" Y="0.5"/>
    <ConnectedAnchor X="0" Y="4"/>
</DistanceJoint2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `ConnectedEntity` | child element | entity, see [Scene Files](../../scene-files.md#values) | none: the parent, or the world |
| `Anchor` | child element | vector2, in this entity's local space | `0, 0` |
| `CollideConnected` | attribute | bool, whether the two bodies collide with each other | `false` |
| `ConnectedAnchor` | child element | vector2, in the connected entity's local space, or the world's | `0, 0` |
| `Length` | attribute | float, 0 for the anchors' distance when the joint is made | `0` |
| `MinLength` | attribute | float | `0` |
| `MaxLength` | attribute | float, 0 for no limit | `0` |
| `Frequency` | attribute | float, in hertz; 0 for no spring | `0` |
| `DampingRatio` | attribute | float | `0` |

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) or a collider for the joint to
attach to.

--8<-- "LuaAPI/_fragments/DistanceJoint2DComponent.md"
