#include "ObjText.h"
#include "rapidobj/rapidobj.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>
#include <string>

namespace
{
	int failures = 0;

	void Check(bool condition, const std::string& message)
	{
		if (!condition) {
			std::printf("FAIL %s\n", message.c_str());
			failures++;
		}
	}

	const char* MESH_WITH_FEATURE_LINES =
		"# triangle with cone and feature markup\n"
		"v 0 0 0\n"
		"v 1 0 0\n"
		"v 0 1 0\n"
		"vn 0 0 1\n"
		"\n"
		"f 1//1 2//1 3//1\n"
		"c 1 1.5\n"
		"sm 1 2 \n"
		"  c 2 1\r\n";

	void TestStripsOnlyUnsupportedLines()
	{
		std::istringstream input(MESH_WITH_FEATURE_LINES);
		std::string stripped = StripUnsupportedObjLines(input);
		Check(stripped.find("c 1") == std::string::npos, "c lines removed");
		Check(stripped.find("sm 1") == std::string::npos, "sm lines removed");
		Check(stripped.find("f 1//1 2//1 3//1") != std::string::npos, "faces kept");
		Check(stripped.find("vn 0 0 1") != std::string::npos, "normals kept");
		Check(std::count(stripped.begin(), stripped.end(), '\n') == 10, "line count kept for error reporting");
	}

	void TestFilteredFileParses()
	{
		std::istringstream raw(MESH_WITH_FEATURE_LINES);
		Check(bool(rapidobj::ParseStream(raw).error), "raw file is rejected by rapidobj");

		std::istringstream input(MESH_WITH_FEATURE_LINES);
		std::istringstream filtered(StripUnsupportedObjLines(input));
		rapidobj::Result result = rapidobj::ParseStream(filtered, rapidobj::MaterialLibrary::Ignore());
		Check(!result.error, "filtered file parses");
		Check(result.attributes.positions.size() == 9, "three positions");
		Check(result.shapes.size() == 1 && result.shapes[0].mesh.indices.size() == 3, "one triangle");
	}
}

int main()
{
	TestStripsOnlyUnsupportedLines();
	TestFilteredFileParses();

	if (failures == 0)
		std::printf("all obj text tests passed\n");
	return failures == 0 ? 0 : 1;
}
