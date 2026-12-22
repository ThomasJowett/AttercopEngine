# Primitive

Draws a generated 3D shape: cube, sphere, plane, cylinder, cone, torus or capsule.

Only the settings for the chosen `Type` are saved, in a child element named after the shape.
The element for that shape has to be there, otherwise the component isn't added when the scene
loads.

## Scene file

Saved as a `<Primitive>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<Primitive Type="Cube">
    <Material Filepath="Materials/Test.material"/>
    <Cube Width="1" Height="1" Depth="1"/>
</Primitive>
```

--8<-- "LuaAPI/_fragments/PrimitiveComponent.properties.md"

In Lua, changing a size property such as `CubeWidth` doesn't rebuild the mesh. Call the matching
function instead, for example `primitive:SetCube(width, depth, height)`.

--8<-- "LuaAPI/_fragments/PrimitiveComponent.md"
