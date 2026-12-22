#include "vendor/doctest.h"

#include "Asset/Tileset.h"

#include <cstddef>

namespace TilemapAnimationTests
{
	TEST_CASE("Tile animation: the frame shown at a time, looping past the end")
	{
		Tile tile;
		CHECK_FALSE(tile.IsAnimated());
		CHECK(tile.GetFrameAt(5.0) == 0);

		tile.SetFrames({ { 4, 0.25f }, { 5, 0.5f }, { 6, 0.25f } });
		CHECK(tile.IsAnimated());
		CHECK(tile.GetAnimationLength() == doctest::Approx(1.0));

		CHECK(tile.GetFrameAt(0.0) == 0);
		CHECK(tile.GetFrameAt(0.2) == 0);
		CHECK(tile.GetFrameAt(0.25) == 1);
		CHECK(tile.GetFrameAt(0.74) == 1);
		CHECK(tile.GetFrameAt(0.75) == 2);
		CHECK(tile.GetFrameAt(0.99) == 2);

		// Wraps back to the first frame
		CHECK(tile.GetFrameAt(1.0) == 0);
		CHECK(tile.GetFrameAt(1.3) == 1);
		CHECK(tile.GetFrameAt(10.8) == 2);
		CHECK(tile.GetFrameAt(1000000.1) == 0);
	}
}
