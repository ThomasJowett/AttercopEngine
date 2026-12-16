# Rope 2D

A rope that hangs from this entity's physics body, made of a chain of small bodies joined end to
end.

The rope runs from `Anchor`, a point on this body in this entity's local space, to
`ConnectedAnchor` on the rigid body or tilemap of its `ConnectedEntity`, in the connected entity's
local space. With no `ConnectedEntity`, it's tied to its parent's rigid body or tilemap, or to a
fixed point in the world if it has no parent, and `ConnectedAnchor` is that point in the world.
With `FreeEnd` set, only this entity's end is tied and its far end hangs loose. `ConnectedEntity`
is then unused and hidden in the Inspector, though a script can still set it and turn `FreeEnd`
off to tie the rope. `ConnectedAnchor` becomes a point in this entity's local space that the rope
starts laid towards; at the anchor, the default, it starts straight down.

When Play starts, the rope is made from `Segments` small bodies, each `Length` divided by
`Segments` long and `Width` thick, joined end to end so they can bend. A rope longer than the
distance between its ends starts sagging down between them. A shorter one starts laid straight
towards its far end and stops short of it, so the connected body is pulled in when Play starts. The physics world owns these bodies,
so a rope doesn't add entities to the hierarchy. The ends are also held no more than `Length`
apart, unless the far end is free, so a heavy weight can't stretch the rope. A `Length` of 0 is the anchors' distance when the
rope is made.

More segments bend more smoothly but cost more to simulate, though a few hundred segments in a
scene add only a fraction of a millisecond to each physics step on a desktop. `Density` sets how heavy the rope is. The rope
collides with other bodies, but not with other ropes, and not with the two bodies it's tied to
unless `CollideConnected` is set.

The rope is drawn each frame as a line through its segments, `Width` wide, in `Colour`. With a
`Texture`, the texture repeats along the rope, its height fitted to the width so it keeps its
shape, and `Colour` is multiplied over it. In the editor, the rope is drawn roughly as it will
start when Play starts, and while the entity is selected its two anchors have handles in the
viewport: drag one to move it, and hold Ctrl to snap it.

A script can read the rope's points with `GetPoints`, and cut it with `Cut`. `Cut(segment)` cuts
the rope after that segment, counting from 1 at this entity's end, so the rope falls apart into two
pieces; `Cut(0)` frees it from this body, and `Cut(Segments)` from the connected end, which a
free end already is. `GetPoints`
returns a table of pieces, each a table of the points between its segments, from this entity's
end: one piece until the rope is cut.

If the `ConnectedEntity` isn't in the scene, is this entity itself, or has no rigid body or tilemap
body, there's no rope, and the console says why. Changing any setting but `Colour` or `Texture`
while the scene is playing makes the rope again, laid out from where its ends are at that moment.

## Scene file

Saved as a `<Rope2D>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<Rope2D Length="6" Segments="24" Width="0.2" Density="1">
    <ConnectedEntity ID="8814-8815" Name="Weight"/>
    <Anchor X="0" Y="-0.5"/>
    <ConnectedAnchor X="0" Y="0.5"/>
    <Colour R="1" G="1" B="1" A="1"/>
    <Texture Filepath="Sprites/Rope.png"/>
</Rope2D>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `ConnectedEntity` | child element | entity reference | none |
| `Anchor` | child element | vector2, in this entity's local space | `0, 0` |
| `ConnectedAnchor` | child element | vector2, in the connected entity's local space, or the world's; with `FreeEnd`, in this entity's | `0, 0` |
| `CollideConnected` | attribute | bool, whether the rope collides with the bodies it's tied to | `false` |
| `FreeEnd` | attribute | bool, whether the far end hangs loose instead of being tied to `ConnectedEntity` | `false` |
| `Length` | attribute | float, in world units | `5` |
| `Segments` | attribute | int, from 1 to 1000 | `20` |
| `Width` | attribute | float, in world units | `0.1` |
| `Density` | attribute | float, in kilograms per square unit | `1` |
| `Colour` | child element | colour | `1, 1, 1, 1` |
| `Texture` | child element | path to a texture | none |

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md), or a collider or tilemap with a
physics body, for the rope to hang from.

--8<-- "LuaAPI/_fragments/Rope2DComponent.md"
