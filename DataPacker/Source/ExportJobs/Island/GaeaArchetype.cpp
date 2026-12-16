#include "GaeaArchetype.h"

#include "FileManager.h"


constexpr const wchar_t* kpwcGaeaDefaultPath = LR"(C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe)";
constexpr const char* kpcGaeaEnvVar = "GAEA3_PATH";

// Fallback normalized sea level used when a Sea node omits its Level field or when an archetype
// has no Sea node. Read per route in BakeRoute via ReadArchetypeSeaLevel and multiplied by
// fElevationMeters to derive the per-island beach offset.
constexpr float kfGaeaSeaLevelDefault = 0.1f;

// Overwrites every numeric "Seed" field in the archetype JSON with iSeed so Island.json's seed
// controls per-node randomness deterministically.
static void PatchArchetypeSeeds(nlohmann::json& rJson, int64_t iSeed)
{
	if (rJson.is_object())
	{
		for (auto& [rKey, rValue] : rJson.items())
		{
			if (rKey == "Seed" && rValue.is_number())
			{
				rValue = iSeed;
			}
			else
			{
				PatchArchetypeSeeds(rValue, iSeed);
			}
		}
	}
	else if (rJson.is_array())
	{
		for (nlohmann::json& rChild : rJson)
		{
			PatchArchetypeSeeds(rChild, iSeed);
		}
	}
}

// Recursive walker: finds the single node whose $type names a Gaea Route node and sets its
// "Choice" (0 = 1x1 single landmass, 1 = 2x1 dual band, 2 = 2x2 quad grid — see kpRouteSubdivisions
// in BakeIslandIntermediates.cpp). The on-disk
// archetype authors Choice at whatever the editor was last saved at; DataPacker always patches it
// per route so the bake is deterministic. riRouteNodeCount accumulates matches so the caller can
// assert exactly one Route node exists.
static void PatchArchetypeRoute(nlohmann::json& rJson, int64_t iChoice, int64_t& riRouteNodeCount)
{
	if (rJson.is_object())
	{
		auto it = rJson.find("$type");
		if (it != rJson.end() && it->is_string() && it->get<std::string>().starts_with("QuadSpinner.Gaea.Nodes.Route,"))
		{
			rJson["Choice"] = iChoice;
			++riRouteNodeCount;
		}
		for (auto& [rKey, rValue] : rJson.items())
		{
			PatchArchetypeRoute(rValue, iChoice, riRouteNodeCount);
		}
	}
	else if (rJson.is_array())
	{
		for (nlohmann::json& rChild : rJson)
		{
			PatchArchetypeRoute(rChild, iChoice, riRouteNodeCount);
		}
	}
}


std::filesystem::path ResolveGaeaExecutable()
{
	char* pcEnvValue = nullptr;
	size_t uiEnvSize = 0;
	_dupenv_s(&pcEnvValue, &uiEnvSize, kpcGaeaEnvVar);
	using ScopedEnvValue = std::unique_ptr<char, decltype([](char* pcValue) noexcept
	{
		std::free(pcValue);
	})>;
	ScopedEnvValue pcEnvValueOwner(pcEnvValue);
	if (pcEnvValueOwner != nullptr)
	{
		std::filesystem::path envPath(pcEnvValueOwner.get());
		if (std::filesystem::exists(envPath))
		{
			return envPath;
		}
	}

	std::filesystem::path defaultPath(kpwcGaeaDefaultPath);
	if (std::filesystem::exists(defaultPath))
	{
		return defaultPath;
	}

	throw std::runtime_error(std::format("Gaea.Swarm.exe not found. Set {} env var or install Gaea 3 to the default location ({}).", kpcGaeaEnvVar, defaultPath));
}

float ReadArchetypeSeaLevel(const std::filesystem::path& rTerrainFile)
{
	std::ifstream readStream(rTerrainFile);
	nlohmann::json terrainJson = nlohmann::json::parse(readStream);
	readStream.close();

	const nlohmann::json& rNodes = terrainJson.at("Assets").at("$values").at(0).at("Terrain").at("Nodes");
	for (const auto& [rKey, rNode] : rNodes.items())
	{
		if (!rNode.is_object() || !rNode.contains("$type"))
		{
			continue;
		}
		std::string type = rNode.at("$type").get<std::string>();
		if (type.starts_with("QuadSpinner.Gaea.Nodes.Sea"))
		{
			return rNode.value("Level", kfGaeaSeaLevelDefault);
		}
	}
	return kfGaeaSeaLevelDefault;
}

static nlohmann::json PatchedArchetype(const std::filesystem::path& rTerrainFile, const WorldDimensions& rDimensions, int64_t iSeed, int64_t iGaeaRouteChoice)
{
	std::ifstream readStream(rTerrainFile);
	nlohmann::json terrainJson = nlohmann::json::parse(readStream);
	readStream.close();

	nlohmann::json& rTerrain = terrainJson.at("Assets").at("$values").at(0).at("Terrain");
	rTerrain.at("Width") = rDimensions.fFootprintMeters;
	rTerrain.at("Height") = rDimensions.fElevationMeters;

	int64_t iRouteNodeCount = 0;
	PatchArchetypeRoute(terrainJson, iGaeaRouteChoice, iRouteNodeCount);
	if (iRouteNodeCount != 1)
	{
		throw std::runtime_error(std::format("Archetype \"{}\" has {} Gaea Route node(s); DataPacker expects exactly 1 to set the per-route subdivision Choice. Add a Route node to the graph (Choice 0 = 1x1, 1 = 2x1) or extend BakeIslandIntermediates for multi-Route archetypes.", rTerrainFile, iRouteNodeCount));
	}

	if (iSeed != 0)
	{
		PatchArchetypeSeeds(terrainJson, iSeed);
	}

	return terrainJson;
}

void PatchArchetype(const std::filesystem::path& rTerrainFile, const WorldDimensions& rDimensions, int64_t iSeed, int64_t iGaeaRouteChoice)
{
	nlohmann::json terrainJson = PatchedArchetype(rTerrainFile, rDimensions, iSeed, iGaeaRouteChoice);
	// Gaea 3 Swarm ignores --BuildPath whenever BuildDefinition.Output.Destination is authored in
	// the .terrain file; point it at the staged copy's parent directory so outputs land in staging.
	terrainJson.at("Assets").at("$values").at(0).at("BuildDefinition").at("Output")["Destination"] = common::ToString(rTerrainFile.parent_path().native());
	WriteEntireFile(rTerrainFile, terrainJson.dump(2));
}

static std::string ArchetypeIdentity(nlohmann::json terrainJson)
{
	nlohmann::json& rAsset = terrainJson.at("Assets").at("$values").at(0);
	if (rAsset.at("Terrain").contains("GraphTabs"))
	{
		for (nlohmann::json& rTab : rAsset.at("Terrain").at("GraphTabs").at("$values"))
		{
			rTab.erase("ViewportLocation");
		}
	}
	if (rAsset.contains("State"))
	{
		rAsset.at("State").erase("SelectedNode");
		rAsset.at("State").erase("Viewport");
	}
	if (rAsset.contains("BuildDefinition") && rAsset.at("BuildDefinition").contains("Output"))
	{
		rAsset.at("BuildDefinition").at("Output").erase("Destination");
	}
	if (terrainJson.contains("Metadata"))
	{
		terrainJson.at("Metadata").erase("DateLastBuilt");
		terrainJson.at("Metadata").erase("DateLastSaved");
		terrainJson.at("Metadata").erase("ModifiedVersion");
	}
	std::string canonical = terrainJson.dump();
	common::Sha256Hasher hasher;
	hasher.Update(std::as_writable_bytes(std::span(canonical)));
	std::array<uint8_t, 32> digest {};
	if (!hasher.Finish(digest))
	{
		throw std::runtime_error("Unable to hash effective island archetype");
	}
	std::string identity;
	for (uint8_t uiByte : digest)
	{
		identity += std::format("{:02x}", uiByte);
	}
	return identity;
}

std::string GetArchetypeIdentity(const std::filesystem::path& rTerrainFile, const WorldDimensions& rDimensions, int64_t iSeed, int64_t iGaeaRouteChoice)
{
	return ArchetypeIdentity(PatchedArchetype(rTerrainFile, rDimensions, iSeed, iGaeaRouteChoice));
}

std::string GetArchetypeIdentity(const std::filesystem::path& rPatchedTerrainFile)
{
	std::ifstream stream(rPatchedTerrainFile);
	return ArchetypeIdentity(nlohmann::json::parse(stream));
}
