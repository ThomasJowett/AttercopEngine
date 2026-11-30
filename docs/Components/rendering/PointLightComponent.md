# Point Light

A light that shines in every direction from the entity's position, like a bare bulb.

Point lights light static meshes and primitives. Sprites, text, shapes and tilemaps aren't lit.
`Intensity` is in lumens, the number on a bulb's box, and the light fades with the square of the
distance until it reaches zero at `Range`. See [Lighting](../../lighting.md) for the units, the
scene's exposure and typical values: a new 800 lm light is faint until the scene's exposure is
lowered to suit an interior.

![The same shapes lit by one warm point light between them](../../assets/lighting/point-light.png)

*A warm 800 lm point light 1.6 m above the floor, with 4 lux of ambient light, at an exposure of 5.*

## Scene file

Saved as a `<PointLight>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<PointLight Intensity="800" Range="10" CastShadows="true">
    <Colour R="1" G="1" B="1" A="1"/>
</PointLight>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Colour` | child `R` `G` `B` `A` | float, 0-1 | 1, 1, 1, 1 |
| `Intensity` | attribute | float, lumens | `800` |
| `Range` | attribute | float, metres (world units) where the light reaches zero | `10` |
| `CastShadows` | attribute | bool; saved, but shadows aren't drawn yet | `true` |

0.0.3's `Attenuation` is dropped when an older scene is opened.

--8<-- "LuaAPI/_fragments/PointLightComponent.md"
