#pragma once

#include "ExportJob.h"

// Elevation max texel dimension = color (texturePixels) / kiElevationDivisor. Elevation is sampled
// by a vertex grid in Terrain.vert, so it doesn't need the per-texel resolution of color/normals.
// BakeIslandIntermediates downsamples Gaea's full-resolution elevation in-process to this ratio.
inline constexpr int64_t kiElevationDivisor = 4;

inline constexpr char kpcIslandAmbientOcclusion[] = "AmbientOcclusion.BC4_UNORM_BLOCK";
inline constexpr char kpcIslandColor[] = "Color.BC7_UNORM_BLOCK";
inline constexpr char kpcIslandMasks[] = "Masks.BC7_UNORM_BLOCK";
inline constexpr char kpcIslandNormals[] = "Normals.BC5_UNORM_BLOCK";

class ExportIsland : public ExportJob
{
public:

	static inline constexpr std::string_view kName = "Islands";

	static std::optional<common::ChunkFlags_t> Handles(const std::filesystem::directory_entry& rDirectoryEntry);

	// The project's TuningConstants.json kiIslandScalePermille, which MainThread stores before constructing any job.
	static inline int64_t siIslandScalePermille = 0;

	// The job version governs the chunk payload only (heightmap RG16 quantize, mesh XY, indices, map thumbnail,
	// valid-area hull) — the BC texture encode is versioned separately by kiTextureVersion below, so a payload bump
	// re-packs chunks without rewriting the tracked island textures.
	ExportIsland(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile)
	: ExportJob(rChunkFlags, rFile, common::FoldContractVersion(Version(46), common::IslandBakeContractHash(siIslandScalePermille)))
	{
	}

	~ExportIsland() override = default;

	// Governs both the four BC encodes (AmbientOcclusion / Color / Normals / Masks) and BeachPass,
	// joining publication identity, GetTextureFingerprint(), and GetInputFingerprint(). Deliberately a
	// plain int64_t rather than Version(...): folding in sizeof(common::ChunkHeader) would retie the
	// encode to every unrelated chunk-header layout change, re-encoding and rewriting every
	// Git-tracked island texture for a change that cannot alter a single texel. Changing
	// common::kfUnderwaterMaskThresholdMeters still requires manually bumping this version when
	// re-encoding tracked BC textures.
	static constexpr int64_t kiTextureVersion = 8;

	bool CheckDirty(const std::filesystem::path& rPackFile) override;
	static bool HasAuthorTextureProof(const std::filesystem::path& rLeaf);

protected:

	std::string GetInputFingerprint() const override;
	void Export() override;
	void UpdateCacheMetadata() override;
	void CleanupOnFailure() override;

private:

	std::filesystem::path GetTextureMarkerPath() const;
	std::string GetTextureFingerprint() const;
	bool AreTextureOutputsPresent() const;
	bool AreTexturesFresh() const;

	std::string mExportedTextureFingerprint;
};
