#pragma once

#include <array>
#include <istream>
#include <sstream>
#include <string>
#include <string_view>

// rapidobj rejects a whole file on any keyword it does not know, such as the c and sm feature lines some meshes carry
inline std::string StripUnsupportedObjLines(std::istream& input)
{
	static constexpr std::array<std::string_view, 12> supported = { "v", "vt", "vn", "f", "l", "p", "o", "g", "s", "usemtl", "mtllib", "#" };

	std::ostringstream output;
	std::string line;
	while (std::getline(input, line)) {
		size_t start = line.find_first_not_of(" \t");
		if (start == std::string::npos) {
			output << '\n';
			continue;
		}
		size_t end = line.find_first_of(" \t\r", start);
		std::string_view keyword = std::string_view(line).substr(start, end == std::string::npos ? std::string::npos : end - start);
		bool known = keyword.front() == '#';
		for (std::string_view candidate : supported)
			known = known || keyword == candidate;
		// keep a blank line so parse errors still report the original line number
		output << (known ? line : std::string()) << '\n';
	}
	return output.str();
}
