#pragma once

#include "BakeIslandIntermediates.h" // WorldDimensions

// GaeaArchetype owns Gaea 3 patching and executable resolution. This header is JSON-free:
// implementations parse .terrain internally without exposing tinygltf/nlohmann types. ResolveTerrain
// stays in BakeIslandIntermediates.cpp because Island.json resolution accepts parsed nlohmann::json.

// Resolves Gaea.Swarm.exe: GAEA3_PATH env var first, then the default install location. Throws if
// neither exists.
std::filesystem::path ResolveGaeaExecutable();

// Walks Terrain.Nodes for the Sea node and returns its Level (normalized [0,1] where Gaea places the
// water surface within the [0,1] elevation range). Returns kfGaeaSeaLevelDefault when the Level key or
// Sea node is absent — Gaea omits Level from the JSON at the editor default (~0.0995), and sea-less
// archetypes share the same default beach reference.
float ReadArchetypeSeaLevel(const std::filesystem::path& rTerrainFile);

// Patches the per-route archetype copy: Terrain.{Width,Height}, the Gaea Route node's Choice (the
// subdivision selector for this route), every per-node Seed (only when iSeed != 0; iSeed == 0 is the
// "use the archetype's per-node Seed values as authored" sentinel so you can A/B against Gaea's editor
// preview without DataPacker overwriting them), and BuildDefinition.Output.Destination from
// rTerrainFile.parent_path(). The Sea node's Level is intentionally NOT patched — it is read
// separately by ReadArchetypeSeaLevel and consumed by the post-bake elevation math so the Gaea editor
// preview and the in-game terrain agree on the water surface position. Each route works on its own
// staged PatchedArchetype.terrain copy, so the on-disk source archetype is never mutated.
void PatchArchetype(const std::filesystem::path& rTerrainFile, const WorldDimensions& rDimensions, int64_t iSeed, int64_t iGaeaRouteChoice);

std::string GetArchetypeIdentity(const std::filesystem::path& rTerrainFile, const WorldDimensions& rDimensions, int64_t iSeed, int64_t iGaeaRouteChoice);

std::string GetArchetypeIdentity(const std::filesystem::path& rPatchedTerrainFile);
