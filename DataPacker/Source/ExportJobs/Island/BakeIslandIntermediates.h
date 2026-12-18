#pragma once

// Prepass validates published island routes; explicit authoring may run dirty Gaea/split stages,
// copy geometry, encode BC textures, and publish BakedIsland.json. Throws on failure.
void BakeIslandIntermediates();

struct WorldDimensions
{
	float fFootprintMeters = 0.0f;   // Isotropic horizontal extent (Gaea Terrain.Width)
	float fElevationMeters = 0.0f;   // Total vertical span in meters (Gaea Terrain.Height); per-island sea floor sits at -(Level × elevationMeters), where Level is read from the archetype's Sea node (fallback kfGaeaSeaLevelDefault if absent)
};

// Post-crop dimensions written into each chunk leaf's BakedDimensions.json by the Gaea bake.
// `fWidthMeters` / `fHeightMeters` are anisotropic (cropped chunk extent in world meters);
// `iCropX/Y/Width/Height` describe the sub-rect of the original `iFullTexturePixels`-square
// Gaea bake that this chunk kept (for a 2x1 route, the left/right half's crop). Used by
// PublishedIslandBake to size AmbientOcclusion.r16 and crop Color, Normals, and Masks before BC
// encoding, and by ExportIsland to build chunks. The route's shared full-resolution texture sources
// are derived from the leaf's location in the Gaea cache.
struct BakedDimensions
{
	float fWidthMeters = 0.0f;
	float fHeightMeters = 0.0f;
	float fElevationMeters = 0.0f;
	int64_t iCropX = 0;
	int64_t iCropY = 0;
	int64_t iCropWidth = 0;
	int64_t iCropHeight = 0;
	int64_t iFullTexturePixels = 0;
};

inline constexpr char kpcBakedDimensionsFile[] = "BakedDimensions.json";
// ExportTexture enforces the mip ceiling; thumbnail generation reads mip 2, setting the minimum.
inline constexpr int64_t kiIslandThumbnailMinimumMipCount = 3;
inline constexpr int64_t kiIslandThumbnailMaximumMipCount = 15;

// Reads the canonical source leaf dimensions after route validation; throws if missing or malformed.
BakedDimensions ReadBakedDimensions(const std::filesystem::path& rLeafFolder);
std::string GetBakedDimensionsFingerprint(const std::filesystem::path& rLeafFolder);

struct UnscaledIslandLeaf
{
	BakedDimensions baked;
	int64_t iElevationWidth = 0;
	int64_t iElevationHeight = 0;
	int64_t iThumbnailWidth = 0;
	int64_t iThumbnailHeight = 0;
	float fMetersPerTexelX = 0.0f;
	float fMetersPerTexelY = 0.0f;
	std::vector<float> elevationMeters;
};

UnscaledIslandLeaf LoadUnscaledIslandLeaf(const std::filesystem::path& rLeafFolder);

struct ProcessedMesh
{
	std::vector<float> positionsXYZ;
	std::vector<uint32_t> indices;
};

ProcessedMesh BuildPostBeachProcessedMesh(const std::filesystem::path& rLeafFolder, std::span<const float> unscaledHeightmap, int64_t iElevationWidth, int64_t iElevationHeight, float fWidthMeters, float fHeightMeters);

// CCW convex hull of pixels at or above common::kfUnderwaterMaskThresholdMeters in island-local meters
// (origin at center, +Y north). Throws if fewer than 3 vertices survive.
std::vector<XMFLOAT2> BuildIslandValidAreaHull(const std::filesystem::path& rLeafFolder, std::span<const float> heightmapData, int64_t iWidth, int64_t iHeight, float fFootprintXMeters, float fFootprintYMeters);

// Computes the inflated BC mip-chain byte size and throws if it or its zlib compressBound exceeds uLong.
int64_t ValidateIslandTextureInflatedByteSize(const std::filesystem::path& rFile, VkFormat vkFormat, int64_t iWidth, int64_t iHeight, int64_t iMipCount);

struct IslandChunkPayloadSizes
{
	int64_t iHeightmapBytes = 0;
	int64_t iMeshPositionBytes = 0;
	int64_t iMeshIndexBytes = 0;
	int64_t iThumbnailDimensionBytes = 0;
	int64_t iThumbnailPixelBytes = 0;
	int64_t iValidAreaBytes = 0;
	int64_t iTotalBytes = 0;
};

IslandChunkPayloadSizes ComputeValidatedIslandChunkPayloadSizes(const std::filesystem::path& rLeafFolder, int64_t iHeightmapWidth, int64_t iHeightmapHeight, int64_t iMeshVertexCount, int64_t iMeshIndexCount, int64_t iThumbnailWidth, int64_t iThumbnailHeight, int64_t iValidAreaVertexCount);

// Maps a source-tree island path (`.../Islands/<island>/...`) into the single mutable Gaea cache.
// Raw and author split intermediates live in the cache; delivered geometry lives in the source tree.
std::filesystem::path GetIslandCachePath(const std::filesystem::path& rSourcePath);

// Maps a source-tree island path into the parallel diagnostics tree used for JPEG sidecars.
std::filesystem::path GetIslandDiagnosticsPath(const std::filesystem::path& rSourcePath);
