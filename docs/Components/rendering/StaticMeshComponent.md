# Static Mesh

Draws an imported 3D model.

Point it at a `.staticmesh` asset, made by importing a glTF file in the Content
Explorer. Each submesh uses the material the model came with, unless a material override
replaces it.

## Scene file

Saved as a `<StaticMesh>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<StaticMesh Filepath="Meshes/Crate.staticmesh">
    <Material Slot="2" Filepath="Materials/Wood.material"/>
</StaticMesh>
```

--8<-- "LuaAPI/_fragments/StaticMeshComponent.properties.md"

Slots without an override aren't written.

--8<-- "LuaAPI/_fragments/StaticMeshComponent.md"
