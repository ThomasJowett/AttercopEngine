# Tilemap

A grid of tiles drawn from a tileset, with optional collision.

A tilemap draws a grid of tiles from a `.tileset` asset, and builds 2D physics collision from
each tile's collision shape. It can lay tiles out orthogonally, isometrically, staggered or as
hexagons. Tilemaps can be imported from Tiled, and
[Pathfinding](../../LuaAPI/Pathfinding.md) can search across one or several of them together
(see [Several tilemaps](../../lua-scripting.md#several-tilemaps)).

## Scene file

Saved as a `<Tilemap>` element inside the entity's `<Entity>` element. Attributes that are left out keep their default. See [Scene Files](../../scene-files.md) for how values like vectors, colours and file paths are written.

```xml
<Tilemap Filepath="Tilesets/Dungeon.tileset" TilesWide="4" TilesHigh="3"
         TileWidth="16" TileHeight="16" Orientation="Orthogonal" Visible="true" YSort="false" IsTrigger="false" Layer="Default" Mask="Everything">
1,2,2h,3,
4,0,0,6,
7,8v,8hvd,9
<Tint R="1" G="1" B="1" A="1"/>
</Tilemap>
```

--8<-- "LuaAPI/_fragments/TilemapComponent.properties.md"

Tile index `0` is an empty cell, and index `n` is tile `n - 1` in the tileset. Letters after the
number flip the tile (see [Flips](#flips)). The text must contain exactly `TilesWide × TilesHigh`
cells. Line breaks are only there for readability.
Put the tile indices first in the element, before `<Tint>`. Only the text before the first child
element is read.

## Tile size

`TileWidth` and `TileHeight` are the map's grid cell in pixels, as in Tiled. A cell is 1 unit wide
and `TileHeight / TileWidth` units high:

- **Orthogonal:** a rectangle, so a 32 × 16 map has cells twice as wide as they are high.
- **Isometric:** a diamond 1 wide and `TileHeight / TileWidth` high. Isometric art is usually
  drawn for 2:1 diamonds, so its maps are usually 2:1 too (for example 32 × 16).
- **Hexagonal:** a flat-top hex 1 wide and `TileHeight / TileWidth` high, odd columns half a hex
  lower.

The tileset's tile size is the size of its images. Each image is drawn at its pixels divided by the
map's `TileWidth`, with its bottom-left corner on the bottom-left of the cell's bounds. An image
taller or wider than the cell overhangs upwards and to the right, which suits trees and walls; tiles
lower down the map are drawn over the ones above them. The grid, the Tilemap Editor's brush,
collision and pathfinding all use the same cells.

## Flips

A cell's tile can be flipped and turned, as in Tiled. In the scene file the flips are letters after
the tile index:

- `h` flips it horizontally, `v` vertically, and `d` diagonally: it swaps the image's x and y, as if
  mirrored across the line from its top-left to its bottom-right corner.
- The diagonal flip is applied first, then the horizontal, then the vertical. Together they make the
  eight flips and quarter turns: `hd` is a quarter turn clockwise, `hv` a half turn and `vd` a
  quarter turn anticlockwise.
- Write them in that order, for example `12hvd`. A number with Tiled's flip bits set, such as
  `2147483660`, is read as flips too.

A diagonally flipped image that isn't square lies on its side: a 16 × 32 image is drawn 32 wide and
16 high, still from the bottom-left of its cell.

In the Tilemap Editor, **X** flips the brush horizontally, **Y** vertically, **Z** turns it a
quarter turn clockwise and **Shift+Z** anticlockwise. The buttons next to the brushes do the same,
and show the brush's flips; click that button to clear them. A stamp of several tiles turns as a
whole. Alt-clicking a cell picks up its tile and its flips.

## Visible

With `Visible` off the tilemap isn't drawn, but it still collides and finds paths: a hidden layer
can hold a level's collision while other tilemaps show the art.

## Y sorting

Sprites and tilemaps are drawn with the higher `Z` in front. Things at the same `Z` draw in no
particular order, so a character and a tilemap of trees at the same `Z` can't pass in front of and
behind each other by `Z` alone. Turn on `YSort` on the tilemap and on the
[Sprites](SpriteComponent.md) and [Animated Sprites](AnimatedSpriteComponent.md) that walk among
it: among Y-sorted things at the same `Z`, the one whose sort point is lower on screen is in front.

- **The sort point** is the bottom of what's drawn: a sprite's lowest corner, and on a tilemap each
  cell's own bottom (a whole row on orthogonal maps, each cell on isometric and hex maps). A sprite
  is centred on its entity, so a tall sprite sorts by its feet, not its middle.
- **A tile taller than its cell,** such as a tree's canopy painted in the cell above its trunk, can
  sort with the trunk: give the canopy tile a sort offset of one tile's height (for example 16 on a
  16 pixel tileset) in the tileset viewer. A positive offset moves the sort point down by that many
  of the tile's pixels. A character whose feet are behind the trunk is then behind the canopy too.
- **Only the drawn depth changes.** The transform's `Z` is untouched, so scripts, physics and
  children see the real value. Clicking in the viewport picks what's drawn in front.
- **Layers stay layers.** Y sorting moves something at most 0.004 from its `Z`, so things at least
  0.01 apart in `Z` keep their order: a roof or a canopy layer above the characters stays in front
  wherever they stand. Circles, text, lines and ropes aren't Y-sorted; they layer by `Z` as usual.
- Sorting is by world Y and relative to the camera. It keeps things one screen pixel apart with the
  camera's default `OrthoNear` and `OrthoFar` of -1 and 1; the further apart those are, the less
  precise it gets, so keep them small for Y-sorted scenes.

Without `YSort`, an isometric or hex map still draws its lower cells over the ones above, within the
same 0.004 of its `Z`.

## Collision

Collision comes from each tile's collision shape in the tileset, which you set in the tileset
viewer. Solid square, diamond and hexagon tiles that touch are merged into outlines, one around each
group of tiles and one around each hole in it, so bodies slide across the seams between tiles
without catching. The outlines are one-sided: a body that starts inside a solid group, or is pushed
into one, isn't pushed back out. Tiles with a polygon shape keep their own shape, and on a trigger
tilemap every tile is its own filled shape, so overlaps are reported tile by tile.

A rectangle tile marked One Way in the tileset is a platform: bodies pass up through it from below
and land on its top edge, and a body standing on it stays there. Next to each other in a row, one-way
tiles make one platform. A body passing up through a platform doesn't touch it: its scripts get
`OnBeginContact` only when it first lands, and `OnEndContact` only after that, and
`IsGrounded` on its [Rigid Body 2D](../physics-2d/RigidBody2DComponent.md#ground-check) is false
on the way through. One Way is for orthogonal and hexagonal tilemaps; on an isometric tilemap a
one-way tile is solid, and the console says so.

A rectangle shape fills the tile's cell, and the merged outlines follow the cells, so they match the
grid whatever the tile size. A polygon shape is drawn over the tile's image, 0 to 1 across it, so it
scales with the image, not the cell, and is flipped and turned with it. Flips don't change a
rectangle, and a one-way tile is always a platform you land on from above, however it's flipped.

`GetTile` returns a tile's index without its flips, and `GetTileFlips` its flips as letters, such
as `"hv"`. `SetTile(column, row, tile, flips)` takes the flips the same way, and leaves the tile
unflipped when they're left out.

Changing tiles while the game is running, with `SetTile` or `Resize` from a script, rebuilds the
collision before the next physics step, and the tilemap's mesh when it's next drawn. Staggered
tilemaps have no collision yet, and the console warns when one is used.

## Auto tiling

A tileset can have **terrain sets**: grass, sand, water and so on. You paint a terrain into cells,
and each cell and its neighbours get the tile that fits the terrain around them. It works on
orthogonal and isometric maps.

Set it up in the tileset viewer's **Terrain** tab:

1. Add a terrain set, choose its **Mode**, and name its terrains:
    - **Corners (2x2)** matches each tile's 4 corners: 16 tiles join two terrains. A tile's
      terrain is its most common corner, the later terrain in the list on a tie.
    - **Corners and Sides (3x3)** matches the tile's centre and all 8 slots around it: the 47-tile
      "blob". Where two terrains meet, the tiles of the one lower in the list draw the edge, and the
      one above needs only a full tile. Move a terrain up with its arrow.
2. With a terrain selected, paint the grid drawn over each tile. Right-click clears a slot. A 2x2
   tile is in the set once a corner is painted; a 3x3 tile once its centre is.
3. **Grid** draws the slots as a square, or as a diamond for isometric art. Slots follow the map's
   grid: on an isometric map, Top is the cell up and to the right.

Several tiles with the same centre and slots are variants, picked at random by their `Probability`.
Under the terrains, each pair of terrains shows how many of its patterns have a tile, and draws every
pattern, outlined in red where no tile has it yet. Hover one to see its slots, or click it and then a
tile to give the tile those slots. Tiles with only some slots painted are outlined in orange.
An animation's frames are greyed out, as the animation's first tile stands for them.

**Flip horizontally**, **Flip vertically** and **Rotate** let auto tiling also place the set's tiles
flipped or turned, so half a set can cover every case. They're off by default, because art with
shading looks wrong mirrored. With **Prefer drawn tiles**, a flipped tile is only used where no drawn
tile fits. Isometric maps only flip horizontally, and only square tiles on orthogonal maps rotate. A
cell you flipped by hand counts as its tile's slots flipped.

In the Tilemap Editor, the Terrains section above the tileset shows each terrain by its full tile,
or its colour if it has none. Select one and Stamp, Random, Rect and Fill paint that terrain, and
Shift erases. Fill fills the cells of the same terrain, or the empty cells, joined to the one you
click. Selecting a tile on the tileset goes back to painting tiles. Alt-clicking a cell picks up its
terrain.

If no tile fits a cell, the cell keeps its tile, the Tilemap Editor lists the slots it needs, and a
red outline shows every cell whose tile doesn't fit its neighbours. A tile that isn't in the terrain
set, such as one painted by hand, is never changed, and the cells beside it treat it as their own
terrain, as they do the edge of the map. The map only stores tiles, so a map painted in Tiled or by
hand carries on seamlessly once its tileset has terrain.

From a script, `PaintTerrain(column, row, set, terrain)` paints a cell by the set's and terrain's
names; `""` for the terrain erases it. `GetTerrain(column, row, set)` returns a cell's terrain, or
`""`. However many cells a script paints, the mesh is rebuilt once, when the tilemap is next drawn.

## Tileset files

A `.tileset` file is XML, written by the tileset viewer.

```xml
<Tileset FormatVersion="2" TileWidth="16" TileHeight="16">
    <Texture Filepath="Sprites/Tiles/Ground.png" FilterMethod="1" WrapMethod="2"/>
    <Tile Id="0" Probability="1">
        <Rect/>
    </Tile>
    <Tile Id="1" Probability="1">
        <Rect OneWay="true"/>
    </Tile>
    <Tile Id="2" Probability="0.5" SortOffset="16">
        <Polygon>
            <Vertex X="0" Y="1"/>
            <Vertex X="1" Y="1"/>
            <Vertex X="1" Y="0"/>
        </Polygon>
    </Tile>
    <TerrainSet Name="Ground" Mode="Corners" Grid="Square" FlipHorizontally="false" FlipVertically="false" Rotate="false" PreferDrawnTiles="true">
        <Terrain Name="Grass">
            <Colour R="0.3" G="0.69" B="0.31" A="1"/>
        </Terrain>
    </TerrainSet>
    <Tile Id="3" Probability="1">
        <Animation>
            <Frame Tile="3" Duration="0.2"/>
            <Frame Tile="4" Duration="0.2"/>
            <Frame Tile="5" Duration="0.4"/>
        </Animation>
    </Tile>
    <Tile Id="6" Probability="1">
        <Terrain Set="Ground" TopRight="Grass" BottomRight="Grass"/>
    </Tile>
</Tileset>
```

- **`<Tile>`** sets a tile's options by its `Id`, counting from `0` along the rows of the image.
  Tiles without one are not solid and have a `Probability` of `1`, the weight the Random brush
  picks them by. `SortOffset` moves the tile's [Y sorting](#y-sorting) point down by that many of
  its pixels; it's `0` if left out.
- **`<Rect/>`** makes the tile solid across its cell. `OneWay="true"` makes it a platform.
- **`<Polygon>`** makes the tile solid inside its `<Vertex>` points, which are 0 to 1 across the
  tile's image, y down from its top left.
- **`<Animation>`** animates the tile while the game runs: each `<Frame>` shows the tile with the
  `Id` in `Tile` for `Duration` seconds, then the next, looping. Every cell with the tile shows the
  same frame. Frames only change what's drawn; the tile's own shape is its collision, and the
  editor shows the tile itself.
- **`<TerrainSet>`** is a terrain set for [auto tiling](#auto-tiling), with its `Mode`
  (`Corners` or `CornersAndSides`), `Grid` (`Square` or `Isometric`), its flip settings,
  and a `<Terrain>` with a `Name` and `<Colour>` for each terrain.
- **`<Terrain>`** in a `<Tile>` puts the tile in the terrain set named by `Set`: `Top`, `TopRight`,
  `Right`, `BottomRight`, `Bottom`, `BottomLeft`, `Left` and `TopLeft` are the terrain at each slot,
  by name, and `Centre` the terrain a `CornersAndSides` tile belongs to. Slots left out are none.

--8<-- "LuaAPI/_fragments/TilemapComponent.md"
