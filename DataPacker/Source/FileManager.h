#pragma once

#include "InputFingerprint.h"

class FileManager : public common::Singleton<FileManager>
{
public:
	enum class OutputRoot
	{
		kData,
		kAttribution,
	};

	enum class EnsureLocalResult
	{
		kAlreadyLocal,
		kMaterialized,
		kCancelled,
		kFailed,
	};

	enum class InitializationMode
	{
		kFull,
		kDataOnly,
	};

	enum class ExportFlags : uint8_t
	{
		kAllowGaeaExport = 0x01,
	};

	FileManager(std::span<char*> argvSpan, EnsureLocalResult& reInitializationResult, InitializationMode eMode = InitializationMode::kFull);

	std::filesystem::path mpInputDirectories[2];
	std::filesystem::path mCacheDirectory;
	std::filesystem::path mGaeaCacheDirectory;
	std::filesystem::path mOutputDirectory;
	std::filesystem::path mThirdPartyDirectory;
	std::string mProjectName;
	std::unique_ptr<InputFingerprintCache> mpInputFingerprintCache;

	bool mbForbidExpensiveExport = false;
	bool mbForbidGaeaExport = false;
	common::Flags<ExportFlags> mExportFlags;

	EnsureLocalResult EnsureLocal(OutputRoot eRoot);

private:
	enum class OutputRootState
	{
		kLocal,
		kRecognizedPrimaryLink,
		kAbsent,
		kUnvalidatedReparse,
	};

	struct OutputRootInfo
	{
		std::filesystem::path source;
		std::filesystem::path destination;
		OutputRootState eState = OutputRootState::kLocal;
	};

	EnsureLocalResult InitializeWorktreeOutputs(InitializationMode eMode);
	EnsureLocalResult ReconcileWorktreeOutput(OutputRootInfo& rRoot);
	EnsureLocalResult MaterializeOutput(OutputRootInfo& rRoot);

	OutputRootInfo mDataOutput;
	OutputRootInfo mAttributionOutput;

};

enum class PublishSourceMode
{
	kRemoveSource,
	kPreserveSource,
};

struct PublishFileResult
{
	bool bChanged = false;
	std::string hash;
};

void WriteEntireFile(const std::filesystem::path& rPath, std::string_view contents);
std::optional<std::wstring> TryGetOnDiskFilename(const std::filesystem::path& rPath);
bool HasExactFilename(const std::filesystem::path& rPath);
void SortAndDeduplicateDependencies(std::vector<nlohmann::json>& rDependencies);
std::filesystem::path GetStagingDirectory();
PublishFileResult PublishFileIfChanged(const std::filesystem::path& rSource, const std::filesystem::path& rDestination, const std::filesystem::path& rSiblingTempPath, const std::function<void()>& rBeforeMutate, PublishSourceMode eSourceMode = PublishSourceMode::kRemoveSource);
std::string PathToUtf8(const std::filesystem::path& rPath);
std::filesystem::path PathFromUtf8(std::string_view utf8Value);
std::optional<std::filesystem::path> FindExecutableOnPath(const wchar_t* pcExecutable);

inline FileManager* gpFileManager = nullptr;
