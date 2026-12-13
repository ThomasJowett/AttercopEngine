# Target Joint 2D

Pulls a point on this entity's physics body towards a target in the world with a spring, like
dragging it with the mouse.

`Anchor` is the point on the body that's pulled, in this entity's local space. `Target` is the point
in the world it's pulled towards. With `StartAtAnchor`, the target starts where the anchor is when
Play starts, so the body holds still until a script moves the target; turn it off to start pulling
towards `Target` straight away. Set `Target` from a script each frame to drag the body around, for
example to follow the mouse or a hand.

`Frequency` is how fast the spring pulls, and `DampingRatio` how quickly it stops bouncing: 1 stops
it without overshooting. The spring never pulls with more than `MaxForce`, so a heavy body or one
pushed against a wall lags behind the target instead of pushing through. Gravity still acts on the
body, so it hangs a little below its target; a higher `Frequency` holds it closer.

The joint connects the body to the world, not to another entity. It's made when Play starts, and
only on a dynamic body. Changing `Anchor` or `StartAtAnchor` while the scene is playing replaces the
joint with a new one. The other settings change the joint as it is.

## Scene file

Saved as a `<TargetJoint2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<TargetJoint2D StartAtAnchor="false" MaxForce="1000" Frequency="5" DampingRatio="0.7">
    <Anchor X="0" Y="0.5"/>
    <Target X="3" Y="4"/>
</TargetJoint2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Anchor` | child element | vector2, in this entity's local space | `0, 0` |
| `Target` | child element | vector2, in world space | `0, 0` |
| `StartAtAnchor` | attribute | bool, whether the target starts at the anchor | `true` |
| `MaxForce` | attribute | float, in newtons | `1000` |
| `Frequency` | attribute | float, in hertz | `5` |
| `DampingRatio` | attribute | float | `0.7` |

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md) set to `Dynamic`, and a collider
to give it mass.

--8<-- "LuaAPI/_fragments/TargetJoint2DComponent.md"
