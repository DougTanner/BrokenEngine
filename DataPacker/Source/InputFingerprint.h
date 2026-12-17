#pragma once

enum class InputFingerprintMode
{
	kRaw,
	kTextCrLf,
};

class InputFingerprintCache
{
public:

	struct FileIdentity
	{
		uint32_t uiVolumeSerialNumber = 0;
		uint64_t uiFileId = 0;

		bool operator==(const FileIdentity&) const = default;
	};

	struct FileIdentityHash
	{
		size_t operator()(const FileIdentity& rIdentity) const noexcept
		{
			size_t uiHash = std::hash<uint64_t> {}(rIdentity.uiFileId);
			uiHash ^= std::hash<uint32_t> {}(rIdentity.uiVolumeSerialNumber) + 0x9e3779b97f4a7c15ui64 + (uiHash << 6) + (uiHash >> 2);
			return uiHash;
		}
	};

	// Holds FILE_SHARE_READ handles for every input fingerprinted or pinned on the calling thread during an export,
	// blocking concurrent write, delete, and rename-over-path mutations until pins are released.
	class [[nodiscard]] ScopedInputPins
	{
	public:

		ScopedInputPins();
		~ScopedInputPins();

		ScopedInputPins(const ScopedInputPins&) = delete;
		ScopedInputPins& operator=(const ScopedInputPins&) = delete;
		ScopedInputPins(ScopedInputPins&&) = delete;
		ScopedInputPins& operator=(ScopedInputPins&&) = delete;

		void ReleaseAll();

	private:

		friend class InputFingerprintCache;

		void Retain(const FileIdentity& rIdentity, common::ScopedHandle&& rHandle);
		bool Contains(const FileIdentity& rIdentity) const;

		std::unordered_map<FileIdentity, common::ScopedHandle, FileIdentityHash> mPinnedHandles;
	};

	InputFingerprintCache(const std::filesystem::path& rCacheFile);
	~InputFingerprintCache();

	std::string Get(const std::filesystem::path& rPath, InputFingerprintMode eMode = InputFingerprintMode::kRaw);
	std::string GetUnpinned(const std::filesystem::path& rPath, InputFingerprintMode eMode = InputFingerprintMode::kRaw, bool bUpdateCache = true);
	std::string GetPersistent(const std::filesystem::path& rPath);
	void Pin(const std::filesystem::path& rPath);
	bool IsPinned(const std::filesystem::path& rPath) const;
	void RequirePinned(const std::filesystem::path& rPath) const;

private:

	struct FileSnapshot
	{
		uintmax_t uiSize = 0;
		int64_t iLastWriteTime = 0;
		int64_t iCreationTime = 0;
		int64_t iChangeTime = 0;
		uint64_t uiFileId = 0;
		uint32_t uiVolumeSerialNumber = 0;

		bool operator==(const FileSnapshot&) const = default;
	};

	struct OpenedFile
	{
		common::ScopedHandle pHandle;
		FileSnapshot snapshot;
	};

	struct CachedFingerprint
	{
		FileSnapshot snapshot;
		std::string fingerprint;
	};

	enum class GetFlags : uint8_t
	{
		kPin = 0x01,
		kUpdateCache = 0x02,
	};

	std::string GetUnlocked(const std::filesystem::path& rPath, InputFingerprintMode eMode, common::Flags<GetFlags> flags);
	std::string GetFile(const std::filesystem::path& rPath, InputFingerprintMode eMode, common::Flags<GetFlags> flags);
	std::string GetPersistentFile(const std::filesystem::path& rPath);
	std::string GetDirectory(const std::filesystem::path& rPath, common::Flags<GetFlags> flags);
	void Load();
	void Save();

	static OpenedFile OpenAndSnapshot(const std::filesystem::path& rPath);
	static std::string PathKey(const std::filesystem::path& rPath, InputFingerprintMode eMode);

	static inline thread_local ScopedInputPins* spActiveInputPins = nullptr;

	std::filesystem::path mCacheFile;
	bool mbDirty = false;
	std::mutex mMutex;
	std::unordered_map<std::string, CachedFingerprint> mCachedFingerprints;
};

std::string FinishFingerprint(common::Sha256Hasher& rHasher);
