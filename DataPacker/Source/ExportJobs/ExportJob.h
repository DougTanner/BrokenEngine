#pragma once

class ExportJob
{
public:

	// Version magic number for export format validation
	static constexpr int64_t kiMagic = 0xDA7ACCCC;

	// Folds in the chunk-header size so a header-layout change auto-invalidates every cache.
	static constexpr int64_t Version(int64_t iRaw) { return iRaw + sizeof(common::ChunkHeader); }

	ExportJob(common::ChunkFlags_t rChunkFlags, const std::filesystem::path& rFile, int64_t iVersion);
	ExportJob(ExportJob&& rToMove) noexcept = default;
	ExportJob& operator=(ExportJob&& rToMove) noexcept = default;
	virtual ~ExportJob() = default;

	ExportJob() = delete;
	ExportJob(const ExportJob& rToCopy) = delete;
	ExportJob& operator=(const ExportJob& rToCopy) = delete;

	virtual bool CheckDirty(const std::filesystem::path& rPackFile);
	std::vector<std::byte>& RunExport();
	bool ReadCachedChunk(std::vector<std::byte>& rHeaderAndData) const;

	std::filesystem::path GetCacheDirectory() const;
	std::filesystem::path GetChunkFile() const;
	std::filesystem::path GetCacheMetadataFile() const;

	// Output-freshness marker sidecar, shared by producers whose generated outputs are tracked in the checkout.
	// Plain text (no magic / version prefix): the stored bytes are the whole comparison, and the caller puts its
	// own version inside the fingerprint string, so a stale marker can never compare equal.
	static std::optional<std::string> ReadMarkerFile(const std::filesystem::path& rPath);
	static void WriteMarkerFile(const std::filesystem::path& rPath, std::string_view fingerprint);

	int64_t miId = 0;
	int64_t miVersion = 0;
	bool mbDirty = false;
	common::ChunkFlags_t mChunkFlags;

	std::filesystem::path mInputPath;
	std::filesystem::path mRelativeDirectory;
	std::string mRelativeFile;
	// Set by CaptureInputFingerprint() in CheckDirty and RunExport; empty until fingerprinting succeeds.
	std::string mContentKey;

	std::future<std::vector<std::byte>&> mFuture;

	common::crc_t mCrc = 0;
	// The chunk body CRC CheckDirty read from the .meta; meaningful on a clean job.
	common::crc_t muiCachedChunkCrc = 0;

protected:

	// Folders above the input directory do not count, so a match never depends on where the checkout is stored.
	// rFile must lie below one of mpInputDirectories, which end the walk.
	static bool IsBelowFolder(const std::filesystem::path& rFile, std::string_view folderName);

	virtual void Export() = 0;
	virtual void CleanupOnFailure() {}
	virtual std::string GetInputFingerprint() const;
	virtual void UpdateCacheMetadata() {}

	std::tuple<common::ChunkHeader*, std::span<std::byte>> AllocateHeaderAndData(int64_t iDataSize);

	std::vector<std::byte> mHeaderAndData;

private:

	// Computes the input fingerprint and updates mContentKey from content fingerprints only, so trees with
	// equal inputs resolve to one cache entry and trees with different inputs keep separate entries.
	std::string CaptureInputFingerprint();
};

template <typename T>
concept IsExportJob =
	std::derived_from<T, ExportJob> &&
	requires
	{
		{ T::kName } -> std::convertible_to<std::string_view>;
	} &&
	requires (const std::filesystem::directory_entry& rEntry)
	{
		{ T::Handles(rEntry) } -> std::same_as<std::optional<common::ChunkFlags_t>>;
	};
