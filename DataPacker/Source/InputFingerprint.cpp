#include "InputFingerprint.h"

#include "FileManager.h"


std::string FinishFingerprint(common::Sha256Hasher& rHasher)
{
	std::array<uint8_t, 32> digest {};
	if (!rHasher.Finish(digest))
	{
		throw std::runtime_error("Unable to compute fingerprint hash");
	}
	std::string result;
	result.reserve(64);
	for (int64_t iByte : digest)
	{
		result += std::format("{:02x}", iByte);
	}
	return result;
}

static std::string HashHandleContents(HANDLE handleFile, const std::filesystem::path& rPath, InputFingerprintMode eMode, uintmax_t uiExpectedSize)
{
	common::Sha256Hasher hasher;
	std::vector<std::byte> buffer(64 * 1'024);
	std::vector<std::byte> normalizedBuffer;
	if (eMode == InputFingerprintMode::kTextCrLf)
	{
		normalizedBuffer.resize(static_cast<size_t>(std::ssize(buffer) * 2 + 2));
	}
	bool bPendingCarriageReturn = false;
	uintmax_t uiTotalBytesRead = 0;
	while (true)
	{
		DWORD uiBytesRead = 0;
		if (ReadFile(handleFile, buffer.data(), static_cast<DWORD>(std::ssize(buffer)), &uiBytesRead, nullptr) == FALSE)
		{
			int64_t iError = GetLastError();
			throw std::runtime_error(std::format("Failed to fingerprint \"{}\": {}", rPath, common::ErrorMessage(std::error_code(static_cast<int>(iError), std::system_category()))));
		}
		if (uiBytesRead == 0)
		{
			break;
		}
		int64_t iByteCount = static_cast<int64_t>(uiBytesRead);
		uiTotalBytesRead += uiBytesRead;
		if (eMode == InputFingerprintMode::kRaw)
		{
			hasher.Update(std::span(buffer).first(static_cast<size_t>(iByteCount)));
			continue;
		}

		int64_t iNormalizedByteCount = 0;
		for (int64_t i = 0; i < iByteCount; ++i)
		{
			std::byte uiByte = buffer.at(i);
			if (bPendingCarriageReturn)
			{
				normalizedBuffer.at(iNormalizedByteCount++) = static_cast<std::byte>('\r');
				normalizedBuffer.at(iNormalizedByteCount++) = static_cast<std::byte>('\n');
				bPendingCarriageReturn = false;
				if (uiByte == static_cast<std::byte>('\n'))
				{
					continue;
				}
			}
			if (uiByte == static_cast<std::byte>('\r'))
			{
				bPendingCarriageReturn = true;
			}
			else if (uiByte == static_cast<std::byte>('\n'))
			{
				normalizedBuffer.at(iNormalizedByteCount++) = static_cast<std::byte>('\r');
				normalizedBuffer.at(iNormalizedByteCount++) = static_cast<std::byte>('\n');
			}
			else
			{
				normalizedBuffer.at(iNormalizedByteCount++) = uiByte;
			}
		}
		hasher.Update(std::span(normalizedBuffer).first(static_cast<size_t>(iNormalizedByteCount)));
	}
	if (uiTotalBytesRead != uiExpectedSize)
	{
		throw std::runtime_error(std::format("Failed to fingerprint \"{}\": read {} bytes, expected {}", rPath, uiTotalBytesRead, uiExpectedSize));
	}
	if (bPendingCarriageReturn)
	{
		std::array<std::byte, 2> crLf {static_cast<std::byte>('\r'), static_cast<std::byte>('\n')};
		hasher.Update(crLf);
	}
	return FinishFingerprint(hasher);
}

constexpr const char* kpcPersistentFingerprintMagic = "DataPackerInputFingerprint";
constexpr int64_t kiPersistentFingerprintVersion = 2;
constexpr int64_t kiMaximumPersistentFingerprintBytes = 4 * 1'024;

constexpr const char* kpcFingerprintCacheMagic = "DataPackerFingerprintCache";
constexpr int64_t kiFingerprintCacheVersion = 1;
constexpr int64_t kiMaximumFingerprintCacheBytes = 64 * 1'024 * 1'024;

static bool IsSha256(std::string_view fingerprint)
{
	return fingerprint.size() == 64 && std::ranges::all_of(fingerprint, [](char cCharacter)
	{
		return (cCharacter >= '0' && cCharacter <= '9') || (cCharacter >= 'a' && cCharacter <= 'f');
	});
}


InputFingerprintCache::ScopedInputPins::ScopedInputPins()
{
	ASSERT(spActiveInputPins == nullptr);
	spActiveInputPins = this;
}

InputFingerprintCache::ScopedInputPins::~ScopedInputPins()
{
	spActiveInputPins = nullptr;
}

void InputFingerprintCache::ScopedInputPins::ReleaseAll()
{
	mPinnedHandles.clear();
}

void InputFingerprintCache::ScopedInputPins::Retain(const FileIdentity& rIdentity, common::ScopedHandle&& rHandle)
{
	mPinnedHandles.try_emplace(rIdentity, std::move(rHandle));
}

bool InputFingerprintCache::ScopedInputPins::Contains(const FileIdentity& rIdentity) const
{
	return mPinnedHandles.contains(rIdentity);
}

InputFingerprintCache::InputFingerprintCache(const std::filesystem::path& rCacheFile)
: mCacheFile(rCacheFile)
{
	Load();
}

InputFingerprintCache::~InputFingerprintCache()
{
	try
	{
		Save();
	}
	catch (const std::exception& rException)
	{
		LOG(kDefault, kWarning, "Failed to save fingerprint cache \"{}\": {}", mCacheFile, common::Utf8ToWide(rException.what()));
	}
}

void InputFingerprintCache::Load()
{
	try
	{
		std::error_code cacheSizeError;
		uintmax_t uiCacheSize = std::filesystem::file_size(mCacheFile, cacheSizeError);
		if (cacheSizeError)
		{
			return;
		}
		if (uiCacheSize > kiMaximumFingerprintCacheBytes)
		{
			return;
		}
		std::ifstream cacheStream(mCacheFile);
		nlohmann::json cache;
		cacheStream >> cache;
		if (cache.at("magic") != kpcFingerprintCacheMagic)
		{
			return;
		}
		if (cache.at("version") != kiFingerprintCacheVersion)
		{
			return;
		}
		for (const nlohmann::json& rEntry : cache.at("entries"))
		{
			std::string fingerprint = rEntry.at("fingerprint").get<std::string>();
			if (!IsSha256(fingerprint))
			{
				continue;
			}
			FileSnapshot snapshot
			{
				.uiSize = rEntry.at("size").get<uintmax_t>(),
				.iLastWriteTime = rEntry.at("lastWriteTime").get<int64_t>(),
				.iCreationTime = rEntry.at("creationTime").get<int64_t>(),
				.iChangeTime = rEntry.at("changeTime").get<int64_t>(),
				.uiFileId = rEntry.at("fileId").get<uint64_t>(),
				.uiVolumeSerialNumber = rEntry.at("volumeSerialNumber").get<uint32_t>(),
			};
			mCachedFingerprints.insert_or_assign(rEntry.at("path").get<std::string>(), CachedFingerprint {.snapshot = snapshot, .fingerprint = std::move(fingerprint)});
		}
	}
	catch (const std::exception&)
	{
		// A missing or malformed cache falls back to content hashing.
		mCachedFingerprints.clear();
	}
}

void InputFingerprintCache::Save()
{
	if (!mbDirty)
	{
		return;
	}
	// Sorted output keeps a rewrite of unchanged content byte-identical in the cross-worktree shared cache.
	std::vector<const std::pair<const std::string, CachedFingerprint>*> sortedEntries;
	sortedEntries.reserve(static_cast<size_t>(std::ssize(mCachedFingerprints)));
	for (const std::pair<const std::string, CachedFingerprint>& rEntry : mCachedFingerprints)
	{
		sortedEntries.push_back(&rEntry);
	}
	std::ranges::sort(sortedEntries, [](const std::pair<const std::string, CachedFingerprint>* pLeft, const std::pair<const std::string, CachedFingerprint>* pRight)
	{
		return pLeft->first < pRight->first;
	});
	nlohmann::json entries = nlohmann::json::array();
	for (const std::pair<const std::string, CachedFingerprint>* pEntry : sortedEntries)
	{
		const CachedFingerprint& rCached = pEntry->second;
		entries.push_back(nlohmann::json
		{
			{"path", pEntry->first},
			{"size", rCached.snapshot.uiSize},
			{"lastWriteTime", rCached.snapshot.iLastWriteTime},
			{"creationTime", rCached.snapshot.iCreationTime},
			{"changeTime", rCached.snapshot.iChangeTime},
			{"fileId", rCached.snapshot.uiFileId},
			{"volumeSerialNumber", rCached.snapshot.uiVolumeSerialNumber},
			{"fingerprint", rCached.fingerprint},
		});
	}
	nlohmann::json cache
	{
		{"magic", kpcFingerprintCacheMagic},
		{"version", kiFingerprintCacheVersion},
		{"entries", std::move(entries)},
	};
	WriteEntireFile(mCacheFile, cache.dump());
	mbDirty = false;
}

std::string InputFingerprintCache::Get(const std::filesystem::path& rPath, InputFingerprintMode eMode)
{
	std::scoped_lock lock(mMutex);
	return GetUnlocked(rPath, eMode, {GetFlags::kPin, GetFlags::kUpdateCache});
}

std::string InputFingerprintCache::GetUnpinned(const std::filesystem::path& rPath, InputFingerprintMode eMode, bool bUpdateCache)
{
	if (!bUpdateCache)
	{
		return GetUnlocked(rPath, eMode, {});
	}
	std::scoped_lock lock(mMutex);
	return GetUnlocked(rPath, eMode, GetFlags::kUpdateCache);
}

std::string InputFingerprintCache::GetPersistent(const std::filesystem::path& rPath)
{
	std::scoped_lock lock(mMutex);
	return GetPersistentFile(rPath);
}

void InputFingerprintCache::Pin(const std::filesystem::path& rPath)
{
	if (spActiveInputPins == nullptr)
	{
		return;
	}
	OpenedFile opened = OpenAndSnapshot(rPath);
	spActiveInputPins->Retain(FileIdentity {.uiVolumeSerialNumber = opened.snapshot.uiVolumeSerialNumber, .uiFileId = opened.snapshot.uiFileId}, std::move(opened.pHandle));
}

bool InputFingerprintCache::IsPinned(const std::filesystem::path& rPath) const
{
	if (spActiveInputPins == nullptr)
	{
		return false;
	}
	HANDLE handleFile = CreateFileW(rPath.native().c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (handleFile == INVALID_HANDLE_VALUE)
	{
		return false;
	}
	common::ScopedHandle pFileHandle(handleFile);
	BY_HANDLE_FILE_INFORMATION fileInfo {};
	if (GetFileInformationByHandle(pFileHandle.get(), &fileInfo) == FALSE)
	{
		return false;
	}
	FileIdentity identity
	{
		.uiVolumeSerialNumber = fileInfo.dwVolumeSerialNumber,
		.uiFileId = (static_cast<uint64_t>(fileInfo.nFileIndexHigh) << 32) | fileInfo.nFileIndexLow,
	};
	return spActiveInputPins->Contains(identity);
}

void InputFingerprintCache::RequirePinned(const std::filesystem::path& rPath) const
{
	if (!IsPinned(rPath))
	{
		throw std::runtime_error(std::format("Input \"{}\" is not pinned in the active export scope", rPath));
	}
}

std::string InputFingerprintCache::GetUnlocked(const std::filesystem::path& rPath, InputFingerprintMode eMode, common::Flags<GetFlags> flags)
{
	if (std::filesystem::is_directory(rPath))
	{
		return GetDirectory(rPath, flags);
	}
	return GetFile(rPath, eMode, flags);
}

std::string InputFingerprintCache::GetFile(const std::filesystem::path& rPath, InputFingerprintMode eMode, common::Flags<GetFlags> flags)
{
	OpenedFile opened = OpenAndSnapshot(rPath);
	FileIdentity identity {.uiVolumeSerialNumber = opened.snapshot.uiVolumeSerialNumber, .uiFileId = opened.snapshot.uiFileId};
	std::string key;
	if (flags & GetFlags::kUpdateCache)
	{
		key = PathKey(rPath, eMode);
		auto it = mCachedFingerprints.find(key);
		if (it != mCachedFingerprints.end() && it->second.snapshot == opened.snapshot)
		{
			if ((flags & GetFlags::kPin) && spActiveInputPins != nullptr)
			{
				spActiveInputPins->Retain(identity, std::move(opened.pHandle));
			}
			return it->second.fingerprint;
		}
	}

	std::string fingerprint = HashHandleContents(opened.pHandle.get(), rPath, eMode, opened.snapshot.uiSize);
	if (flags & GetFlags::kUpdateCache)
	{
		mCachedFingerprints.insert_or_assign(std::move(key), CachedFingerprint {.snapshot = opened.snapshot, .fingerprint = fingerprint});
		mbDirty = true;
	}
	if ((flags & GetFlags::kPin) && spActiveInputPins != nullptr)
	{
		spActiveInputPins->Retain(identity, std::move(opened.pHandle));
	}
	return fingerprint;
}

std::string InputFingerprintCache::GetPersistentFile(const std::filesystem::path& rPath)
{
	std::filesystem::path metadataPath = rPath;
	metadataPath += ".fingerprint.meta";
	std::string key = PathKey(rPath, InputFingerprintMode::kRaw);
	OpenedFile opened = OpenAndSnapshot(rPath);
	FileIdentity identity {.uiVolumeSerialNumber = opened.snapshot.uiVolumeSerialNumber, .uiFileId = opened.snapshot.uiFileId};
	auto it = mCachedFingerprints.find(key);
	if (it != mCachedFingerprints.end() && it->second.snapshot == opened.snapshot)
	{
		if (spActiveInputPins != nullptr)
		{
			spActiveInputPins->Retain(identity, std::move(opened.pHandle));
		}
		return it->second.fingerprint;
	}

	try
	{
		std::error_code metadataSizeError;
		uintmax_t uiMetadataSize = std::filesystem::file_size(metadataPath, metadataSizeError);
		if (metadataSizeError)
		{
			throw std::runtime_error("Invalid fingerprint metadata size");
		}
		if (uiMetadataSize > kiMaximumPersistentFingerprintBytes)
		{
			throw std::runtime_error("Invalid fingerprint metadata size");
		}
		std::ifstream metadataStream(metadataPath);
		nlohmann::json metadata;
		metadataStream >> metadata;
		FileSnapshot recordedSnapshot
		{
			.uiSize = metadata.at("size").get<uintmax_t>(),
			.iLastWriteTime = metadata.at("lastWriteTime").get<int64_t>(),
			.iCreationTime = metadata.at("creationTime").get<int64_t>(),
			.iChangeTime = metadata.at("changeTime").get<int64_t>(),
			.uiFileId = metadata.at("fileId").get<uint64_t>(),
			.uiVolumeSerialNumber = metadata.at("volumeSerialNumber").get<uint32_t>(),
		};
		std::string fingerprint = metadata.at("fingerprint").get<std::string>();
		if (metadata.at("magic") == kpcPersistentFingerprintMagic && metadata.at("version") == kiPersistentFingerprintVersion
		 && IsSha256(fingerprint) && recordedSnapshot == opened.snapshot)
		{
			mCachedFingerprints.insert_or_assign(key, CachedFingerprint {.snapshot = opened.snapshot, .fingerprint = fingerprint});
			mbDirty = true;
			if (spActiveInputPins != nullptr)
			{
				spActiveInputPins->Retain(identity, std::move(opened.pHandle));
			}
			return fingerprint;
		}
	}
	catch (const std::exception&)
	{
		// Missing and malformed metadata both fall through to content hashing.
	}

	std::string fingerprint = HashHandleContents(opened.pHandle.get(), rPath, InputFingerprintMode::kRaw, opened.snapshot.uiSize);
	nlohmann::json metadata
	{
		{"magic", kpcPersistentFingerprintMagic},
		{"version", kiPersistentFingerprintVersion},
		{"size", opened.snapshot.uiSize},
		{"lastWriteTime", opened.snapshot.iLastWriteTime},
		{"creationTime", opened.snapshot.iCreationTime},
		{"changeTime", opened.snapshot.iChangeTime},
		{"fileId", opened.snapshot.uiFileId},
		{"volumeSerialNumber", opened.snapshot.uiVolumeSerialNumber},
		{"fingerprint", fingerprint},
	};
	WriteEntireFile(metadataPath, metadata.dump());
	mCachedFingerprints.insert_or_assign(std::move(key), CachedFingerprint {.snapshot = opened.snapshot, .fingerprint = fingerprint});
	mbDirty = true;
	if (spActiveInputPins != nullptr)
	{
		spActiveInputPins->Retain(identity, std::move(opened.pHandle));
	}
	return fingerprint;
}

std::string InputFingerprintCache::GetDirectory(const std::filesystem::path& rPath, common::Flags<GetFlags> flags)
{
	std::vector<std::filesystem::path> files;
	for (const std::filesystem::directory_entry& rEntry : std::filesystem::recursive_directory_iterator(rPath))
	{
		if (rEntry.is_regular_file())
		{
			files.push_back(rEntry.path());
		}
	}
	std::sort(files.begin(), files.end(), [&rPath](const std::filesystem::path& rLeft, const std::filesystem::path& rRight)
	{
		return std::filesystem::relative(rLeft, rPath).generic_string() < std::filesystem::relative(rRight, rPath).generic_string();
	});

	common::Sha256Hasher hasher;
	std::array<std::byte, 1> separator {};
	for (const std::filesystem::path& rFile : files)
	{
		std::string relativePath = std::filesystem::relative(rFile, rPath).generic_string();
		hasher.Update(std::as_writable_bytes(std::span(relativePath)));
		hasher.Update(separator);
		std::string fingerprint = GetFile(rFile, InputFingerprintMode::kRaw, flags);
		hasher.Update(std::as_writable_bytes(std::span(fingerprint)));
		hasher.Update(separator);
	}
	return FinishFingerprint(hasher);
}

InputFingerprintCache::OpenedFile InputFingerprintCache::OpenAndSnapshot(const std::filesystem::path& rPath)
{
	// Omitting FILE_SHARE_WRITE and FILE_SHARE_DELETE prevents concurrent in-place edits, deletes, and
	// atomic rename-over-path replacements while the handle is open or pinned.
	HANDLE handleFile = CreateFileW(rPath.native().c_str(), FILE_READ_DATA | FILE_READ_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (handleFile == INVALID_HANDLE_VALUE)
	{
		int64_t iError = GetLastError();
		throw std::runtime_error(std::format("Failed to open \"{}\" for fingerprinting: {}", rPath, common::ErrorMessage(std::error_code(static_cast<int>(iError), std::system_category()))));
	}
	common::ScopedHandle pFileHandle(handleFile);
	FILE_BASIC_INFO basicInfo {};
	BY_HANDLE_FILE_INFORMATION fileInfo {};
	if (GetFileInformationByHandleEx(pFileHandle.get(), FileBasicInfo, &basicInfo, sizeof(basicInfo)) == FALSE
	 || GetFileInformationByHandle(pFileHandle.get(), &fileInfo) == FALSE)
	{
		int64_t iError = GetLastError();
		throw std::runtime_error(std::format("Failed to inspect \"{}\" for fingerprinting: {}", rPath, common::ErrorMessage(std::error_code(static_cast<int>(iError), std::system_category()))));
	}
	return OpenedFile
	{
		.pHandle = std::move(pFileHandle),
		.snapshot = FileSnapshot
		{
			.uiSize = (static_cast<uintmax_t>(fileInfo.nFileSizeHigh) << 32) | fileInfo.nFileSizeLow,
			.iLastWriteTime = basicInfo.LastWriteTime.QuadPart,
			.iCreationTime = basicInfo.CreationTime.QuadPart,
			.iChangeTime = basicInfo.ChangeTime.QuadPart,
			.uiFileId = (static_cast<uint64_t>(fileInfo.nFileIndexHigh) << 32) | fileInfo.nFileIndexLow,
			.uiVolumeSerialNumber = fileInfo.dwVolumeSerialNumber,
		},
	};
}

std::string InputFingerprintCache::PathKey(const std::filesystem::path& rPath, InputFingerprintMode eMode)
{
	std::string path = common::ToLower(std::filesystem::absolute(rPath).lexically_normal().string());
	return eMode == InputFingerprintMode::kRaw ? path : "text-crlf-v1:" + path;
}
