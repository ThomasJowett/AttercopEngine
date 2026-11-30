# Spot Light

A light that shines in a cone along the entity's -Z, like a torch or a stage light.

Spot lights light static meshes and primitives. Sprites, text, shapes and tilemaps aren't lit.
A spot light is a [point light](PointLightComponent.md) masked by its cone: `Intensity` is in
lumens, and narrowing the cone doesn't make it brighter. Inside `InnerAngle` the light is at full
brightness, and it fades to nothing at `OuterAngle`. Both are half-angles from the light's axis.
See [Lighting](../../lighting.md) for the units, the scene's exposure and typical values.

![The same shapes with a spot light making a pool of light around the cube and ring](../../assets/lighting/spot-light.png)

*A 5,000 lm spot light with a 16 degree inner and 26 degree outer angle, with 10 lux of ambient light, at an exposure of 5.*

## Scene file

Saved as a `<SpotLight>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<SpotLight Intensity="800" Range="10" InnerAngle="20" OuterAngle="30" CastShadows="true">
    <Colour R="1" G="1" B="1" A="1"/>
</SpotLight>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Colour` | child `R` `G` `B` `A` | float, 0-1 | 1, 1, 1, 1 |
| `Intensity` | attribute | float, lumens | `800` |
| `Range` | attribute | float, metres (world units) where the light reaches zero | `10` |
| `InnerAngle` | attribute | float, degrees from the axis; used as at most `OuterAngle` | `20` |
| `OuterAngle` | attribute | float, degrees from the axis; used as at most 89 | `30` |
| `CastShadows` | attribute | bool; saved, but shadows aren't drawn yet | `true` |

In Lua, `InnerAngle` and `OuterAngle` are in radians.

--8<-- "LuaAPI/_fragments/SpotLightComponent.md"
