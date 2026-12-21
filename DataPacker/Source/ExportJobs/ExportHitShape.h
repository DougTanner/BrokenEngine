#pragma once

#include "ExportJob.h"

// Bakes one common::ModelHitShape per `.model.json` sidecar from the sidecar's "hitbox" value and, for a corner count,
// its sibling .MODEL's top-down silhouette. Runs after the Model type, whose discovery recorded the content keys this
// job checks.
class ExportHitShape : public ExportJob
{
public:

	static inline constexpr std::string_view kName = "HitShape";

	static std::optional<common::ChunkFlags_t> Handles(const std::filesystem::directory_entry& rDirectoryEntry);

	// The payload size folds in so a size-changing layout edit auto-dirties cached chunks; a same-size reorder, a change
	// to the silhouette or the outward steps that grow it, or a change to ExportModel's shared helpers needs the raw
	// version bumped
	static constexpr int64_t kiVersion = Version(10 + sizeof(common::ModelHitShape));

	ExportHitShape(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile)
	: ExportJob(rChunkFlags, rFile, kiVersion)
	{
	}

	~ExportHitShape() override = default;

protected:

	void Export() override;
	// The sibling model job's fingerprint. Throws when this run's Model discovery recorded no content key for that .MODEL
	// or a different one, so a hit shape never pairs with a hull packed from other input bytes.
	std::string GetInputFingerprint() const override;
};
