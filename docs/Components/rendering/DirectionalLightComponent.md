# Directional Light

A light that shines along the entity's -Z from far away, like the sun: every surface is lit from
the same direction, wherever it is.

Directional lights light static meshes and primitives. Sprites, text, shapes and tilemaps aren't
lit. Only the entity's rotation matters, not its position. `Intensity` is in lux, the light
falling on a surface that faces it. See [Lighting](../../lighting.md) for the units, the scene's
exposure and typical values: a new 100,000 lux light is the sun at midday, which suits the scene's
default exposure.

![A red sphere, white cube, teal cylinder and gold ring lit by a directional light](../../assets/lighting/directional-light.png)

*A sun at 100,000 lux, with a pale blue sky of 10,000 lux ambient light, at an exposure of 15.*

## Scene file

Saved as a `<DirectionalLight>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<DirectionalLight Intensity="100000" CastShadows="true">
    <Colour R="1" G="1" B="1" A="1"/>
</DirectionalLight>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Colour` | child `R` `G` `B` `A` | float, 0-1 | 1, 1, 1, 1 |
| `Intensity` | attribute | float, lux | `100000` |
| `CastShadows` | attribute | bool; saved, but shadows aren't drawn yet | `true` |

--8<-- "LuaAPI/_fragments/DirectionalLightComponent.md"
