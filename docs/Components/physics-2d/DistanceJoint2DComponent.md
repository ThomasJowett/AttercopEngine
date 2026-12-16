# Distance Joint 2D

Keeps a point on this entity's physics body a set distance from a point on another body.

The joint connects this entity's body to the rigid body or tilemap of its `ConnectedEntity`, which
can be any entity in the scene. With no `ConnectedEntity`, it connects to its parent's rigid body
or tilemap, or to the world if it has no parent.

- With `Frequency`, `MinLength` and `MaxLength` all 0, the anchors are held exactly `Length`
  apart, like a rod. Use it for a pendulum.
- With `Frequency` above 0, the joint is a spring that pulls the anchors back towards `Length`,
  bouncing that many times a second. `MinLength` and `MaxLength` limit how far it can squash and stretch.
- With `Frequency` at 0 and `MinLength` or `MaxLength` set, the anchors are free to move between
  them. A `MaxLength` alone makes a rope, which can go slack but not stretch.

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

--8<-- "LuaAPI/_fragments/DistanceJoint2DComponent.properties.md"

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) or a collider for the joint to
attach to.

--8<-- "LuaAPI/_fragments/DistanceJoint2DComponent.md"
