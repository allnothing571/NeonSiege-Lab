#define SDL_MAIN_HANDLED

#include <iostream>
#include <string_view>

#include "GameApplication.h"
#include "core/RogueliteContentVersion.h"

int main(int argc, char* argv[]) {
	bool smokeTest = false;
	neon::RogueliteContentVersion contentVersion =
		neon::RogueliteContentVersion::Original;
	bool contentVersionSpecified = false;

	constexpr std::string_view versionFlag =
		"--roguelite-content-version";
	constexpr std::string_view versionPrefix =
		"--roguelite-content-version=";

	for (int i = 1; i < argc; ++i) {
		const std::string_view arg(argv[i]);
		if (arg == "--smoke-test") {
			smokeTest = true;
		}
		else if (arg == versionFlag) {
			std::cerr << "Error: Missing value for --roguelite-content-version (expected =1 or =2)\n";
			return 1;
		}
		else if (arg.size() >= versionPrefix.size() &&
			arg.substr(0, versionPrefix.size()) == versionPrefix) {
			if (contentVersionSpecified) {
				std::cerr << "Error: Duplicate --roguelite-content-version argument.\n";
				return 1;
			}
			const std::string_view val =
				arg.substr(versionPrefix.size());
			if (val == "1") {
				contentVersion =
					neon::RogueliteContentVersion::Original;
				contentVersionSpecified = true;
			}
			else if (val == "2") {
				contentVersion =
					neon::RogueliteContentVersion::Extended;
				contentVersionSpecified = true;
			}
			else {
				std::cerr << "Error: Invalid --roguelite-content-version value: '"
					<< val << "' (expected 1 or 2)\n";
				return 1;
			}
		}
		// Unrelated arguments are ignored for backward compatibility.
	}

	return runNeonSiege(smokeTest, contentVersion);
}
