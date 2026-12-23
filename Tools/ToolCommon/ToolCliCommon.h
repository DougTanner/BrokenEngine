#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <windows.h>
// The CNG header needs the Windows types <windows.h> declares, so it follows it.
#include <bcrypt.h>

// nlohmann::json (ThirdParty/json submodule), mirroring Common/ExternalHeaders.h for the PCH-backed builds.
#include "json/single_include/nlohmann/json.hpp"

namespace toolcli
{

inline constexpr int64_t kiExitOk = 0;
inline constexpr int64_t kiExitStateConflict = 2;
inline constexpr int64_t kiExitFailure = 1;

class Handle
{
public:
	Handle() = default;
	explicit Handle(HANDLE handle);
	~Handle();

	Handle(const Handle&) = delete;
	Handle& operator=(const Handle&) = delete;
	Handle(Handle&& rOther) noexcept;
	Handle& operator=(Handle&& rOther) noexcept;

	[[nodiscard]] HANDLE Get() const;
	[[nodiscard]] bool IsValid() const;
	HANDLE Release();
	void Reset(HANDLE handle = INVALID_HANDLE_VALUE);

private:
	HANDLE mHandle = INVALID_HANDLE_VALUE;
};

struct ProcessResult
{
	DWORD uiExitCode = ERROR_GEN_FAILURE;
	std::string output;
};

inline constexpr uint32_t kuiRunProcessMergeStandardError = 1ui32 << 0;
inline constexpr uint32_t kuiRunProcessKillOnJobClose = 1ui32 << 1;
inline constexpr uint32_t kuiRunProcessNoWindow = 1ui32 << 2;
inline constexpr uint32_t kuiRunProcessLowPriority = 1ui32 << 3;

struct RunProcessOptions
{
	uint32_t uiFlags = 0;
	// Non-empty removes inherited variables whose name starts with this prefix (case-insensitive) before environmentOverrides.
	std::wstring removedEnvironmentPrefix;
	// Present values set or replace the variable (case-insensitive key match); std::nullopt removes an inherited variable.
	std::vector<std::pair<std::wstring, std::optional<std::wstring>>> environmentOverrides;
	// When set, each read chunk goes to the sink instead of ProcessResult::output.
	std::function<void(std::span<const char>)> OutputSink;
	// When set, receives the composed failure text; null stays silent.
	std::function<void(std::string_view)> FailureSink;
	// Wall-clock time, in FILETIME ticks, at which the child's whole process tree is ended with exit code ERROR_TIMEOUT.
	// Implies kuiRunProcessKillOnJobClose.
	std::optional<int64_t> optionalDeadlineUtcTicks;
};

enum class FileIoErrorPhase
{
	kNone,
	kCreateParentDirectory,
	kOpen,
	kIo,
};

struct FileIoResult
{
	FileIoErrorPhase eErrorPhase = FileIoErrorPhase::kNone;
	DWORD uiWindowsError = ERROR_SUCCESS;

	[[nodiscard]] bool Succeeded() const
	{
		return eErrorPhase == FileIoErrorPhase::kNone;
	}
};

FileIoResult ReadBinaryFile(const std::filesystem::path& rPath, std::string& rBytes);
FileIoResult WriteBinaryFile(const std::filesystem::path& rPath, std::string_view bytes);

// pExecutable may be null to search PATH using the first argument.
std::optional<ProcessResult> RunProcess(const std::filesystem::path* pExecutable, const std::vector<std::wstring>& rArguments, const RunProcessOptions& rOptions);
std::optional<ProcessResult> RunGitWithOptions(const std::vector<std::wstring>& rArguments, const RunProcessOptions& rOptions);
std::optional<std::string> RunGit(const std::vector<std::wstring>& rArguments);

void SetToolName(std::string_view name);
std::optional<std::string> GenerateToken();
int64_t PrintOwnerToken();
void Fail(std::string_view message);
void FailWindows(std::string_view operation);
std::string WideToUtf8(std::wstring_view value);
std::wstring Utf8ToWide(std::string_view value);
std::wstring QuoteCommandLineArgument(std::wstring_view argument);
std::wstring BuildCommandLine(const std::vector<std::wstring>& rArguments);
std::optional<std::wstring> GetEnvironmentValue(const wchar_t* pName);
std::filesystem::path GetLocalApplicationDataPath();
// Prefixes an absolute drive path with the extended-length marker so raw Win32 file APIs and ifstream tolerate
// paths past MAX_PATH; returns UNC, already-prefixed, and relative paths unchanged.
std::filesystem::path ExtendedLengthPath(std::filesystem::path path);
std::wstring ToLowerInvariant(std::wstring value);
bool EndsWithCaseInsensitive(std::wstring_view value, std::wstring_view suffix);
std::string TrimLineEndings(std::string value);

} // namespace toolcli
