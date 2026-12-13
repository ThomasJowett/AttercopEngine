# Edge Collider 2D

A line of connected edges, such as the outline of terrain.

The points are joined in order by straight edges, relative to the entity's position. Edges are
one-sided: bodies collide with them from the left, walking from the first point to the last, and
pass through from the other side. So points from left to right make a floor that's solid from above,
and a body jumping up from below goes through it. With `Loop`, the last point joins back to the
first: anticlockwise points keep bodies inside the loop, and clockwise points keep them out.

Bodies slide along the line smoothly, without catching where two edges meet. An edge has no
thickness, so it suits ground, walls and level outlines rather than things that move. Points closer
together than a few millimetres are merged, and a line needs at least two points (three for a
loop), or it has no edges and the console says so.

## Scene file

Saved as an `<EdgeCollider2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<EdgeCollider2D Loop="false" IsTrigger="false" Layer="Default" Mask="Everything">
    <Offset X="0" Y="0"/>
    <Point X="-4" Y="0"/>
    <Point X="0" Y="1"/>
    <Point X="4" Y="0"/>
</EdgeCollider2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Point` | child `X` `Y`, repeatable | float, one per point, in order | `-1, 0` and `1, 0` |
| `Loop` | attribute | bool, whether the last point joins back to the first | `false` |
| `Offset` | child `X` `Y` | float, line offset from the entity's position | 0, 0 |
| `IsTrigger` | attribute | bool, reports bodies crossing the line without blocking | `false` |
| `Layer` | attribute | name of the [collision layer](../../collision-layers.md) the collider is on | `Default` |
| `Mask` | attribute | names of the collision layers it collides with, separated by `, `, or `Everything` or `Nothing` | `Everything` |
| `PhysicsMaterial` | child `Filepath`, optional | path to a `.physicsmaterial` (density, friction, restitution) | built-in defaults |

Points are multiplied by the entity's transform scale. The solid side stays the same in the
entity's own space, so a line flipped upside down, with a negative Y scale, is solid from below. In
the viewport, a tick at the middle of each edge points to the side bodies collide with.

With one entity selected, its points have handles in the viewport: drag a point to move it, with
Ctrl to snap it to 0.1, drag the dot in the middle of an edge to add a point there, Alt-click a point
to remove it, and Alt-click anywhere else to add one there, in the nearest edge.

Without a [Rigid Body 2D](RigidBody2DComponent.md) on the same entity, the line is attached to a
body that doesn't respond to forces or gravity, so it acts as a solid obstacle. A
[Lua Script](../scripting-ai/LuaScriptComponent.md) on the entity can define `OnBeginContact(other,
normal, point)` and `OnEndContact(other)` to hear about collisions and trigger crossings. Changing
the collider while the game is running, from a script or the Properties panel, rebuilds its body.

--8<-- "LuaAPI/_fragments/EdgeCollider2DComponent.md"
