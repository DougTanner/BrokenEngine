#include "ExportJobs/Island/BakeIslandIntermediates.h"
#include "ExportJobs/Texture/Texture.h"
#include "ExportJobs/ExportAudio.h"
#include "ExportJobs/ExportCubemapIbl.h"
#include "ExportJobs/ExportHitShape.h"
#include "ExportJobs/ExportIsland.h"
#include "ExportJobs/ExportJob.h"
#include "ExportJobs/ExportModel.h"
#include "ExportJobs/ExportRaw.h"
#include "ExportJobs/ExportScene.h"
#include "ExportJobs/ExportShader.h"
#include "ExportJobs/ExportTexture.h"
#include "Attribution.h"
#include "DiagnosticReporter.h"
#include "FileManager.h"

struct DataTypeEntry
{
	std::string_view enumSuffix;
	std::string_view displayName;
	std::string_view headerFile;
};

struct DataPackerRunSummary
{
	int64_t iExportedJobs = 0;
	int64_t iFailedJobs = 0;
};

// Source of truth for the data-type enum, display names, and per-type CRC header
// includes. The order here defines the integer values of the generated DataTypes
// enum and is consumed by the runtime via `kpcDataTypeNames[kDataType...]`.
static constexpr DataTypeEntry kpDataTypes[] =
{
	{.enumSuffix = "Audio",   .displayName = "Audio",   .headerFile = "Audio.h"},
	{.enumSuffix = "Scene",   .displayName = "Scene",   .headerFile = "Scene.h"},
	{.enumSuffix = "Islands", .displayName = "Islands", .headerFile = "Islands.h"},
	{.enumSuffix = "Model",   .displayName = "Model",   .headerFile = "Model.h"},
	{.enumSuffix = "Shader",  .displayName = "Shader",  .headerFile = "Shader.h"},
	{.enumSuffix = "Texture", .displayName = "Texture", .headerFile = "Texture.h"},
	{.enumSuffix = "Raw",     .displayName = "Raw",     .headerFile = "Raw.h"},
	{.enumSuffix = "HitShape", .displayName = "HitShape", .headerFile = "HitShape.h"},
};
static constexpr int64_t kiDataTypeCount = std::ssize(kpDataTypes);

// Set once this project run has recorded its publish identity
static bool sbPublishIdentityRecorded = false;

// Lexical only, so a linked worktree's identity stays under its own Output and a trailing separator gives the same path
static std::filesystem::path GetPublishIdentityPath()
{
	return (gpFileManager->mOutputDirectory / "../SharedDataPublish.txt").lexically_normal();
}

// The FileRenameInfoEx buffer for one POSIX replace-if-exists rename of a handle's file onto the full path rTargetFile
static std::vector<uint8_t> BuildReplaceRenameInfo(const std::filesystem::path& rTargetFile)
{
	int64_t iFileNameBytes = std::ssize(rTargetFile.native()) * static_cast<int64_t>(sizeof(wchar_t));
	// The zeroed buffer leaves RootDirectory null and NUL-terminates the full-path FileName
	std::vector<uint8_t> renameInfoBytes(sizeof(FILE_RENAME_INFO) + static_cast<size_t>(iFileNameBytes));
	FILE_RENAME_INFO* pRenameInfo = reinterpret_cast<FILE_RENAME_INFO*>(renameInfoBytes.data());
	pRenameInfo->Flags = FILE_RENAME_FLAG_POSIX_SEMANTICS | FILE_RENAME_FLAG_REPLACE_IF_EXISTS;
	pRenameInfo->FileNameLength = static_cast<DWORD>(iFileNameBytes);
	// Written through the byte buffer because FileName is declared with one element
	std::memcpy(renameInfoBytes.data() + offsetof(FILE_RENAME_INFO, FileName), rTargetFile.native().data(), static_cast<size_t>(iFileNameBytes));
	return renameInfoBytes;
}

// Writes this run's publish identity beside the output directory before the run's first output change, so a Shared data
// stamp naming an earlier identity stops vouching for the output (.agents/skills/compile/references/runtime-data-mode.md
// `## Mode selection`). Throws before any output write when the identity cannot be written.
static void RecordPublishIdentity()
{
	if (sbPublishIdentityRecorded)
	{
		return;
	}

	// The bootstrap passes its own token so it learns which identity its export left
	std::string identity;
	int64_t iRequired = GetEnvironmentVariableA("BT_DATAPACKER_PUBLISH_IDENTITY", nullptr, 0);
	if (iRequired > 0)
	{
		identity.resize(static_cast<size_t>(iRequired));
		int64_t iWritten = GetEnvironmentVariableA("BT_DATAPACKER_PUBLISH_IDENTITY", identity.data(), static_cast<DWORD>(iRequired));
		if (iWritten == 0 || iWritten >= iRequired)
		{
			throw std::runtime_error("Failed to read BT_DATAPACKER_PUBLISH_IDENTITY");
		}
		identity.resize(static_cast<size_t>(iWritten));
	}
	else
	{
		uint8_t puiRandom[16] {};
		VERIFY_SUCCESS(BCRYPT_SUCCESS(BCryptGenRandom(nullptr, puiRandom, static_cast<ULONG>(sizeof(puiRandom)), BCRYPT_USE_SYSTEM_PREFERRED_RNG)));
		for (uint8_t uiByte : puiRandom)
		{
			identity += std::format("{:02x}", uiByte);
		}
	}

	// Written to a temporary file and renamed over the identity, so a reader sees the previous or the new whole token
	std::filesystem::path identityPath = GetPublishIdentityPath();
	std::filesystem::path temporaryIdentityPath = identityPath;
	temporaryIdentityPath += ".tmp";
	std::vector<uint8_t> renameInfoBytes = BuildReplaceRenameInfo(identityPath);
	HANDLE handleIdentity = CreateFileW(temporaryIdentityPath.native().c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	common::ScopedHandle pIdentity(handleIdentity != INVALID_HANDLE_VALUE ? handleIdentity : nullptr);
	DWORD uiWritten = 0;
	if (pIdentity == nullptr
	 || WriteFile(pIdentity.get(), identity.data(), static_cast<DWORD>(std::ssize(identity)), &uiWritten, nullptr) == FALSE
	 || static_cast<int64_t>(uiWritten) != std::ssize(identity)
	 || SetFileInformationByHandle(pIdentity.get(), FileRenameInfoEx, renameInfoBytes.data(), static_cast<DWORD>(std::ssize(renameInfoBytes))) == FALSE)
	{
		throw std::runtime_error(std::format("Failed to write the publish identity \"{}\": {}", identityPath, common::Utf8ToWide(common::LastErrorString())));
	}
	sbPublishIdentityRecorded = true;
}

static bool WriteIfChanged(std::string_view content, const std::filesystem::path& rPath, std::string_view logName)
{
	if (!common::ContentsEqual(std::string(content), rPath))
	{
		FileManager::EnsureLocalResult eResult = gpFileManager->EnsureLocal(FileManager::OutputRoot::kData);
		if (eResult == FileManager::EnsureLocalResult::kCancelled || eResult == FileManager::EnsureLocalResult::kFailed)
		{
			return false;
		}
		RecordPublishIdentity();
		WriteEntireFile(rPath, content);
		LOG(kDefault, kDebug, "Re-generated {}", logName);
	}
	return true;
}

// Generated symbol name -> the relative file that produced it. PathToCppVariable strips every non-identifier byte, so
// distinct paths can collapse onto one name and silently emit a duplicate constant. The table is shared by every type
// in one project's run and is filled for clean types too, so a cross-type collision is caught even when only one type
// regenerates its header.
static std::unordered_map<std::string, std::string> sGeneratedCrcNames;

// A dirty type whose export succeeded, with its temporary manifest, pack, and header written beside their finals
struct PendingPublish
{
	std::filesystem::path temporaryManifestFile;
	std::filesystem::path manifestFile;
	std::filesystem::path temporaryPackFile;
	std::filesystem::path packFile;
	std::filesystem::path temporaryHeaderFile;
	std::filesystem::path headerFile;
	// Set by PublishPendingExports when the user cancels this type's publish
	bool bCancelled = false;
};

// Filled in export order and published only after the last export, so a locked destination pack stops the run before
// any type's output is replaced.
static std::vector<PendingPublish> sPendingPublishes;

template <typename T>
using ExportJobList = std::vector<std::unique_ptr<T>>;

template <IsExportJob T>
static void RegisterGeneratedCrcNames(const ExportJobList<T>& rJobs)
{
	for (const std::unique_ptr<T>& rpJob : rJobs)
	{
		std::string name = common::PathToCppVariable(rpJob->mRelativeFile);
		auto [it, bInserted] = sGeneratedCrcNames.try_emplace(name, rpJob->mRelativeFile);
		if (!bInserted)
		{
			LOG(kDefault, kError, "\"{}\" generates duplicate symbol \"k{}Crc\" for \"{}\" and \"{}\"", T::kName, name, it->second, rpJob->mRelativeFile);
		}
		ASSERT(bInserted);
	}
}

// The shortest literal that parses back to the same float bits; a whole value still needs a decimal point.
static std::string FloatLiteral(float fValue)
{
	std::string literal = std::format("{}", fValue);
	if (!literal.contains('.') && !literal.contains('e'))
	{
		literal += ".0";
	}
	return literal + "f";
}

template <IsExportJob T>
static void WriteCrcHeader(const std::filesystem::path& rOutPath, const ExportJobList<T>& rJobs)
{
	std::fstream stream(rOutPath, std::ios::out | std::ios::binary);
	stream << "#pragma once" << std::endl;
	stream << std::endl;
	stream << "// This file is automatically generated by the Data Packer" << std::endl;
	stream << "// To add a Crc to this file place your data file in: BrokenEngine/Engine/Data" << std::endl;
	stream << "// or BrokenEngine/Projects/YOUR_PROJECT/Data" << std::endl;
	stream << "// Then re-build and the Data Packer will run automatically as a pre-build event" << std::endl;
	stream << std::endl;
	stream << "namespace data" << std::endl;
	stream << "{" << std::endl;
	stream << std::endl;
	for (const std::unique_ptr<T>& rpJob : rJobs)
	{
		std::string name = common::PathToCppVariable(rpJob->mRelativeFile);
		stream << "inline constexpr common::crc_t k" << name << "Crc = " << rpJob->mCrc << "ull;" << std::endl;
		if constexpr (std::same_as<T, ExportModel>)
		{
			stream << "inline constexpr float kf" << name << "HullReach = " << FloatLiteral(rpJob->HullReach()) << ";" << std::endl;
			stream << "inline constexpr float kf" << name << "HullBottom = " << FloatLiteral(rpJob->HullBottom()) << ";" << std::endl;
		}
	}
	stream << std::endl;
	stream << "} // namespace data" << std::endl;
	stream.close();
	VERIFY_SUCCESS(stream.good());
}

static bool IsFileLockedError(int64_t iError)
{
	return iError == ERROR_SHARING_VIOLATION || iError == ERROR_LOCK_VIOLATION;
}

static bool IsFileLockedError(const std::error_code& rError)
{
	// std::filesystem reports Win32 codes through std::system_category on Windows
	return rError.category() == std::system_category() && IsFileLockedError(rError.value());
}

// Requesting DELETE access fails with a sharing or lock violation against any process holding the pack share-read-only,
// and while the returned handle stays open every later open that does not share delete fails, so the handle is also a
// lock that keeps such a holder out. Returns the opened handle, or INVALID_HANDLE_VALUE with rbLocked set when the open
// failed with such a violation.
static HANDLE OpenDeleteProbe(const std::filesystem::path& rPackFile, bool& rbLocked)
{
	HANDLE handleProbe = CreateFileW(rPackFile.native().c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
	rbLocked = handleProbe == INVALID_HANDLE_VALUE && IsFileLockedError(GetLastError());
	return handleProbe;
}

// Returns false when the user cancels the export.
static bool PromptRetryPublish(std::string_view message)
{
	diagnostic::Record record
	{
		.eSeverity = diagnostic::Severity::kWarning,
		.title = "Data Packer - Cannot Publish Output",
		.message = std::string(message),
		.eButtons = diagnostic::ButtonContract::kOkCancel,
		.eIcon = diagnostic::ModalIcon::kWarning,
	};
	return diagnostic::Report(record) != diagnostic::ButtonResult::kCancelled;
}

// The pack step is one POSIX replace-if-exists rename, which replaces the pack's name even while the caller's lock from
// CheckPendingPacksUnlocked or a lazy-pack holder, both sharing delete, has the existing pack open; each such handle
// keeps reading the replaced file. Any failure of the pack step, which runs after the manifest publishes, prompts to
// retry or cancel. A non-empty rStaleHeaderFile is deleted right after the manifest publishes. Returns false when the
// user cancels the export at the retry prompt.
static bool PublishManifestAndPack(const std::filesystem::path& rTemporaryManifestFile, const std::filesystem::path& rManifestFile, const std::filesystem::path& rTemporaryPackFile, const std::filesystem::path& rPackFile, const std::filesystem::path& rStaleHeaderFile)
{
	std::string lockedFailure = std::format("\"{}\" is locked by a process that does not share delete.", rPackFile);

	std::vector<uint8_t> renameInfoBytes = BuildReplaceRenameInfo(rPackFile);

	bool bManifestPublished = false;
	// Empty means no prompt is pending; otherwise it is the sentence describing why publishing failed
	std::string pendingFailure;
	while (true)
	{
		if (!pendingFailure.empty())
		{
			if (!PromptRetryPublish(std::format("{}\n\nClose it and press OK to retry, or press Cancel to abort the export.", pendingFailure)))
			{
				return false;
			}
			pendingFailure.clear();
		}

		// Manifest, then stale header delete, then pack, preserving the commit-point ordering and kill semantics documented
		// at the header publish in PublishPendingExports
		std::error_code renameError;
		if (!bManifestPublished)
		{
			std::filesystem::rename(rTemporaryManifestFile, rManifestFile, renameError);
			if (renameError)
			{
				if (!IsFileLockedError(renameError))
				{
					throw std::runtime_error(std::format("Failed to publish manifest: {}: \"{}\", \"{}\"", common::ErrorMessage(renameError), rTemporaryManifestFile, rManifestFile));
				}
				pendingFailure = lockedFailure;
				continue;
			}
			bManifestPublished = true;
			if (!rStaleHeaderFile.empty())
			{
				std::filesystem::remove(rStaleHeaderFile);
			}
		}

		HANDLE handleOpened = CreateFileW(rTemporaryPackFile.native().c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
		common::ScopedHandle pTemporaryPack(handleOpened != INVALID_HANDLE_VALUE ? handleOpened : nullptr);
		bool bRenamed = pTemporaryPack != nullptr && SetFileInformationByHandle(pTemporaryPack.get(), FileRenameInfoEx, renameInfoBytes.data(), static_cast<DWORD>(std::ssize(renameInfoBytes))) != FALSE;
		int64_t iError = GetLastError();
		if (bRenamed)
		{
			return true;
		}
		// The manifest is already published, so every cause must prompt rather than throw and strand a torn publish
		pendingFailure = std::format("Failed to publish \"{}\": {}", rPackFile, common::ErrorMessage(std::error_code(static_cast<int>(iError), std::system_category())));
	}
}

static std::optional<int64_t> GetReadableFileSize(const std::filesystem::path& rPath)
{
	std::error_code fileSizeError;
	uintmax_t uiFileSizeValue = std::filesystem::file_size(rPath, fileSizeError);
	if (fileSizeError)
	{
		return std::nullopt;
	}
	if (!std::in_range<std::streamoff>(uiFileSizeValue))
	{
		return std::nullopt;
	}
	return static_cast<int64_t>(uiFileSizeValue);
}

static bool ValidatePublishedPackLayout(const std::filesystem::path& rPackFile, const std::vector<common::ChunkLocation>& rManifestChunkLocations)
{
	std::optional<int64_t> optionalPackFileSize = GetReadableFileSize(rPackFile);
	if (!optionalPackFileSize.has_value())
	{
		return false;
	}
	uint64_t uiPackFileSize = static_cast<uint64_t>(optionalPackFileSize.value());

	std::fstream packFileStream(rPackFile, std::ios::in | std::ios::binary);
	if (!packFileStream)
	{
		return false;
	}

	static constexpr uint64_t kuiAlignmentBytes = static_cast<uint64_t>(common::kiAlignmentBytes);
	uint64_t uiExpectedOffset = 0;
	for (const common::ChunkLocation& rChunkLocation : rManifestChunkLocations)
	{
		if (rChunkLocation.uiOffset != uiExpectedOffset || rChunkLocation.uiOffset % kuiAlignmentBytes != 0
		 || rChunkLocation.uiOffset > uiPackFileSize
		 || rChunkLocation.uiSize < static_cast<uint64_t>(common::kiChunkDataOffset)
		 || rChunkLocation.uiSize > uiPackFileSize - rChunkLocation.uiOffset)
		{
			return false;
		}

		common::ChunkHeader chunkHeader {};
		packFileStream.seekg(static_cast<std::streamoff>(rChunkLocation.uiOffset), std::ios::beg);
		if (!packFileStream)
		{
			return false;
		}
		packFileStream.read(reinterpret_cast<char*>(&chunkHeader), sizeof(chunkHeader));
		if (!packFileStream || packFileStream.gcount() != static_cast<std::streamsize>(sizeof(chunkHeader)))
		{
			return false;
		}
		if (chunkHeader.iMagic != common::ChunkHeader::kiMagic || chunkHeader.crc != rChunkLocation.crc)
		{
			return false;
		}

		uint64_t uiChunkEnd = rChunkLocation.uiOffset + rChunkLocation.uiSize;
		uint64_t uiPadding = (kuiAlignmentBytes - (uiChunkEnd % kuiAlignmentBytes)) % kuiAlignmentBytes;
		if (uiChunkEnd > std::numeric_limits<uint64_t>::max() - uiPadding)
		{
			return false;
		}
		uiExpectedOffset = uiChunkEnd + uiPadding;
	}

	return uiExpectedOffset == uiPackFileSize;
}

template <IsExportJob T>
static ExportJobList<T> DiscoverExportJobsAndAggregateDirty(const std::filesystem::path& rPackFile, const std::vector<common::ChunkLocation>& rManifestChunkLocations, bool& rbDirty)
{
	ExportJobList<T> exportJobs;
	for (const std::filesystem::path& rBaseDirectory : gpFileManager->mpInputDirectories)
	{
		for (const std::filesystem::directory_entry& rDirectoryEntry : std::filesystem::recursive_directory_iterator(rBaseDirectory))
		{
			std::optional<common::ChunkFlags_t> optionalChunkFlags = T::Handles(rDirectoryEntry);
			if (optionalChunkFlags.has_value())
			{
				std::unique_ptr<T>& rpExportJob = exportJobs.emplace_back(std::make_unique<T>(optionalChunkFlags.value(), rDirectoryEntry.path()));
				rbDirty |= rpExportJob->CheckDirty(rPackFile);
			}
		}
	}

	// An added, deleted, or renamed source asset changes which paths the published .pack/.manifest (and
	// the constants in the generated header) describe, but dirties nothing above: the per-job cache is
	// keyed by path and content and shared across worktrees, so a path exported earlier
	// under another branch checks clean the moment it comes back, and a rename that preserves the count
	// hides behind an equal count.
	// The manifest's chunk key and ExportJob::mCrc are the same quantity — Crc(relative path) — so
	// comparing the two path-CRC sets catches every such difference, count changes included. Neither
	// side is in numeric order (jobs follow directory iteration, manifest chunks follow lowered path),
	// hence the sorts. Skipped when already dirty, which also covers a missing or invalid manifest.
	if (!rbDirty)
	{
		std::vector<common::crc_t> manifestPathCrcs;
		manifestPathCrcs.reserve(static_cast<size_t>(std::ssize(rManifestChunkLocations)));
		for (const common::ChunkLocation& rChunkLocation : rManifestChunkLocations)
		{
			manifestPathCrcs.push_back(rChunkLocation.crc);
		}

		std::vector<common::crc_t> jobPathCrcs;
		jobPathCrcs.reserve(static_cast<size_t>(std::ssize(exportJobs)));
		for (const std::unique_ptr<T>& rpExportJob : exportJobs)
		{
			jobPathCrcs.push_back(rpExportJob->mCrc);
		}

		std::sort(manifestPathCrcs.begin(), manifestPathCrcs.end());
		std::sort(jobPathCrcs.begin(), jobPathCrcs.end());
		if (manifestPathCrcs != jobPathCrcs)
		{
			LOG(kDefault, kDebug, "\"{}\" asset path set differs from the published manifest ({} jobs, {} manifest chunks); re-exporting", T::kName, std::ssize(jobPathCrcs), std::ssize(manifestPathCrcs));
			rbDirty = true;
		}
	}

	// Each job commits its .meta fingerprint at export time on a worker thread, but the pack/manifest
	// rename below happens later on this thread — a kill in that window leaves every fingerprint clean
	// while the published pack is stale, and nothing above compares the two. A fingerprint newer than
	// the published pack therefore dirties the aggregate; the jobs themselves stay clean, so the pack
	// is reassembled from the cached chunks without re-exporting.
	if (!rbDirty)
	{
		std::error_code packError;
		std::filesystem::file_time_type packTime = std::filesystem::last_write_time(rPackFile, packError);
		for (const std::unique_ptr<T>& rpExportJob : exportJobs)
		{
			std::filesystem::path cacheMetadataFile = rpExportJob->GetCacheMetadataFile();
			std::error_code metadataError;
			std::filesystem::file_time_type metadataTime = std::filesystem::last_write_time(cacheMetadataFile, metadataError);
			if (packError || metadataError || packTime < metadataTime)
			{
				LOG(kDefault, kDebug, "Pack file \"{}\" is older than fingerprint \"{}\"", rPackFile, cacheMetadataFile);
				rbDirty = true;
				break;
			}
		}
	}

	// An entry returned to by an edit-then-revert checks clean with its old timestamp while the pack still holds the
	// other content, so each job's .meta chunk CRC must match the published manifest. A mismatch dirties the aggregate,
	// and the clean jobs reassemble the pack from their cached chunks. Every job here is clean, so it has read its .meta,
	// and the path-CRC comparison above guarantees it a manifest entry.
	if (!rbDirty)
	{
		for (const std::unique_ptr<T>& rpExportJob : exportJobs)
		{
			auto locationIterator = std::ranges::find(rManifestChunkLocations, rpExportJob->mCrc, &common::ChunkLocation::crc);
			if (rpExportJob->muiCachedChunkCrc != locationIterator->contentCrc)
			{
				LOG(kDefault, kDebug, "Cached chunk \"{}\" differs from the published manifest", rpExportJob->GetChunkFile());
				rbDirty = true;
				break;
			}
		}
	}

	return exportJobs;
}

template <IsExportJob T>
static void SortAndCheckDuplicateExportJobs(ExportJobList<T>& rExportJobs)
{
	// Sort by relative path to ensure chunks are in same order inside the file (for more efficient Steam patching)
	std::sort(rExportJobs.begin(), rExportJobs.end(), [](const std::unique_ptr<T>& rpLeft, const std::unique_ptr<T>& rpRight)
	{
		return common::ToLower(rpLeft->mRelativeFile) < common::ToLower(rpRight->mRelativeFile);
	});

	// Case-folded relative paths across engine and project Data must be unique: ExportJob derives the
	// manifest CRC and generated constant from the relative path, so duplicates make runtime lookup
	// ambiguous. Lowered-path sorting puts duplicates adjacent for this check and removes tied keys for
	// deterministic order. This validates path uniqueness, not CRC collisions between distinct paths.
	for (int64_t i = 1; i < std::ssize(rExportJobs); ++i)
	{
		const T& rPrevious = *rExportJobs.at(i - 1);
		const T& rCurrent = *rExportJobs.at(i);
		if (common::ToLower(rPrevious.mRelativeFile) == common::ToLower(rCurrent.mRelativeFile))
		{
			throw std::runtime_error(std::format("\"{}\" export has a duplicate asset: \"{}\" and \"{}\" resolve to the same relative path across input roots \"{}\" and \"{}\". Rename or remove one so each chunk keeps a unique manifest key.", T::kName, rPrevious.mInputPath, rCurrent.mInputPath, gpFileManager->mpInputDirectories[0], gpFileManager->mpInputDirectories[1]));
		}
	}
}

template <IsExportJob T>
static int64_t ExpectedManifestVersion()
{
	if constexpr (std::is_same_v<T, ExportIsland>)
	{
		return common::ExpectedIslandManifestVersion(ExportIsland::sfIslandScale);
	}
	else if constexpr (std::is_same_v<T, ExportShader>)
	{
		static constexpr std::array<std::string_view, 4> kShaderLayoutHeaders =
		{
			"ShaderLayoutsBase.h",
			"ShaderGlobalLayout.h",
			"ShaderMainLayout.h",
			"ShaderWaterLayout.h",
		};
		std::filesystem::path shadersDirectory = gpFileManager->mpInputDirectories[0] / "Shaders";
		std::array<std::vector<std::byte>, std::size(kShaderLayoutHeaders)> headerFiles {};
		int64_t iCombinedSize = std::ssize(kShaderLayoutHeaders) - 1;
		for (int64_t i = 0; i < std::ssize(kShaderLayoutHeaders); ++i)
		{
			headerFiles[static_cast<size_t>(i)] = common::ReadEntireFile(shadersDirectory / kShaderLayoutHeaders[static_cast<size_t>(i)]);
			iCombinedSize += std::ssize(headerFiles[static_cast<size_t>(i)]);
		}
		std::vector<std::byte> combinedBytes;
		combinedBytes.reserve(static_cast<size_t>(iCombinedSize));
		for (const auto& [i, rHeaderBytes] : std::views::enumerate(std::as_const(headerFiles)))
		{
			if (i > 0)
			{
				combinedBytes.push_back(static_cast<std::byte>(0));
			}
			combinedBytes.append_range(rHeaderBytes);
		}
		std::string_view content(reinterpret_cast<const char*>(combinedBytes.data()), static_cast<size_t>(std::ssize(combinedBytes)));
		return common::ExpectedShaderManifestVersion(common::HashLfNormalizedText(content));
	}
	else
	{
		return common::DataHeader::kiVersion;
	}
}

template <IsExportJob T>
static std::vector<diagnostic::ExportFailure> WriteTemporaryExportFiles(const std::filesystem::path& rTemporaryManifestFile, const std::filesystem::path& rTemporaryPackFile, ExportJobList<T>& rExportJobs, int64_t iExpectedVersion, DataPackerRunSummary& rRunSummary)
{
	std::fstream temporaryManifestFileStream(rTemporaryManifestFile, std::ios::out | std::ios::binary);

	common::DataHeader dataHeader {};
	dataHeader.iMagic = common::DataHeader::kiMagic;
	dataHeader.iVersion = iExpectedVersion;
	dataHeader.iChunkCount = std::ssize(rExportJobs);
	temporaryManifestFileStream.write(reinterpret_cast<char*>(&dataHeader), sizeof(dataHeader));
	common::AlignOutputStream(temporaryManifestFileStream);

	std::fstream temporaryPackFileStream(rTemporaryPackFile, std::ios::out | std::ios::binary);

	std::vector<diagnostic::ExportFailure> failures;
	failures.reserve(static_cast<size_t>(std::ssize(rExportJobs) + 1));
	for (const std::unique_ptr<T>& rpExportJob : rExportJobs)
	{
		try
		{
			std::vector<std::byte>& rData = rpExportJob->mFuture.get();

			common::ChunkLocation chunkLocation =
			{
				.crc = rpExportJob->mCrc,
				.uiOffset = static_cast<uint64_t>(temporaryPackFileStream.tellp()),
				.uiSize = static_cast<uint64_t>(std::ssize(rData)),
				.contentCrc = rData.empty() ? common::kCrcSeed : common::Crc(std::span<const std::byte>(rData.data(), static_cast<size_t>(std::ssize(rData)))),
			};
			temporaryManifestFileStream.write(reinterpret_cast<char*>(&chunkLocation), sizeof(chunkLocation));

			temporaryPackFileStream.write(reinterpret_cast<char*>(rData.data()), std::ssize(rData));
			common::AlignOutputStream(temporaryPackFileStream);

			if (rpExportJob->mbDirty)
			{
				++rRunSummary.iExportedJobs;
			}
		}
		catch (const std::exception& rException)
		{
			++rRunSummary.iFailedJobs;
			failures.push_back({.optionalAssetPath = rpExportJob->mInputPath, .message = rException.what()});
		}
	}

	temporaryManifestFileStream.close();
	temporaryPackFileStream.close();

	// Trust boundary: a disk-full / IO failure during the writes above sets badbit but leaves failures
	// empty, so without this check the success path would rename truncated manifest/pack output over the good files.
	if (!temporaryManifestFileStream.good() || !temporaryPackFileStream.good())
	{
		failures.push_back({.message = std::format("Stream write failed for \"{}\" manifest/pack output", T::kName)});
	}

	return failures;
}

template <IsExportJob T>
static std::expected<bool, FileManager::EnsureLocalResult> RunDirtyExport(const std::filesystem::path& rManifestFile, const std::filesystem::path& rPackFile, const std::filesystem::path& rHeaderFile, ExportJobList<T>& rExportJobs, int64_t iExpectedVersion, DataPackerRunSummary& rRunSummary)
{
	FileManager::EnsureLocalResult eResult = gpFileManager->EnsureLocal(FileManager::OutputRoot::kData);
	if (eResult == FileManager::EnsureLocalResult::kCancelled || eResult == FileManager::EnsureLocalResult::kFailed)
	{
		return std::unexpected(eResult);
	}
	RecordPublishIdentity();

	LOG(kDefault, kDebug, "\"{}\" is dirty, running export", T::kName);
	ScopedLogIndent scopedLogIndent;

	SortAndCheckDuplicateExportJobs(rExportJobs);

	for (const std::unique_ptr<T>& rpExportJob : rExportJobs)
	{
		rpExportJob->mFuture = std::async(std::launch::async, common::ThreadLocal::Entry(&T::RunExport, 4 * 1'024, rpExportJob->miId, false), rpExportJob.get());
	}

	// Stage beside the finals, never in the cache: the cache lives under LocalAppData and can be on another
	// volume, where the publish renames degrade to copy-then-delete and a kill mid-copy leaves a
	// truncated manifest/pack/header where a complete one used to be. Same-directory renames stay atomic.
	std::filesystem::path temporaryManifestFile = gpFileManager->mOutputDirectory;
	temporaryManifestFile /= T::kName;
	temporaryManifestFile += ".manifest.tmp";

	std::filesystem::path temporaryPackFile = gpFileManager->mOutputDirectory;
	temporaryPackFile /= T::kName;
	temporaryPackFile += ".pack.tmp";

	std::filesystem::path temporaryHeaderFile = gpFileManager->mOutputDirectory;
	temporaryHeaderFile /= T::kName;
	temporaryHeaderFile += ".h.tmp";

	std::vector<diagnostic::ExportFailure> failures = WriteTemporaryExportFiles(temporaryManifestFile, temporaryPackFile, rExportJobs, iExpectedVersion, rRunSummary);

	bool bFailed = !failures.empty();
	if (bFailed)
	{
		diagnostic::Record record
		{
			.eSeverity = diagnostic::Severity::kError,
			.title = "Data Packer - Export Failed",
			.message = "One or more export jobs failed",
			.eButtons = diagnostic::ButtonContract::kOk,
			.eIcon = diagnostic::ModalIcon::kNone,
			.exportFailures = std::move(failures),
		};
		diagnostic::Report(record);

		std::filesystem::remove(temporaryManifestFile);
		std::filesystem::remove(temporaryPackFile);
	}
	else
	{
		WriteCrcHeader(temporaryHeaderFile, rExportJobs);
		sPendingPublishes.push_back(PendingPublish
		{
			.temporaryManifestFile = std::move(temporaryManifestFile),
			.manifestFile = rManifestFile,
			.temporaryPackFile = std::move(temporaryPackFile),
			.packFile = rPackFile,
			.temporaryHeaderFile = std::move(temporaryHeaderFile),
			.headerFile = rHeaderFile,
		});
	}

	return !bFailed;
}

template <IsExportJob T>
std::expected<bool, FileManager::EnsureLocalResult> RunExportJobs(DataPackerRunSummary& rRunSummary)
{
	bool bDirty = false;

	std::filesystem::path manifestFile = gpFileManager->mOutputDirectory;
	manifestFile /= T::kName;
	manifestFile += ".manifest";
	bDirty |= !std::filesystem::exists(manifestFile);

	int64_t iExpectedVersion = ExpectedManifestVersion<T>();

	std::vector<common::ChunkLocation> manifestChunkLocations;
	// A lone version or contract bump must re-export the type — the engine rejects a stale-version manifest at startup and there is no recovery CLI
	if (!bDirty && common::ReadManifestChunkTable(manifestFile, manifestChunkLocations, iExpectedVersion) != nullptr)
	{
		bDirty = true;
	}

	std::filesystem::path packFile = gpFileManager->mOutputDirectory;
	packFile /= T::kName;
	packFile += ".pack";
	bDirty |= !std::filesystem::exists(packFile);

	std::filesystem::path headerFile = gpFileManager->mOutputDirectory;
	headerFile /= T::kName;
	headerFile += ".h";
	bDirty |= !std::filesystem::exists(headerFile);

	ExportJobList<T> exportJobs = DiscoverExportJobsAndAggregateDirty<T>(packFile, manifestChunkLocations, bDirty);
	RegisterGeneratedCrcNames(exportJobs);

	if (!bDirty && !ValidatePublishedPackLayout(packFile, manifestChunkLocations))
	{
		bDirty = true;
	}

	if (!bDirty)
	{
		return true;
	}

	return RunDirtyExport(manifestFile, packFile, headerFile, exportJobs, iExpectedVersion, rRunSummary);
}

template <typename... TS>
static std::expected<bool, FileManager::EnsureLocalResult> RunAllMainExports(DataPackerRunSummary& rRunSummary)
{
	// Contained export failures still run later types; terminal materialization results stop the fold.
	std::expected<bool, FileManager::EnsureLocalResult> result = true;
	([&]()
	{
		if (!result)
		{
			return;
		}
		std::expected<bool, FileManager::EnsureLocalResult> exportResult = RunExportJobs<TS>(rRunSummary);
		if (!exportResult)
		{
			result = std::unexpected(exportResult.error());
			return;
		}
		*result &= *exportResult;
	}(), ...);
	return result;
}

// Locks every pending type's existing destination pack before any rename, so a pack held by a process that does not
// share delete stops the run with nothing replaced. Fills rPackLocks with one entry per pending type, in order, null
// where the pack does not exist or failed to open for another cause. Returns false when the user cancels, after removing
// every pending temporary manifest, pack, and header.
static bool CheckPendingPacksUnlocked(std::vector<common::ScopedHandle>& rPackLocks)
{
	rPackLocks.reserve(static_cast<size_t>(std::ssize(sPendingPublishes)));
	while (true)
	{
		std::string lockedPacks;
		for (const PendingPublish& rPendingPublish : sPendingPublishes)
		{
			bool bLocked = false;
			HANDLE handlePackLock = OpenDeleteProbe(rPendingPublish.packFile, bLocked);
			rPackLocks.emplace_back(handlePackLock != INVALID_HANDLE_VALUE ? handlePackLock : nullptr);
			if (bLocked)
			{
				lockedPacks += std::format("\"{}\"\n", rPendingPublish.packFile);
			}
		}
		if (lockedPacks.empty())
		{
			return true;
		}

		// No lock stays held while the prompt waits on the user, and Cancel leaves nothing held
		rPackLocks.clear();
		if (!PromptRetryPublish(std::format("{}\nEach pack above is locked by a process that does not share delete. Close it and press OK to retry, or press Cancel to abort the export without replacing any output.", lockedPacks)))
		{
			for (const PendingPublish& rPendingPublish : sPendingPublishes)
			{
				std::filesystem::remove(rPendingPublish.temporaryManifestFile);
				std::filesystem::remove(rPendingPublish.temporaryPackFile);
				std::filesystem::remove(rPendingPublish.temporaryHeaderFile);
			}
			return false;
		}
	}
}

// Publishes each pending type in export order, closing its pack lock from rPackLocks right after its pack step. Returns
// false when any type's publish is cancelled at its retry prompt, after removing that type's temporary manifest, pack,
// and header and setting its bCancelled.
static bool PublishPendingExports(std::vector<common::ScopedHandle>& rPackLocks)
{
	bool bSuccess = true;
	for (int64_t i = 0; i < std::ssize(sPendingPublishes); ++i)
	{
		PendingPublish& rPendingPublish = sPendingPublishes.at(i);
		// Only replace the header if it has changed (causes game re-compilation otherwise). A changed header's old file
		// is deleted only after the manifest publishes and the new one renamed in only after the pack commits, because
		// the header check in RunExportJobs only tests existence: a kill or cancel before the manifest publishes changes
		// no output, an old header left beside the new manifest is re-dirtied by the manifest's pack-age and contentCrc
		// checks, and a header missing after its delete re-dirties the type next run.
		bool bHeaderChanged = !common::ContentsEqual(rPendingPublish.temporaryHeaderFile, rPendingPublish.headerFile);
		if (!bHeaderChanged)
		{
			std::filesystem::remove(rPendingPublish.temporaryHeaderFile);
		}

		bool bPublished = PublishManifestAndPack(rPendingPublish.temporaryManifestFile, rPendingPublish.manifestFile, rPendingPublish.temporaryPackFile, rPendingPublish.packFile, bHeaderChanged ? rPendingPublish.headerFile : std::filesystem::path());
		rPackLocks.at(i).reset();
		if (!bPublished)
		{
			std::filesystem::remove(rPendingPublish.temporaryManifestFile);
			std::filesystem::remove(rPendingPublish.temporaryPackFile);
			std::filesystem::remove(rPendingPublish.temporaryHeaderFile);
			rPendingPublish.bCancelled = true;
			bSuccess = false;
		}
		else if (bHeaderChanged)
		{
			std::filesystem::rename(rPendingPublish.temporaryHeaderFile, rPendingPublish.headerFile);
		}
	}
	return bSuccess;
}

static bool GenerateDataTypesHeader(const std::filesystem::path& rOutPath)
{
	std::stringstream content;
	content << "#pragma once" << std::endl;
	content << std::endl;
	content << "// This file is automatically generated by the Data Packer" << std::endl;
	content << std::endl;
	content << "namespace data" << std::endl;
	content << "{" << std::endl;
	content << std::endl;
	content << "enum DataTypes" << std::endl;
	content << "{" << std::endl;
	for (const DataTypeEntry& rEntry : kpDataTypes)
	{
		content << "\tkDataType" << rEntry.enumSuffix << "," << std::endl;
	}
	content << "" << std::endl;
	content << "\tkDataTypeCount" << std::endl;
	content << "};" << std::endl;
	content << std::endl;
	content << "inline constexpr const char* kpcDataTypeNames[kDataTypeCount] =" << std::endl;
	content << "{" << std::endl;
	for (int64_t i = 0; i < kiDataTypeCount; ++i)
	{
		content << "\t\"" << kpDataTypes[i].displayName << "\"";
		if (i + 1 < kiDataTypeCount)
		{
			content << ",";
		}
		content << std::endl;
	}
	content << "};" << std::endl;
	content << std::endl;
	content << "} // namespace data" << std::endl;

	return WriteIfChanged(content.view(), rOutPath, "DataTypes.h");
}

static bool GenerateDataHeader(const std::filesystem::path& rOutPath)
{
	std::stringstream content;
	content << "#pragma once" << std::endl;
	content << std::endl;
	content << "// This file is automatically generated by the Data Packer" << std::endl;
	content << std::endl;
	content << "#include \"DataTypes.h\"" << std::endl;
	content << std::endl;
	for (const DataTypeEntry& rEntry : kpDataTypes)
	{
		content << "#include \"" << rEntry.headerFile << "\"" << std::endl;
	}

	return WriteIfChanged(content.view(), rOutPath, "Data.h");
}

// The two TuningConstants.json sections, in header order; only the first is simulation state.
constexpr std::string_view kpTuningSections[] = {"simulation", "client"};

enum class TuningComparison
{
	kGreaterThan,
	kAtLeast,
	kLessThan,
	kAtMost,
};

constexpr std::string_view kpTuningComparisonText[] = {">", ">=", "<", "<="};

// A range a reader of the tuning value needs. A rule applies when its key is present; a paired rule, bounded by
// boundKey's value instead of fBound, applies when both keys are.
struct TuningRule
{
	std::string_view key;
	TuningComparison eComparison = TuningComparison::kAtLeast;
	double fBound = 0.0;
	std::string_view boundKey;
};

// Each row names the reader that fails outside the bound; a key without a row has no such reader.
constexpr TuningRule kpTuningRules[] =
{
	{.key = "kfCellApothem", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                               // NavQuery divides
	{.key = "kfCellLandMarginMeters", .eComparison = TuningComparison::kAtLeast, .fBound = 0.0},                          // the elevation grid must cover the cell
	{.key = "kiElevationGridDimension", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                        // GridCoord divides
	{.key = "kfIslandScale", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                               // ExportIsland's scale
	{.key = "kiRegionSideCells", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                               // IslandChainPlacement divides
	{.key = "kiMaximumIslandsPerCell", .eComparison = TuningComparison::kAtLeast, .fBound = 108.0},                       // IslandChainPlacement asserts; the shipped ceiling is the only bound known to cover a listing
	{.key = "kiTickRate", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                                      // TimeStep divides
	{.key = "kiTickRate", .eComparison = TuningComparison::kAtMost, .fBound = 255.0},                                     // narrowed to uint8_t
	{.key = "kiMaximumAccumulatorTicks", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                       // 0 runs no tick
	{.key = "kiMaximumBufferedFrames", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                         // ServerBufferedFrames reads an empty deque
	{.key = "kfShipSpawnInterval", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                         // the spawn loop never ends
	{.key = "kiMaximumFleetSize", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                              // array extent
	{.key = "kiMaximumFleetsPerClient", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                        // at 0 the save read rejects each client's connect fleet
	{.key = "kiMaximumFleetsPerClient", .eComparison = TuningComparison::kAtMost, .fBound = static_cast<double>(common::kiMaxDeserializedCapacity)}, // the save read capacity ceiling
	{.key = "kiFighterSquadronCapacity", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                       // FindOpenFleetSquadron overfills a fleet
	{.key = "kiOmniSquadronCapacity", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                          // FindOpenFleetSquadron overfills a fleet
	{.key = "kfMinimumNavigationDelaySeconds", .eComparison = TuningComparison::kAtLeast, .fBound = 0.0},                 // a negative delay fires every tick
	{.key = "kfMinimumNavigationDelaySeconds", .eComparison = TuningComparison::kAtMost, .boundKey = "kfMaximumNavigationDelaySeconds"}, // HUD slider range
	{.key = "kfShipClimbSpeedFraction", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                    // FightersRender divides
	{.key = "kfFighterMaxSpeed", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                           // FightersRender divides
	{.key = "kfFighterBlockerLookaheadTime", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},               // Fighters divides
	{.key = "kfOmniArmor", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                                 // OmnisCombat divides
	{.key = "kfOmniShield", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                                // OmnisCombat divides
	{.key = "kfOmniRotateTowardsSpeed", .eComparison = TuningComparison::kAtLeast, .fBound = 0.0},                        // MathUtils denominator 2 + rate * dt
	{.key = "kfFighterMaxTurnRate", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                        // FleetCoordination divides
	{.key = "kfFighterTurnAcceleration", .eComparison = TuningComparison::kAtLeast, .fBound = 0.0},                       // ShipBehaviours square root
	{.key = "kfBattleshipTurnAcceleration", .eComparison = TuningComparison::kAtLeast, .fBound = 0.0},                    // ShipBehaviours square root
	{.key = "kfBattleshipMaxTurnRate", .eComparison = TuningComparison::kAtLeast, .fBound = 0.0},                         // a negative ClampMagnitude limit reverses the turn
	{.key = "kfBattleshipMaxSpeed", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                        // ApplyMovement divides
	{.key = "kfOmniMaximumSpeed", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                          // ApplyMovement divides
	{.key = "kfFramingFieldOfView", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                        // tangent of the half angle
	{.key = "kfFramingFieldOfView", .eComparison = TuningComparison::kLessThan, .fBound = 180.0},                         // tangent of the half angle
	{.key = "kfCameraFramingDefault", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                      // CameraBase divides
	{.key = "kfFramingMinimum", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                            // Game takes a logarithm
	{.key = "kfFramingMinimum", .eComparison = TuningComparison::kAtMost, .boundKey = "kfFramingMaximum"},                // std::clamp needs lo <= hi
	{.key = "kfMenuCameraFraming", .eComparison = TuningComparison::kAtLeast, .boundKey = "kfFramingMinimum"},            // ClientSettings rejects its own default
	{.key = "kfMenuCameraFraming", .eComparison = TuningComparison::kAtMost, .boundKey = "kfFramingMaximum"},             // ClientSettings rejects its own default
	{.key = "kfUiReferenceHeight", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                         // ImGuiManager divides
	{.key = "kfMinimumFarClip", .eComparison = TuningComparison::kGreaterThan, .fBound = 0.0},                            // far clip plane
	{.key = "kiIslandMeshArenaBytes", .eComparison = TuningComparison::kAtLeast, .fBound = 1.0},                          // Vulkan buffer and VMA block size
};

static bool MeetsTuningComparison(double fValue, TuningComparison eComparison, double fBound)
{
	switch (eComparison)
	{
		case TuningComparison::kGreaterThan:
			return fValue > fBound;
		case TuningComparison::kAtLeast:
			return fValue >= fBound;
		case TuningComparison::kLessThan:
			return fValue < fBound;
		case TuningComparison::kAtMost:
			return fValue <= fBound;
	}
	ASSERT(false);
	std::unreachable();
}

// kf (float) or ki (int64_t), then an uppercase letter, then letters and digits.
static bool IsTuningName(std::string_view name)
{
	if (name.size() < 3 || name[0] != 'k' || (name[1] != 'f' && name[1] != 'i') || name[2] < 'A' || name[2] > 'Z')
	{
		return false;
	}
	return std::ranges::all_of(name.substr(3), [](char c)
	{
		return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
	});
}

struct TuningValue
{
	std::string_view section;
	// A kf value after its one float conversion, so a rule judges the value the header holds
	double fValue = 0.0;
};

// Trust boundary: TuningConstants.json is an authored project file. Throws std::runtime_error naming the file, the
// section, the key, and the bound where one applies on the first invalid value.
static nlohmann::json ReadTuningConstants(const std::filesystem::path& rTuningPath)
{
	if (!std::filesystem::is_regular_file(rTuningPath))
	{
		throw std::runtime_error(std::format("\"{}\" is missing", rTuningPath));
	}
	std::vector<std::byte> bytes;
	try
	{
		bytes = common::ReadEntireFile(rTuningPath);
	}
	catch (const std::exception& rException)
	{
		throw std::runtime_error(std::format("\"{}\" could not be read: {}", rTuningPath, common::Utf8ToWide(rException.what())));
	}
	const char* pcText = reinterpret_cast<const char*>(bytes.data());
	nlohmann::json tuning = nlohmann::json::parse(pcText, pcText + std::ssize(bytes), nullptr, false);
	if (tuning.is_discarded())
	{
		throw std::runtime_error(std::format("\"{}\" is not valid JSON", rTuningPath));
	}
	if (!tuning.is_object() || tuning.size() != std::size(kpTuningSections) || !tuning.contains("simulation") || !tuning.contains("client"))
	{
		throw std::runtime_error(std::format("\"{}\" must be an object holding exactly \"simulation\" and \"client\"", rTuningPath));
	}

	std::unordered_map<std::string_view, TuningValue> values;
	for (std::string_view section : kpTuningSections)
	{
		const nlohmann::json& rSection = tuning.at(section);
		if (!rSection.is_object())
		{
			throw std::runtime_error(std::format("\"{}\" {} must be an object", rTuningPath, section));
		}
		for (const auto& [rName, rValue] : rSection.items())
		{
			if (!IsTuningName(rName))
			{
				throw std::runtime_error(std::format("\"{}\" {}.{} must be named kf or ki, then an uppercase letter, then letters and digits", rTuningPath, section, rName));
			}
			double fValue = 0.0;
			if (rName.starts_with("kf"))
			{
				if (!rValue.is_number())
				{
					throw std::runtime_error(std::format("\"{}\" {}.{} must be a number", rTuningPath, section, rName));
				}
				double fRead = rValue.get<double>();
				if (!std::isfinite(fRead) || std::abs(fRead) > std::numeric_limits<float>::max())
				{
					throw std::runtime_error(std::format("\"{}\" {}.{} must fit in a finite float", rTuningPath, section, rName));
				}
				fValue = static_cast<double>(static_cast<float>(fRead));
			}
			else
			{
				if (!rValue.is_number_integer() || (rValue.is_number_unsigned() && !std::in_range<int64_t>(rValue.get<uint64_t>())))
				{
					throw std::runtime_error(std::format("\"{}\" {}.{} must be an integer within int64_t", rTuningPath, section, rName));
				}
				fValue = static_cast<double>(rValue.get<int64_t>());
			}
			values.try_emplace(rName, TuningValue {.section = section, .fValue = fValue});
		}
	}

	if (!tuning.at("simulation").contains("kfIslandScale"))
	{
		throw std::runtime_error(std::format("\"{}\" simulation must hold kfIslandScale", rTuningPath));
	}

	for (const TuningRule& rRule : kpTuningRules)
	{
		auto valueIt = values.find(rRule.key);
		if (valueIt == values.end())
		{
			continue;
		}
		double fBound = rRule.fBound;
		std::string bound = std::format("{}", fBound);
		if (!rRule.boundKey.empty())
		{
			auto boundIt = values.find(rRule.boundKey);
			if (boundIt == values.end())
			{
				continue;
			}
			fBound = boundIt->second.fValue;
			bound = std::format("{}.{} ({})", boundIt->second.section, rRule.boundKey, fBound);
		}
		const TuningValue& rValue = valueIt->second;
		if (!MeetsTuningComparison(rValue.fValue, rRule.eComparison, fBound))
		{
			throw std::runtime_error(std::format("\"{}\" {}.{} is {}; it must be {} {}", rTuningPath, rValue.section, rRule.key, rValue.fValue, kpTuningComparisonText[std::to_underlying(rRule.eComparison)], bound));
		}
	}
	return tuning;
}

static void WriteTuningValues(std::stringstream& rContent, const nlohmann::json& rSection)
{
	for (const auto& [rName, rValue] : rSection.items())
	{
		if (rName.starts_with("kf"))
		{
			rContent << "inline constexpr float " << rName << " = " << FloatLiteral(static_cast<float>(rValue.get<double>())) << ";" << std::endl;
		}
		else
		{
			rContent << "inline constexpr int64_t " << rName << " = " << rValue.get<int64_t>() << ";" << std::endl;
		}
	}
}

// Values come in nlohmann's sorted key order. The fingerprint is the high 62 bits of the simulation section's CRC:
// common::Crc folds by multiply, so its low bits depend only on low state bits, and 62 bits leave room for the other
// frame version terms without overflowing int64_t.
static std::string BuildTuningConstantsHeader(const nlohmann::json& rTuning)
{
	const nlohmann::json& rSimulation = rTuning.at("simulation");
	std::stringstream content;
	content << "#pragma once" << std::endl;
	content << std::endl;
	content << "// This file is automatically generated by the Data Packer from the project's Data/TuningConstants.json" << std::endl;
	content << std::endl;
	content << "namespace game" << std::endl;
	content << "{" << std::endl;
	content << std::endl;
	WriteTuningValues(content, rSimulation);
	content << "inline constexpr int64_t kiSimulationTuningFingerprint = " << static_cast<int64_t>(common::Crc(rSimulation.dump()) >> 2) << ";" << std::endl;
	content << std::endl;
	content << "#if defined(BT_CLIENT)" << std::endl;
	content << std::endl;
	WriteTuningValues(content, rTuning.at("client"));
	content << std::endl;
	content << "#endif" << std::endl;
	content << std::endl;
	content << "} // namespace game" << std::endl;
	return content.str();
}

bool MainThread(int64_t iArgumentCount, char* ppcArguments[], DataPackerRunSummary& rRunSummary)
{
	common::Multithreading multithreading(std::max<int64_t>(0, common::HardwareCoreCount() - 3));
	sGeneratedCrcNames.clear();
	ExportModel::sContentKeys.clear();
	sPendingPublishes.clear();
	sbPublishIdentityRecorded = false;

	LOG(kDefault, kDebug, "\nData Packer");
	ScopedLogIndent scopedLogIndent;

	VERIFY_SUCCESS(XMVerifyCPUSupport());

	Texture::StaticInitialize();

	FileManager::EnsureLocalResult eInitializationResult = FileManager::EnsureLocalResult::kAlreadyLocal;
	auto pFileManager = std::make_unique<FileManager>(std::span(ppcArguments, static_cast<size_t>(iArgumentCount)), eInitializationResult);
	if (eInitializationResult == FileManager::EnsureLocalResult::kCancelled || eInitializationResult == FileManager::EnsureLocalResult::kFailed)
	{
		pFileManager.reset();
		return false;
	}

	// An absent identity validates no stamp, so recording one only lets the next refresh stamp unchanged data
	std::filesystem::path identityPath = GetPublishIdentityPath();
	if (!std::filesystem::exists(identityPath))
	{
		RecordPublishIdentity();
	}

	// Before any job, because the Island job version and scale fold the island scale this reads
	nlohmann::json tuningConstants = ReadTuningConstants(gpFileManager->mpInputDirectories[1] / "TuningConstants.json");
	ExportIsland::sfIslandScale = static_cast<float>(tuningConstants.at("simulation").at("kfIslandScale").get<double>());
	std::string tuningConstantsHeader = BuildTuningConstantsHeader(tuningConstants);

	bool bSuccess = true;

	// Scene and Island need to be first as they can create new textures and models
	std::expected<bool, FileManager::EnsureLocalResult> exportResult = RunExportJobs<ExportScene>(rRunSummary);
	if (!exportResult)
	{
		return false;
	}
	bSuccess &= *exportResult;
	BakeIslandIntermediates();
	int64_t iIslandsPublish = std::ssize(sPendingPublishes);
	exportResult = RunExportJobs<ExportIsland>(rRunSummary);
	if (!exportResult)
	{
		return false;
	}
	bSuccess &= *exportResult;
	bool bIslandsExported = *exportResult;
	bool bIslandsPending = std::ssize(sPendingPublishes) > iIslandsPublish;

	// Contained IBL failures, so the second pass and every later export still run.
	bSuccess &= GenerateIrradianceCubemaps();
	bSuccess &= GeneratePreFilteredCubemaps();

	// HitShape follows Model directly: its jobs check the content keys Model discovery records, after every model job
	// has finished.
	exportResult = RunAllMainExports<ExportAudio, ExportModel, ExportHitShape, ExportShader, ExportTexture, ExportRaw>(rRunSummary);
	if (!exportResult)
	{
		return false;
	}
	bSuccess &= *exportResult;

	std::vector<common::ScopedHandle> packLocks;
	if (!CheckPendingPacksUnlocked(packLocks))
	{
		return false;
	}
	bSuccess &= PublishPendingExports(packLocks);

	if (!GenerateDataTypesHeader(gpFileManager->mOutputDirectory / "DataTypes.h"))
	{
		return false;
	}
	if (!GenerateDataHeader(gpFileManager->mOutputDirectory / "Data.h"))
	{
		return false;
	}
	// The header's island scale must match the published Islands manifest version, so the header advances only once the
	// Islands export and publish succeed
	bool bIslandsPublished = bIslandsExported && (!bIslandsPending || !sPendingPublishes.at(iIslandsPublish).bCancelled);
	if (bIslandsPublished && !WriteIfChanged(tuningConstantsHeader, gpFileManager->mOutputDirectory / "TuningConstants.h", "TuningConstants.h"))
	{
		return false;
	}

	if (!attribution::CopyThirdPartyLicenses())
	{
		return false;
	}

	return bSuccess;
}

bool MaterializeData(char* ppcArguments[])
{
	std::array<char*, 4> fileManagerArguments {ppcArguments[0], ppcArguments[2], ppcArguments[3], ppcArguments[4]};
	FileManager::EnsureLocalResult eInitializationResult = FileManager::EnsureLocalResult::kAlreadyLocal;
	auto pFileManager = std::make_unique<FileManager>(fileManagerArguments, eInitializationResult, FileManager::InitializationMode::kDataOnly);
	if (eInitializationResult == FileManager::EnsureLocalResult::kCancelled || eInitializationResult == FileManager::EnsureLocalResult::kFailed)
	{
		pFileManager.reset();
		return false;
	}
	FileManager::EnsureLocalResult eResult = gpFileManager->EnsureLocal(FileManager::OutputRoot::kData);
	return eResult != FileManager::EnsureLocalResult::kCancelled && eResult != FileManager::EnsureLocalResult::kFailed;
}

static std::filesystem::path GetRepositoryRootFromExecutable()
{
	std::wstring executableBuffer(32'768, L'\0');
	int64_t iLength = GetModuleFileNameW(nullptr, executableBuffer.data(), static_cast<DWORD>(executableBuffer.size()));
	if (iLength == 0 || iLength >= std::ssize(executableBuffer))
	{
		throw std::runtime_error(std::format("Unable to resolve DataPacker executable path (GetModuleFileNameW returned {}, Win32 {})", iLength, GetLastError()));
	}

	std::filesystem::path executablePath(std::wstring(executableBuffer.data(), static_cast<size_t>(iLength)));
	std::wstring executableName = executablePath.filename().native();
	if (CompareStringOrdinal(executableName.c_str(), -1, L"DataPacker.exe", -1, TRUE) != CSTR_EQUAL
	 && CompareStringOrdinal(executableName.c_str(), -1, L"DataPacker.Debug.exe", -1, TRUE) != CSTR_EQUAL)
	{
		throw std::runtime_error(std::format(R"(DataPacker executable path has unexpected layout: {} (expected suffix DataPacker\Platforms\VisualStudio2026\Output\DataPacker.exe or DataPacker.Debug.exe))", executablePath));
	}

	static constexpr const wchar_t* kpwcExpectedDirectories[] =
	{
		L"Output",
		L"VisualStudio2026",
		L"Platforms",
		L"DataPacker",
	};
	std::filesystem::path repositoryRoot = executablePath.parent_path();
	for (const wchar_t* pwcExpected : kpwcExpectedDirectories)
	{
		if (CompareStringOrdinal(repositoryRoot.filename().native().c_str(), -1, pwcExpected, -1, TRUE) != CSTR_EQUAL)
		{
			throw std::runtime_error(std::format(R"(DataPacker executable path has unexpected layout: {} (expected suffix DataPacker\Platforms\VisualStudio2026\Output\DataPacker.exe or DataPacker.Debug.exe))", executablePath));
		}
		repositoryRoot = repositoryRoot.parent_path();
	}
	return repositoryRoot;
}

// Must select the same projects, in the same order, as Get-AgentGameProjects in AgentScriptCommon.psm1.
static std::vector<std::wstring> DiscoverGameProjects(const std::filesystem::path& rRepositoryRoot)
{
	std::vector<std::wstring> projectNames;
	for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(rRepositoryRoot / "Projects"))
	{
		std::wstring projectName = rEntry.path().filename().native();
		std::filesystem::path projectFiles = rEntry.path() / "Platforms" / "VisualStudio2026";
		if (rEntry.is_directory() && std::filesystem::is_regular_file(projectFiles / (projectName + L".vcxproj")) && std::filesystem::is_regular_file(projectFiles / (projectName + L"Server.vcxproj")))
		{
			projectNames.push_back(std::move(projectName));
		}
	}
	std::ranges::sort(projectNames);
	return projectNames;
}

static bool RunProject(int64_t iArgumentCount, char* ppcArguments[])
{
	std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();
	DataPackerRunSummary runSummary;
	auto LogSummary = [&runSummary, startTime](bool bSuccess)
	{
		{
			// Clean jobs are the expected case, so only exports and failures get a line inside the block.
			ScopedLogIndent scopedLogIndent;
			if (runSummary.iExportedJobs > 0)
			{
				LOG(kDefault, kInfo, "Exported: {}", runSummary.iExportedJobs);
			}
			if (runSummary.iFailedJobs > 0)
			{
				LOG(kDefault, kInfo, "Failed: {}", runSummary.iFailedJobs);
			}
		}
		int64_t iElapsedSeconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - startTime).count();
		LOG(kDefault, kInfo, "Time: {}s ({})", iElapsedSeconds, bSuccess ? "Success" : "Failed");
	};

	try
	{
		bool bSuccess = MainThread(iArgumentCount, ppcArguments, runSummary);
		LogSummary(bSuccess);
		return bSuccess;
	}
	catch (...)
	{
		LogSummary(false);
		throw;
	}
}

static bool RunCommand(int64_t iArgumentCount, char* ppcArguments[])
{
	if (iArgumentCount >= 2 && std::string_view(ppcArguments[1]) == "--materialize-data")
	{
		// CLI trust boundary: data materialization takes exactly the two input roots and output Data path
		if (iArgumentCount != 5)
		{
			std::printf("--materialize-data requires exactly <engine-data> <project-data> <output-data>\n");
			return false;
		}
		return MaterializeData(ppcArguments);
	}

	if (iArgumentCount != 1)
	{
		return RunProject(iArgumentCount, ppcArguments);
	}

	std::filesystem::path repositoryRoot = GetRepositoryRootFromExecutable();
	std::string engineDataDirectory = (repositoryRoot / "Engine" / "Data").string();
	bool bSuccess = true;
	for (const std::wstring& rProjectName : DiscoverGameProjects(repositoryRoot))
	{
		std::filesystem::path projectDirectory = repositoryRoot / "Projects" / rProjectName;
		std::string projectDataDirectory = (projectDirectory / "Data").string();
		std::string outputDirectory = (projectDirectory / "Platforms" / "VisualStudio2026" / "Output" / "Data").string();
		std::array<char*, 4> projectArguments {ppcArguments[0], engineDataDirectory.data(), projectDataDirectory.data(), outputDirectory.data()};
		bSuccess &= RunProject(std::ssize(projectArguments), projectArguments.data());
	}
	return bSuccess;
}

static bool RunCommandWithExceptionHandling(int64_t iArgumentCount, char* ppcArguments[])
{
	bool bSuccess = false;
	try
	{
		bSuccess = RunCommand(iArgumentCount, ppcArguments);
	}
	catch (const std::exception& rException)
	{
		std::string message = rException.what()[0] == '\0' ? "Empty std::exception message escaped DataPacker" : rException.what();
		diagnostic::Record record
		{
			.eSeverity = diagnostic::Severity::kError,
			.title = "Data Packer - std::exception",
			.message = std::move(message),
			.eButtons = diagnostic::ButtonContract::kOk,
			.eIcon = diagnostic::ModalIcon::kNone,
		};
		diagnostic::Report(record);
	}
	catch (...)
	{
		diagnostic::Record record
		{
			.eSeverity = diagnostic::Severity::kError,
			.title = "Data Packer - Unknown exception",
			.message = "Unknown non-standard exception escaped DataPacker",
			.eButtons = diagnostic::ButtonContract::kOk,
			.eIcon = diagnostic::ModalIcon::kNone,
		};
		diagnostic::Report(record);
	}
	return bSuccess;
}

static int64_t ProcessMain(int64_t iArgumentCount, char* ppcArguments[])
{
	HANDLE handleMutex = CreateMutex(nullptr, TRUE, "BrokenEngineDataPacker");
	if (handleMutex == nullptr)
	{
		int64_t iError = GetLastError();
		diagnostic::Record record
		{
			.eSeverity = diagnostic::Severity::kError,
			.title = "Data Packer - std::exception",
			.message = std::format("CreateMutex failed (Win32 {})", iError),
			.eButtons = diagnostic::ButtonContract::kOk,
			.eIcon = diagnostic::ModalIcon::kNone,
		};
		diagnostic::Report(record);
		return 1;
	}

	// A handle for an existing mutex is not owned until the wait succeeds, so failed waits only close it.
	bool bOwnsMutex = true;
	auto MutexDeleter = [&bOwnsMutex](void* pHandle)
	{
		if (bOwnsMutex)
		{
			ReleaseMutex(pHandle);
		}
		CloseHandle(pHandle);
	};
	std::unique_ptr<void, decltype(MutexDeleter)> pMutex(handleMutex, MutexDeleter);
	if (GetLastError() == ERROR_ALREADY_EXISTS)
	{
		bOwnsMutex = false;
		std::printf("DataPacker is already running, waiting...\n");
		// Windows mutex waits by the owning thread acquire recursively; every acquisition requires a matching release.
		int64_t iWaitResult = WaitForSingleObject(handleMutex, INFINITE);
		if (iWaitResult == WAIT_FAILED)
		{
			int64_t iError = GetLastError();
			diagnostic::Record record
			{
				.eSeverity = diagnostic::Severity::kError,
				.title = "Data Packer - std::exception",
				.message = std::format("WaitForSingleObject failed (Win32 {})", iError),
				.eButtons = diagnostic::ButtonContract::kOk,
				.eIcon = diagnostic::ModalIcon::kNone,
			};
			diagnostic::Report(record);
			return 1;
		}
		if (iWaitResult != WAIT_OBJECT_0 && iWaitResult != WAIT_ABANDONED)
		{
			diagnostic::Record record
			{
				.eSeverity = diagnostic::Severity::kError,
				.title = "Data Packer - std::exception",
				.message = std::format("WaitForSingleObject returned unexpected result {}", iWaitResult),
				.eButtons = diagnostic::ButtonContract::kOk,
				.eIcon = diagnostic::ModalIcon::kNone,
			};
			diagnostic::Report(record);
			return 1;
		}
		bOwnsMutex = true;
	}

	bool bSuccess = false;

	if (IsDebuggerPresent() == TRUE)
	{
		bSuccess = RunCommand(iArgumentCount, ppcArguments);
	}
	else
	{
		bSuccess = RunCommandWithExceptionHandling(iArgumentCount, ppcArguments);
	}

	fflush(stdout);
	return bSuccess ? 0 : 1;
}

int main(int iArgumentCount, char* ppcArguments[])
{
	return static_cast<int>(common::ThreadLocal::Entry(ProcessMain, common::kiMinWorkbufferSize, std::nullopt, false)(iArgumentCount, ppcArguments));
}

#if defined(_CRTDBG_MAP_ALLOC)

[[nodiscard]] _Ret_notnull_ _Post_writable_byte_size_(uiSize) void* operator new(std::size_t uiSize) noexcept(false)
{
	void* pAllocation = std::malloc(uiSize);
	__assume(pAllocation != nullptr);
	return pAllocation;
}
[[nodiscard]] _Ret_notnull_ _Post_writable_byte_size_(uiSize) void* operator new[](std::size_t uiSize) noexcept(false)
{
	void* pAllocation = std::malloc(uiSize);
	__assume(pAllocation != nullptr);
	return pAllocation;
}
[[nodiscard]] _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(uiSize) void* operator new  (std::size_t uiSize, const std::nothrow_t&) noexcept
{
	return std::malloc(uiSize);
}
[[nodiscard]] _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(uiSize) void* operator new[](std::size_t uiSize, const std::nothrow_t&) noexcept
{
	return std::malloc(uiSize);
}
[[nodiscard]] _Ret_notnull_ _Post_writable_byte_size_(uiSize) void* operator new  (std::size_t uiSize, std::align_val_t eAlignment) noexcept(false)
{
	void* pAllocation = _aligned_malloc(uiSize, static_cast<size_t>(eAlignment));
	__assume(pAllocation != nullptr);
	return pAllocation;
}
[[nodiscard]] _Ret_notnull_ _Post_writable_byte_size_(uiSize) void* operator new[](std::size_t uiSize, std::align_val_t eAlignment) noexcept(false)
{
	void* pAllocation = _aligned_malloc(uiSize, static_cast<size_t>(eAlignment));
	__assume(pAllocation != nullptr);
	return pAllocation;
}
[[nodiscard]] _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(uiSize) void* operator new  (std::size_t uiSize, std::align_val_t eAlignment, const std::nothrow_t&) noexcept
{
	return _aligned_malloc(uiSize, static_cast<size_t>(eAlignment));
}
[[nodiscard]] _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(uiSize) void* operator new[](std::size_t uiSize, std::align_val_t eAlignment, const std::nothrow_t&) noexcept
{
	return _aligned_malloc(uiSize, static_cast<size_t>(eAlignment));
}

void operator delete(void* pAllocation) noexcept
{
	std::free(pAllocation);
}
void operator delete[](void* pAllocation) noexcept
{
	std::free(pAllocation);
}
void operator delete  (void* pAllocation, const std::nothrow_t&) noexcept
{
	std::free(pAllocation);
}
void operator delete[](void* pAllocation, const std::nothrow_t&) noexcept
{
	std::free(pAllocation);
}
void operator delete  (void* pAllocation, std::size_t) noexcept
{
	std::free(pAllocation);
}
void operator delete[](void* pAllocation, std::size_t) noexcept
{
	std::free(pAllocation);
}
void operator delete  (void* pAllocation, std::align_val_t) noexcept
{
	_aligned_free(pAllocation);
}
void operator delete[](void* pAllocation, std::align_val_t) noexcept
{
	_aligned_free(pAllocation);
}
void operator delete  (void* pAllocation, std::size_t, std::align_val_t) noexcept
{
	_aligned_free(pAllocation);
}
void operator delete[](void* pAllocation, std::size_t, std::align_val_t) noexcept
{
	_aligned_free(pAllocation);
}
void operator delete  (void* pAllocation, std::align_val_t, const std::nothrow_t&) noexcept
{
	_aligned_free(pAllocation);
}
void operator delete[](void* pAllocation, std::align_val_t, const std::nothrow_t&) noexcept
{
	_aligned_free(pAllocation);
}

struct CrtBreakAllocSetter
{
	CrtBreakAllocSetter()
	{
		_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);

	}
};

CrtBreakAllocSetter gCrtBreakAllocSetter;

#endif
