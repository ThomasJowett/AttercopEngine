#include "Migration/MigrationSteps.h"

#include "TinyXml2/tinyxml2.h"
#include "Migration/Migration.h"

#include <string>
#include <vector>

namespace Migration
{
	namespace
	{
		// Shape="1" becomes <Rect/>, with OneWay on it, and Shape="2" becomes <Polygon> holding the <Vertex> elements
		bool NameShapes(tinyxml2::XMLDocument& document, Report& report)
		{
			tinyxml2::XMLElement* root = document.RootElement();
			for (tinyxml2::XMLElement* tile = root->FirstChildElement("Tile"); tile; tile = tile->NextSiblingElement("Tile"))
			{
				const int shape = tile->IntAttribute("Shape", 0);
				const bool oneWay = tile->BoolAttribute("OneWay", false);
				const std::string id = tile->Attribute("Id") ? tile->Attribute("Id") : "?";
				tile->DeleteAttribute("Shape");
				tile->DeleteAttribute("OneWay");

				std::vector<tinyxml2::XMLElement*> vertices;
				for (tinyxml2::XMLElement* vertex = tile->FirstChildElement("Vertex"); vertex; vertex = vertex->NextSiblingElement("Vertex"))
					vertices.push_back(vertex);

				if (shape == 1)
				{
					tinyxml2::XMLElement* rect = document.NewElement("Rect");
					if (oneWay)
						rect->SetAttribute("OneWay", true);
					tile->InsertFirstChild(rect);
				}
				else if (shape == 2)
				{
					tinyxml2::XMLElement* polygon = document.NewElement("Polygon");
					tile->InsertFirstChild(polygon);
					// InsertEndChild moves an element that's already in the document
					for (tinyxml2::XMLElement* vertex : vertices)
						polygon->InsertEndChild(vertex);
					vertices.clear();
					if (oneWay)
						report.warnings.push_back("Tile " + id + " was one-way, which only a rectangle can be, so it's solid");
				}
				else if (shape != 0)
					report.warnings.push_back("Tile " + id + " had an unknown Shape " + std::to_string(shape) + ", so it has no collision");

				// A tile without a polygon has no use for them
				for (tinyxml2::XMLElement* vertex : vertices)
					tile->DeleteChild(vertex);
			}
			return true;
		}
	}

	std::vector<Step> TilesetSteps()
	{
		return {
			{ FileType::Tileset, 1, "Collision shapes saved by name: Shape=\"1\" is <Rect/> and Shape=\"2\" is <Polygon>", &NameShapes },
		};
	}
}
