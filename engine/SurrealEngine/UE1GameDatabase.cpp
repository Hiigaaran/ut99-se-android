
#include "Precomp.h"
#include "UE1GameDatabase.h"
#include "Utils/SHA1Sum.h"
#include <iostream>
#include <fstream>

// File version of a UE1 package (uint32 tag 0x9E2A83C1, then uint16 version), or -1.
static int ReadPackageFileVersion(const fs::path& path)
{
	std::ifstream file(path, std::ios::binary);
	unsigned char header[6] = {};
	if (!file.read(reinterpret_cast<char*>(header), sizeof(header)))
		return -1;
	uint32_t tag = header[0] | (header[1] << 8) | (header[2] << 16) | ((uint32_t)header[3] << 24);
	if (tag != 0x9E2A83C1)
		return -1;
	return header[4] | (header[5] << 8);
}

// No executable SHA1 is known for UT 400 (the 1999 CD release). Its packages are the only ones
// with Botpack.u at package version 68: every patch from 432 on saves version 69.
static bool IsUT400Folder(const fs::path& systemPath)
{
	return fs::exists(systemPath / "Botpack.u") && ReadPackageFileVersion(systemPath / "Core.u") == 68;
}

std::pair<KnownUE1Games, std::string> FindUE1GameInPath(const std::string& ue1_game_root_folder_path)
{
	if (ue1_game_root_folder_path.empty())
		return std::make_pair(KnownUE1Games::UE1_GAME_NOT_FOUND, "");

	if (!fs::exists(ue1_game_root_folder_path) || !fs::is_directory(ue1_game_root_folder_path))
		return std::make_pair(KnownUE1Games::UE1_GAME_NOT_FOUND, "");

	const auto UE1GameSystemPath = fs::path(ue1_game_root_folder_path) / "System";
	const auto UE1GameSystem64Path = fs::path(ue1_game_root_folder_path) / "System64";

	for (auto& executable_name : knownUE1ExecutableNames)
	{
		auto executablePath = UE1GameSystemPath / executable_name;
		auto executablePath64 = UE1GameSystem64Path / executable_name;

		std::string sha1sum = SHA1Sum::of_file(executablePath);
		std::string sha1sum64 = SHA1Sum::of_file(executablePath64);

		// If sha1sum is empty this means that the file doesn't exist
		if (sha1sum.empty() && sha1sum64.empty())
			continue;

		// Now check whether there is a match within the database or not
		const auto it = !sha1sum64.empty() ? SHA1Database.find(sha1sum64) : SHA1Database.find(sha1sum);
		
		if (it == SHA1Database.end())
		{
			if ((executable_name == "UnrealTournament.exe" || executable_name.rfind("ut-bin", 0) == 0) && IsUT400Folder(UE1GameSystemPath))
			{
				std::cout << "Unknown " << executable_name << " with version 68 packages: Unreal Tournament 400" << std::endl;
				return std::make_pair(KnownUE1Games::UT99_400, executable_name);
			}
			return std::make_pair(KnownUE1Games::UE1_GAME_NOT_FOUND, "");
		}

		// Hack: Tactical-Ops has a version that contains the exact same UTv469d executable. Handle that here
		if (it->second == KnownUE1Games::UT99_469d && executable_name == "TacticalOps.exe")
			return std::make_pair(KnownUE1Games::TACTICAL_OPS_469, executable_name);
		return std::make_pair(it->second, executable_name);
	}

	// We got nothing here
	return std::make_pair(KnownUE1Games::UE1_GAME_NOT_FOUND, "");
}