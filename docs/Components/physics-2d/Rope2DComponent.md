# Rope 2D

A rope that hangs from this entity's physics body, made of a chain of small bodies joined end to
end.

The rope runs from `Anchor` on this body to `ConnectedAnchor` on the rigid body or tilemap of its
`ConnectedEntity`. With no `ConnectedEntity`, it's tied to its parent's rigid body or tilemap, or
to a fixed point in the world if it has no parent. With `FreeEnd`, only this entity's end is tied
and its far end hangs loose. `ConnectedEntity` is then unused and hidden in the Inspector, though a
script can still set it and turn `FreeEnd` off to tie the rope. `ConnectedAnchor` becomes a point in
this entity's own space that the rope starts laid towards; at the anchor, the default, it starts
straight down.

When Play starts, the rope is made from `Segments` small bodies joined end to end so it can bend.
The physics world owns these bodies, so a rope doesn't add entities to the hierarchy. A rope longer
than the distance between its ends starts sagging down between them. A shorter one starts laid
straight towards its far end and stops short of it, so the connected body is pulled in when Play
starts. Unless the far end is free, its ends are held no more than `Length` apart, so a heavy weight
can't stretch it. A few
hundred segments in a scene add only a fraction of a millisecond to each physics step on a desktop.
The rope collides with other bodies, but not with other ropes.

The rope is drawn each frame as a line through its segments. A texture repeats along it, its height
fitted to `Width` so it keeps its shape. In the editor, the rope is drawn roughly as it will start
when Play starts, and while the entity is selected its two anchors have handles in the viewport:
drag one to move it, and hold Ctrl to snap it.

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

--8<-- "LuaAPI/_fragments/Rope2DComponent.properties.md"

The entity also needs a [Rigid Body 2D](RigidBody2DComponent.md), or a collider or tilemap with a
physics body, for the rope to hang from.

--8<-- "LuaAPI/_fragments/Rope2DComponent.md"
