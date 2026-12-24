#pragma once

#include "ExportJob.h"

class ExportModel : public ExportJob
{
public:

	static inline constexpr std::string_view kName = "Model";

	static std::optional<common::ChunkFlags_t> Handles(const std::filesystem::directory_entry& rDirectoryEntry);

	// Payload-struct sizes fold in so size-changing layout edits auto-dirty cached chunks; same-size reorders need the raw
	// version bumped, as does a change to the helpers below
	static constexpr int64_t kiVersion = Version(8 + sizeof(common::ModelVertex) + sizeof(common::MaterialInfo) + sizeof(common::ModelOutline) + sizeof(common::PackedModelHardpoint));

	// A .MODEL file's indices and vertices after trust-boundary validation; one index vector is filled, as
	// common::ModelHeader::UsesU16Indices selects for the vertex count. positions holds each vertex's default-pose
	// position for an animated scene, and is empty for a static one, whose vertices already hold them.
	struct ModelFile
	{
		std::vector<uint16_t> indices16;
		std::vector<uint32_t> indices32;
		std::vector<std::byte> vertices;
		std::vector<XMFLOAT3> positions;
	};

	// A .MODEL file's default-pose positions after the model alignment: top-down in .MODEL vertex order, and their z
	// range.
	struct AlignedPositions
	{
		std::vector<XMFLOAT2> topDown;
		float fMinimumZ = 0.0f;
		float fMaximumZ = 0.0f;
	};

	ExportModel(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile)
	: ExportJob(rChunkFlags, rFile, kiVersion)
	{
	}

	~ExportModel() override = default;

	// Records this job's content key for ExportHitShape after the base check. Discovery calls it serially.
	bool CheckDirty(const std::filesystem::path& rPackFile) override;

	// The largest horizontal distance from the origin over the hull vertices, and the hull's lowest z, both read from
	// the ModelOutline in the chunk bytes, which a fresh export and a cached chunk both hold. Valid after RunExport.
	float HullReach() const;
	float HullBottom() const;

	// The model job and the hit-shape job read and align the same input bytes through these helpers; only the model job
	// builds the hull.
	static std::string InputFingerprint(const std::filesystem::path& rModelPath);
	static void SetAlignment(common::ModelHeader& rModelHeader, const common::ModelMetadata& rMetadata);
	static ModelFile ReadModelFile(const std::filesystem::path& rModelPath);
	// Throws when an aligned position is not finite.
	static AlignedPositions AlignPositions(const ModelFile& rModelFile, const common::ModelHeader& rModelHeader);
	// The hull and z range of AlignPositions' result, with no navigation obstacle tag. Throws when the hull has fewer
	// than 3 or more than common::kiModelOutlineVertexMaximum corners or is not strictly convex counter-clockwise.
	static common::ModelOutline BuildHull(const ModelFile& rModelFile, const common::ModelHeader& rModelHeader);

	// Each discovered model job's content key, keyed by its .MODEL input path. Written only by CheckDirty during the
	// serial Model discovery, and read by ExportHitShape after every model job has finished.
	static inline std::unordered_map<std::wstring, std::string> sContentKeys;

protected:

	void Export() override;
	std::string GetInputFingerprint() const override;
};
