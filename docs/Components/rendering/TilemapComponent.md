# Tilemap

A grid of tiles drawn from a tileset, with optional collision.

A tilemap draws a grid of tiles from a `.tileset` asset, and builds 2D physics collision from
each tile's collision shape. It can lay tiles out orthogonally, isometrically, staggered or as
hexagons. Tilemaps can be imported from Tiled, and
[Pathfinding](../../LuaAPI/Pathfinding.md) can search across them.

## Scene file

Saved as a `<Tilemap>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<Tilemap Filepath="Tilesets/Dungeon.tileset" TilesWide="4" TilesHigh="3"
         TileWidth="16" TileHeight="16" Orientation="Orthogonal" IsTrigger="false" Layer="Default" Mask="Everything">
1,2,2,3,
4,0,0,6,
7,8,8,9
<Tint R="1" G="1" B="1" A="1"/>
</Tilemap>
```

| Name | Where | Type | Default |
| --- | --- | --- | --- |
| `Filepath` | attribute: project-relative path | path to a `.tileset` | none |
| `TilesWide` / `TilesHigh` | attributes | int, grid size in tiles | `0` |
| `TileWidth` / `TileHeight` | attributes | int, tile size in pixels | `32` |
| `Orientation` | attribute | `Orthogonal`, `Isometric`, `Staggered` or `Hexagonal` | `Orthogonal` |
| `IsTrigger` | attribute | bool, collision reports overlaps without blocking | `false` |
| `Layer` | attribute | name of the [collision layer](../../collision-layers.md) the collider is on | `Default` |
| `Mask` | attribute | names of the collision layers it collides with, separated by `, `, or `Everything` or `Nothing` | `Everything` |
| `Tint` | child `R` `G` `B` `A` | float, 0-1 | 1, 1, 1, 1 |
| text content | element text | comma-separated tile indices, top row first | all `0` |

Tile index `0` is an empty cell, and index `n` is tile `n - 1` in the tileset. The text must
contain exactly `TilesWide × TilesHigh` numbers. Line breaks are only there for readability.
Put the tile indices first in the element, before `<Tint>`. Only the text before the first child
element is read.

## Collision

Collision comes from each tile's collision shape in the tileset, which you set in the tileset
viewer. Solid square, diamond and hexagon tiles that touch are merged into outlines, one around each
group of tiles and one around each hole in it, so bodies slide across the seams between tiles
without catching. The outlines are one-sided: a body that starts inside a solid group, or is pushed
into one, isn't pushed back out. Tiles with a polygon shape keep their own shape, and on a trigger
tilemap every tile is its own filled shape, so overlaps are reported tile by tile.

A rectangle tile marked One Way in the tileset is a platform: bodies pass up through it from below
and land on its top edge, and a body standing on it stays there. Next to each other in a row, one-way
tiles make one platform. One Way is for orthogonal and hexagonal tilemaps; on an isometric tilemap a
one-way tile is solid, and the console says so.

Changing tiles while the game is running, with `SetTile` or `Resize` from a script, rebuilds the
collision before the next physics step. Staggered tilemaps have no collision yet, and the console
warns when one is used.

--8<-- "LuaAPI/_fragments/TilemapComponent.md"
