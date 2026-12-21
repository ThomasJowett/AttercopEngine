#include "vendor/doctest.h"

#include "Migration/Migration.h"

#include "TinyXml2/tinyxml2.h"

#include <string>

namespace TilemapFlipTests
{
	const char* s_TilesetVersion1 = R"(<Tileset EngineVersion="1" TileWidth="16" TileHeight="16">
    <Texture Filepath="Tiles.png" FilterMethod="1" WrapMethod="2"/>
    <Tile Id="0" Probability="1" Shape="0"/>
    <Tile Id="1" Probability="0.5" Shape="1" OneWay="true"/>
    <Tile Id="2" Probability="1" Shape="2">
        <Vertex X="0" Y="1"/>
        <Vertex X="1" Y="1"/>
        <Vertex X="1" Y="0"/>
    </Tile>
    <Tile Id="3" Probability="1" Shape="2" OneWay="true">
        <Vertex X="0" Y="0"/>
        <Vertex X="1" Y="0"/>
        <Vertex X="0" Y="1"/>
    </Tile>
    <Tile Id="4" Probability="1" Shape="7"/>
    <Tile Id="5" Probability="1" Shape="1"/>
</Tileset>
)";

	const char* s_TilesetVersion2 = R"(<Tileset FormatVersion="2" TileWidth="16" TileHeight="16">
    <Texture Filepath="Tiles.png" FilterMethod="1" WrapMethod="2"/>
    <Tile Id="0" Probability="1"/>
    <Tile Id="1" Probability="0.5">
        <Rect OneWay="true"/>
    </Tile>
    <Tile Id="2" Probability="1">
        <Polygon>
            <Vertex X="0" Y="1"/>
            <Vertex X="1" Y="1"/>
            <Vertex X="1" Y="0"/>
        </Polygon>
    </Tile>
    <Tile Id="3" Probability="1">
        <Polygon>
            <Vertex X="0" Y="0"/>
            <Vertex X="1" Y="0"/>
            <Vertex X="0" Y="1"/>
        </Polygon>
    </Tile>
    <Tile Id="4" Probability="1"/>
    <Tile Id="5" Probability="1">
        <Rect/>
    </Tile>
</Tileset>
)";

	TEST_CASE("Tileset files: format 1 is upgraded to named shapes")
	{
		CHECK(Migration::CurrentVersion(Migration::FileType::Tileset) == 2);

		tinyxml2::XMLDocument document;
		REQUIRE(document.Parse(s_TilesetVersion1) == tinyxml2::XML_SUCCESS);
		Migration::Report report;
		REQUIRE(Migration::Upgrade(Migration::FileType::Tileset, document, "Old.tileset", report) == Migration::Result::Upgraded);
		CHECK(report.steps.size() == 1);
		REQUIRE(report.warnings.size() == 2);
		CHECK(report.warnings[0].find("Tile 3") != std::string::npos);
		CHECK(report.warnings[1].find("Shape 7") != std::string::npos);

		tinyxml2::XMLPrinter printer;
		document.Print(&printer);
		CHECK(std::string(printer.CStr()) == s_TilesetVersion2);

		// Already current
		Migration::Report again;
		CHECK(Migration::Upgrade(Migration::FileType::Tileset, document, "Old.tileset", again) == Migration::Result::UpToDate);
	}
}
