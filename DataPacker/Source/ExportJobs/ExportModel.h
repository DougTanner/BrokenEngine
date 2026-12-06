#pragma once

#include "ExportJob.h"

class ExportModel : public ExportJob
{
public:

	static inline constexpr std::string_view kName = "Model";

	static std::optional<common::ChunkFlags_t> Handles(const std::filesystem::directory_entry& rDirectoryEntry);

	// Payload-struct sizes fold in so size-changing layout edits auto-dirty cached chunks; same-size reorders need the raw version bumped
	static constexpr int64_t kiVersion = Version(6 + sizeof(common::ModelVertex) + sizeof(common::MaterialInfo) + sizeof(common::ModelOutline) + sizeof(common::PackedModelHardpoint));

	ExportModel(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile)
	: ExportJob(rChunkFlags, rFile, kiVersion)
	{
	}

	~ExportModel() override = default;

	// The largest horizontal distance from the origin over the hull vertices, and the hull's lowest z, both read from
	// the ModelOutline in the chunk bytes, which a fresh export and a cached chunk both hold. Valid after RunExport.
	float HullReach() const;
	float HullBottom() const;

protected:

	void Export() override;
	std::string GetInputFingerprint() const override;
};
