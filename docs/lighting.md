# Lighting

Directional, point and spot lights light 3D meshes: static meshes and primitives. Sprites, text,
shapes and tilemaps are always drawn unlit.

A scene with no lights is drawn unlit, exactly as it looks without lighting, so 2D games don't
change. Adding the first light switches every mesh in the scene to lit. Lights on an entity hidden
with the eye button don't light anything.

![The same shapes lit at dusk by a low sun, a warm point light and a pale blue spot light](assets/lighting/lighting.png)

*Dusk: a 40 lux evening sun from the right, a 1,200 lm bulb on the left, a 4,000 lm blue spot light on the cylinder and 10 lux of blue sky, at an exposure of 5.5.*

## Units

Lights use physical units, so they can be set from real-world numbers:

- **[Directional lights](Components/rendering/DirectionalLightComponent.md)** are in **lux**,
  the light falling on a surface that faces them.
- **[Point](Components/rendering/PointLightComponent.md) and
  [spot](Components/rendering/SpotLightComponent.md) lights** are in **lumens**, the number on
  a bulb's box. Their light fades with the square of the distance, and reaches zero at `Range`.
- **Ambient light** is in lux too: light that reaches every surface equally, standing in for
  light bounced off everything around.

## Exposure

Real light levels span a huge range, from a candle to the midday sun, so like a camera the scene
has an **exposure**: how much light makes a white surface white. It's in EV100, where each step up
halves the brightness:

- **15**, the default, suits a sunny day. A new directional light at 100,000 lux looks right.
- **About 7** suits a room lit by bulbs. A new 800 lm point light is too faint until the exposure
  is lowered to about this.

Bright parts are rolled off smoothly by a tone map instead of being cut off, so a light that's too
strong washes out towards white.

## Scene settings

With nothing selected, the Properties panel shows the scene's settings. The **Lighting** section
has the ambient colour, the ambient illuminance and the exposure. They're saved in the scene's
[`<Lighting>`](scene-files.md) element and used by every camera, the Editor's included.

| Setting | Unit | Default |
| --- | --- | --- |
| Ambient Colour | colour | white |
| Ambient Illuminance | lux | 10,000 |
| Exposure | EV100 | 15 |

Scripts can change them while the game runs, for example to fade the light at dusk, through
`CurrentScene.AmbientColour`, `CurrentScene.AmbientIlluminance` and `CurrentScene.Exposure`.
Changes made in Play are put back when it stops.

The viewport's **Shading** menu switches it between **Lit** and **Unlit**, to check textures
without lighting. It only changes that viewport, not the camera preview or Play.
**Show > Lighting** shows or hides the light icons and the shapes of the selected lights.

## Typical values

| Light | Value |
| --- | --- |
| Sun at midday | 100,000 lux |
| Overcast sky | 1,000 to 20,000 lux |
| Sunrise or sunset | about 400 lux |
| Office lighting | 300 to 500 lux |
| Living room | 50 to 150 lux |
| Candle | 12 lm |
| 40 W bulb (or 6 W LED) | 450 lm |
| 60 W bulb (or 9 W LED) | 800 lm |
| 100 W bulb (or 15 W LED) | 1,600 lm |

| Scene | Exposure (EV100) |
| --- | --- |
| Bright sun on sand or snow | 16 |
| Sunny day | 15 |
| Overcast day | 12 to 13 |
| Office or shop | 8 |
| Room at home | 6 to 7 |
| Candle-lit room | 4 to 5 |

At most 16 lights light a frame: every directional light, then the point and spot lights nearest
the camera whose range reaches into view. The viewport's statistics show how many lights were in
view and how many were drawn. Shadows aren't drawn yet; each light's `CastShadows` is saved for
when they are.
