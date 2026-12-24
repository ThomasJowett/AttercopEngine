# Sprite

Draws a textured or plain coloured quad.

The quad is 1×1 world units, sized by the entity's transform scale. With no texture it draws as
a solid block of `Tint`.

With `YSort` on, the sprite sorts against other Y-sorted sprites and tilemaps at the same `Z` by its
lowest corner: lower on screen is in front. See [Y sorting](TilemapComponent.md#y-sorting).

## Scene file

Saved as a `<Sprite>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<Sprite TilingFactor="1" FilterMethod="Nearest" WrapMethod="Repeat" YSort="false">
    <Tint R="1" G="1" B="1" A="1"/>
    <Texture Filepath="Sprites/Player.png"/>
</Sprite>
```

--8<-- "LuaAPI/_fragments/SpriteComponent.properties.md"

--8<-- "LuaAPI/_fragments/SpriteComponent.md"
