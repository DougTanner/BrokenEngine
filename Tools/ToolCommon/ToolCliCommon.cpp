#include "ToolCliCommon.h"

#include "../../Common/ProcessPriority.h"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <limits>
#include <memory>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace toolcli
{

static std::string sToolName = "ToolCli";

static void ReportProcessFailure(const RunProcessOptions& rOptions, std::string_view operation)
{
	int64_t iError = ::GetLastError();
	if (rOptions.FailureSink)
	{
		rOptions.FailureSink(std::string(operation) + " failed (Windows error " + std::to_string(iError) + ")");
	}
}

Handle::Handle(HANDLE handle) :
	mHandle(handle)
{
}

Handle::~Handle()
{
	Reset();
}

Handle::Handle(Handle&& rOther) noexcept :
	mHandle(rOther.Release())
{
}

Handle& Handle::operator=(Handle&& rOther) noexcept
{
	if (this != &rOther)
	{
		Reset(rOther.Release());
	}
	return *this;
}

HANDLE Handle::Get() const
{
	return mHandle;
}

bool Handle::IsValid() const
{
	return mHandle != nullptr && mHandle != INVALID_HANDLE_VALUE;
}

HANDLE Handle::Release()
{
	HANDLE handle = mHandle;
	mHandle = INVALID_HANDLE_VALUE;
	return handle;
}

void Handle::Reset(HANDLE handle)
{
	if (IsValid())
	{
		::CloseHandle(mHandle);
	}
	mHandle = handle;
}

static bool CanInheritHandle(HANDLE handle)
{
	if (handle == nullptr || handle == INVALID_HANDLE_VALUE)
	{
		return false;
	}
	DWORD uiFlags = 0;
	return ::GetHandleInformation(handle, &uiFlags) != FALSE && (uiFlags & HANDLE_FLAG_INHERIT) != 0;
}

static std::optional<std::vector<wchar_t>> BuildMergedEnvironmentBlock(std::wstring_view removedEnvironmentPrefix, const std::vector<std::pair<std::wstring, std::optional<std::wstring>>>& rOverrides)
{
	std::wstring lowerRemovedPrefix;
	if (!removedEnvironmentPrefix.empty())
	{
		lowerRemovedPrefix = ToLowerInvariant(std::wstring(removedEnvironmentPrefix));
		if (lowerRemovedPrefix.empty())
		{
			return std::nullopt;
		}
	}

	LPWCH pRawBlock = ::GetEnvironmentStringsW();
	if (pRawBlock == nullptr)
	{
		return std::nullopt;
	}
	using ScopedEnvironmentStrings = std::unique_ptr<wchar_t, decltype([](wchar_t* pBlock) noexcept
	{
		::FreeEnvironmentStringsW(pBlock);
	})>;
	ScopedEnvironmentStrings pEnvironmentGuard(pRawBlock);

	struct EnvironmentEntry
	{
		std::wstring key;
		std::wstring lowerKey;
		std::wstring value;
	};

	std::unordered_map<std::wstring, EnvironmentEntry> entries;
	for (const wchar_t* pCursor = pRawBlock; *pCursor != L'\0'; )
	{
		std::wstring_view entry(pCursor);
		pCursor += entry.size() + 1;
		// Per-drive working-directory entries begin with '=' (e.g. "=C:=..."), so search from index 1.
		size_t uiEquals = entry.size() > 1 ? entry.find(L'=', 1) : std::wstring_view::npos;
		if (uiEquals == std::wstring_view::npos)
		{
			continue;
		}
		std::wstring key(entry.substr(0, uiEquals));
		std::wstring lowerKey = ToLowerInvariant(key);
		if (!lowerRemovedPrefix.empty() && lowerKey.starts_with(lowerRemovedPrefix))
		{
			continue;
		}
		std::wstring value(entry.substr(uiEquals + 1));
		entries.insert_or_assign(lowerKey, EnvironmentEntry {.key = std::move(key), .lowerKey = lowerKey, .value = std::move(value)});
	}

	for (const std::pair<std::wstring, std::optional<std::wstring>>& rOverride : rOverrides)
	{
		std::wstring lowerKey = ToLowerInvariant(rOverride.first);
		if (rOverride.second.has_value())
		{
			entries.insert_or_assign(lowerKey, EnvironmentEntry {.key = rOverride.first, .lowerKey = lowerKey, .value = *rOverride.second});
		}
		else
		{
			entries.erase(lowerKey);
		}
	}

	std::vector<EnvironmentEntry> sortedEntries;
	sortedEntries.reserve(entries.size());
	for ([[maybe_unused]] auto& [rLowerKey, rEntry] : entries)
	{
		sortedEntries.push_back(std::move(rEntry));
	}
	std::ranges::sort(sortedEntries, [](const EnvironmentEntry& rLeft, const EnvironmentEntry& rRight)
	{
		return rLeft.lowerKey < rRight.lowerKey;
	});

	if (sortedEntries.empty())
	{
		return std::vector<wchar_t>(2, L'\0');
	}
	int64_t iBlockLength = 1;
	for (const EnvironmentEntry& rEntry : sortedEntries)
	{
		iBlockLength += std::ssize(rEntry.key) + 1 + std::ssize(rEntry.value) + 1;
	}
	std::vector<wchar_t> block;
	block.reserve(static_cast<size_t>(iBlockLength));
	for (const EnvironmentEntry& rEntry : sortedEntries)
	{
		block.append_range(rEntry.key);
		block.push_back(L'=');
		block.append_range(rEntry.value);
		block.push_back(L'\0');
	}
	block.push_back(L'\0');
	return block;
}

static void CALLBACK TerminateJobAtDeadline([[maybe_unused]] PTP_CALLBACK_INSTANCE pInstance, void* pJob, [[maybe_unused]] PTP_TIMER pTimer)
{
	::TerminateJobObject(pJob, ERROR_TIMEOUT);
}

std::optional<ProcessResult> RunProcess(const std::filesystem::path* pExecutable, const std::vector<std::wstring>& rArguments, const RunProcessOptions& rOptions)
{
	bool bKillOnJobClose = (rOptions.uiFlags & kuiRunProcessKillOnJobClose) != 0 || rOptions.optionalDeadlineUtcTicks;
	bool bMergeStandardError = (rOptions.uiFlags & kuiRunProcessMergeStandardError) != 0;
	bool bNoWindow = (rOptions.uiFlags & kuiRunProcessNoWindow) != 0;
	bool bLowPriority = (rOptions.uiFlags & kuiRunProcessLowPriority) != 0;

	Handle handleJob;
	if (bKillOnJobClose)
	{
		handleJob.Reset(::CreateJobObjectW(nullptr, nullptr));
		if (!handleJob.IsValid())
		{
			ReportProcessFailure(rOptions, "create process job");
			return std::nullopt;
		}
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION jobInformation {};
		jobInformation.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		if (::SetInformationJobObject(handleJob.Get(), JobObjectExtendedLimitInformation, &jobInformation, sizeof(jobInformation)) == FALSE)
		{
			ReportProcessFailure(rOptions, "configure process job");
			return std::nullopt;
		}
	}

	SECURITY_ATTRIBUTES pipeAttributes
	{
		.nLength = sizeof(SECURITY_ATTRIBUTES),
		.lpSecurityDescriptor = nullptr,
		.bInheritHandle = TRUE,
	};
	HANDLE handleRawRead = INVALID_HANDLE_VALUE;
	HANDLE handleRawWrite = INVALID_HANDLE_VALUE;
	if (::CreatePipe(&handleRawRead, &handleRawWrite, &pipeAttributes, 0) == FALSE)
	{
		ReportProcessFailure(rOptions, "create output pipe");
		return std::nullopt;
	}
	Handle handlePipeRead(handleRawRead);
	Handle handlePipeWrite(handleRawWrite);
	if (::SetHandleInformation(handlePipeRead.Get(), HANDLE_FLAG_INHERIT, 0) == FALSE)
	{
		ReportProcessFailure(rOptions, "configure output pipe");
		return std::nullopt;
	}

	// Whitelist only the child's stdio handles via PROC_THREAD_ATTRIBUTE_HANDLE_LIST so concurrent RunProcess
	// calls across worker threads cannot inherit a peer's pipe write end and stall ReadFile EOF.
	HANDLE pHandlesToInherit[3] {};
	int64_t iHandleCount = 0;
	auto AddUniqueHandle = [&pHandlesToInherit, &iHandleCount](HANDLE handle)
	{
		for (int64_t i = 0; i < iHandleCount; ++i)
		{
			if (pHandlesToInherit[i] == handle)
			{
				return;
			}
		}
		pHandlesToInherit[iHandleCount++] = handle;
	};

	AddUniqueHandle(handlePipeWrite.Get());
	HANDLE handleStandardInput = ::GetStdHandle(STD_INPUT_HANDLE);
	if (CanInheritHandle(handleStandardInput))
	{
		AddUniqueHandle(handleStandardInput);
	}
	else
	{
		handleStandardInput = INVALID_HANDLE_VALUE;
	}
	HANDLE handleStandardError = bMergeStandardError ? handlePipeWrite.Get() : ::GetStdHandle(STD_ERROR_HANDLE);
	if (!bMergeStandardError)
	{
		if (CanInheritHandle(handleStandardError))
		{
			AddUniqueHandle(handleStandardError);
		}
		else
		{
			handleStandardError = INVALID_HANDLE_VALUE;
		}
	}

	SIZE_T uiAttributeListSize = 0;
	::InitializeProcThreadAttributeList(nullptr, 1, 0, &uiAttributeListSize);
	if (uiAttributeListSize == 0)
	{
		ReportProcessFailure(rOptions, "size process attribute list");
		return std::nullopt;
	}
	std::vector<uint8_t> attributeListBuffer(uiAttributeListSize);
	LPPROC_THREAD_ATTRIBUTE_LIST pAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeListBuffer.data());
	if (::InitializeProcThreadAttributeList(pAttributeList, 1, 0, &uiAttributeListSize) == FALSE)
	{
		ReportProcessFailure(rOptions, "initialize process attribute list");
		return std::nullopt;
	}
	// Tears down before attributeListBuffer frees (reverse declaration order) so the list outlives its backing.
	using ScopedAttributeList = std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype([](LPPROC_THREAD_ATTRIBUTE_LIST pList) noexcept
	{
		::DeleteProcThreadAttributeList(pList);
	})>;
	ScopedAttributeList pAttributeListGuard(pAttributeList);
	if (::UpdateProcThreadAttribute(pAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, pHandlesToInherit, static_cast<SIZE_T>(iHandleCount) * sizeof(HANDLE), nullptr, nullptr) == FALSE)
	{
		ReportProcessFailure(rOptions, "configure process handle list");
		return std::nullopt;
	}

	std::optional<std::vector<wchar_t>> optionalEnvironmentBlock;
	if (!rOptions.removedEnvironmentPrefix.empty() || !rOptions.environmentOverrides.empty())
	{
		optionalEnvironmentBlock = BuildMergedEnvironmentBlock(rOptions.removedEnvironmentPrefix, rOptions.environmentOverrides);
		if (!optionalEnvironmentBlock)
		{
			ReportProcessFailure(rOptions, "build process environment");
			return std::nullopt;
		}
	}

	STARTUPINFOEXW extendedStartupInfo {};
	extendedStartupInfo.StartupInfo.cb = sizeof(STARTUPINFOEXW);
	extendedStartupInfo.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	extendedStartupInfo.StartupInfo.hStdInput = handleStandardInput;
	extendedStartupInfo.StartupInfo.hStdOutput = handlePipeWrite.Get();
	extendedStartupInfo.StartupInfo.hStdError = handleStandardError;
	extendedStartupInfo.lpAttributeList = pAttributeList;
	PROCESS_INFORMATION processInformation {};
	std::wstring commandLine = BuildCommandLine(rArguments);
	DWORD uiCreationFlags = EXTENDED_STARTUPINFO_PRESENT | (bNoWindow ? CREATE_NO_WINDOW : 0) | (bKillOnJobClose ? CREATE_SUSPENDED : 0) | (bLowPriority ? BELOW_NORMAL_PRIORITY_CLASS : 0) | (optionalEnvironmentBlock ? CREATE_UNICODE_ENVIRONMENT : 0);
	if (::CreateProcessW(pExecutable != nullptr ? pExecutable->c_str() : nullptr, commandLine.data(), nullptr, nullptr, TRUE, uiCreationFlags, optionalEnvironmentBlock ? optionalEnvironmentBlock->data() : nullptr, nullptr, &extendedStartupInfo.StartupInfo, &processInformation) == FALSE)
	{
		ReportProcessFailure(rOptions, "launch process");
		return std::nullopt;
	}
	Handle handleProcess(processInformation.hProcess);
	Handle handleThread(processInformation.hThread);
	// The deleter waits for a running callback, which uses handleJob.
	using ScopedDeadlineTimer = std::unique_ptr<TP_TIMER, decltype([](PTP_TIMER pTimer) noexcept
	{
		::SetThreadpoolTimer(pTimer, nullptr, 0, 0);
		::WaitForThreadpoolTimerCallbacks(pTimer, TRUE);
		::CloseThreadpoolTimer(pTimer);
	})>;
	ScopedDeadlineTimer pDeadlineTimer;
	if (bKillOnJobClose)
	{
		if (::AssignProcessToJobObject(handleJob.Get(), handleProcess.Get()) == FALSE)
		{
			ReportProcessFailure(rOptions, "assign process to job");
			::TerminateProcess(handleProcess.Get(), ERROR_PROCESS_ABORTED);
			return std::nullopt;
		}
		// Terminating a job ends only the processes already in it, so the timer starts after the assignment.
		if (rOptions.optionalDeadlineUtcTicks)
		{
			pDeadlineTimer.reset(::CreateThreadpoolTimer(TerminateJobAtDeadline, handleJob.Get(), nullptr));
			if (pDeadlineTimer == nullptr)
			{
				ReportProcessFailure(rOptions, "create process deadline timer");
				::TerminateProcess(handleProcess.Get(), ERROR_PROCESS_ABORTED);
				return std::nullopt;
			}
			// A positive due time is absolute, so time the computer sleeps counts.
			uint64_t uiDeadlineTicks = static_cast<uint64_t>(*rOptions.optionalDeadlineUtcTicks);
			FILETIME dueTime
			{
				.dwLowDateTime = static_cast<DWORD>(uiDeadlineTicks),
				.dwHighDateTime = static_cast<DWORD>(uiDeadlineTicks >> 32),
			};
			::SetThreadpoolTimer(pDeadlineTimer.get(), &dueTime, 0, 0);
		}
		if (::ResumeThread(handleThread.Get()) == static_cast<DWORD>(-1))
		{
			ReportProcessFailure(rOptions, "start process");
			::TerminateProcess(handleProcess.Get(), ERROR_PROCESS_ABORTED);
			return std::nullopt;
		}
	}
	handleThread.Reset();
	handlePipeWrite.Reset();

	ProcessResult result;
	char pBuffer[65'536] {};
	DWORD uiRead = 0;
	// A zero-byte write by the child completes ReadFile with TRUE/0; only a broken pipe is EOF.
	while (::ReadFile(handlePipeRead.Get(), pBuffer, sizeof(pBuffer), &uiRead, nullptr) != FALSE)
	{
		int64_t iRead = uiRead;
		if (iRead == 0)
		{
			continue;
		}
		if (rOptions.OutputSink)
		{
			rOptions.OutputSink(std::span<const char>(pBuffer, static_cast<size_t>(iRead)));
		}
		else
		{
			result.output.append(pBuffer, static_cast<size_t>(iRead));
		}
	}
	int64_t iReadError = ::GetLastError();
	if (iReadError != ERROR_BROKEN_PIPE)
	{
		ReportProcessFailure(rOptions, "read process output");
		handlePipeRead.Reset();
		::WaitForSingleObject(handleProcess.Get(), INFINITE);
		return std::nullopt;
	}
	if (::WaitForSingleObject(handleProcess.Get(), INFINITE) != WAIT_OBJECT_0)
	{
		ReportProcessFailure(rOptions, "wait for process");
		return std::nullopt;
	}
	if (::GetExitCodeProcess(handleProcess.Get(), &result.uiExitCode) == FALSE)
	{
		ReportProcessFailure(rOptions, "read process exit code");
		return std::nullopt;
	}
	return result;
}

std::optional<ProcessResult> RunGitWithOptions(const std::vector<std::wstring>& rArguments, const RunProcessOptions& rOptions)
{
	std::vector<std::wstring> arguments;
	arguments.reserve(rArguments.size() + 1);
	arguments.emplace_back(L"git.exe");
	arguments.append_range(rArguments);
	return RunProcess(nullptr, arguments, rOptions);
}

std::optional<std::string> RunGit(const std::vector<std::wstring>& rArguments)
{
	RunProcessOptions options;
	options.uiFlags = kuiRunProcessNoWindow;
	std::optional<ProcessResult> optionalResult = RunGitWithOptions(rArguments, options);
	if (!optionalResult)
	{
		return std::nullopt;
	}
	int64_t iExitCode = optionalResult->uiExitCode;
	if (iExitCode != 0)
	{
		return std::nullopt;
	}
	return std::move(optionalResult->output);
}

void SetToolName(std::string_view name)
{
	sToolName = name;
}

std::optional<std::string> GenerateToken()
{
	unsigned char pBytes[16] {};
	if (::BCryptGenRandom(nullptr, pBytes, static_cast<ULONG>(sizeof(pBytes)), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
	{
		return std::nullopt;
	}
	pBytes[6] = static_cast<unsigned char>((pBytes[6] & 0x0f) | 0x40);
	pBytes[8] = static_cast<unsigned char>((pBytes[8] & 0x3f) | 0x80);
	char pToken[37] {};
	std::snprintf(pToken, sizeof(pToken), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", pBytes[0], pBytes[1], pBytes[2], pBytes[3], pBytes[4], pBytes[5], pBytes[6], pBytes[7], pBytes[8], pBytes[9], pBytes[10], pBytes[11], pBytes[12], pBytes[13], pBytes[14], pBytes[15]);
	return pToken;
}

int64_t PrintOwnerToken()
{
	std::optional<std::string> optionalToken = GenerateToken();
	if (!optionalToken)
	{
		Fail("token generation failed");
		return kiExitFailure;
	}
	std::cout << *optionalToken << '\n';
	return kiExitOk;
}

void Fail(std::string_view message)
{
	std::cerr << sToolName << ": " << message << '\n';
}

void FailWindows(std::string_view operation)
{
	Fail(std::string(operation) + " failed (Windows error " + std::to_string(::GetLastError()) + ")");
}

std::string WideToUtf8(std::wstring_view value)
{
	if (value.empty())
	{
		return {};
	}

	int64_t iLength = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
	if (iLength <= 0)
	{
		return {};
	}

	std::string result(static_cast<size_t>(iLength), '\0');
	if (::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), static_cast<int>(iLength), nullptr, nullptr) != iLength)
	{
		return {};
	}
	return result;
}

std::wstring Utf8ToWide(std::string_view value)
{
	if (value.empty())
	{
		return {};
	}

	int64_t iLength = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
	if (iLength <= 0)
	{
		return {};
	}

	std::wstring result(static_cast<size_t>(iLength), L'\0');
	if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), static_cast<int>(iLength)) != iLength)
	{
		return {};
	}
	return result;
}

std::wstring QuoteCommandLineArgument(std::wstring_view argument)
{
	if (argument.empty())
	{
		return L"\"\"";
	}
	if (argument.find_first_of(L" \t\n\v\"") == std::wstring_view::npos)
	{
		return std::wstring(argument);
	}

	std::wstring result = L"\"";
	int64_t iBackslashes = 0;
	for (wchar_t cCharacter : argument)
	{
		if (cCharacter == L'\\')
		{
			++iBackslashes;
			continue;
		}

		if (cCharacter == L'\"')
		{
			result.append(static_cast<size_t>(iBackslashes * 2 + 1), L'\\');
			result.push_back(cCharacter);
			iBackslashes = 0;
			continue;
		}

		result.append(static_cast<size_t>(iBackslashes), L'\\');
		iBackslashes = 0;
		result.push_back(cCharacter);
	}
	result.append(static_cast<size_t>(iBackslashes * 2), L'\\');
	result.push_back(L'\"');
	return result;
}

std::wstring BuildCommandLine(const std::vector<std::wstring>& rArguments)
{
	std::wstring commandLine;
	for (const std::wstring& rArgument : rArguments)
	{
		if (!commandLine.empty())
		{
			commandLine.push_back(L' ');
		}
		commandLine += QuoteCommandLineArgument(rArgument);
	}
	return commandLine;
}

std::optional<std::wstring> GetEnvironmentValue(const wchar_t* pName)
{
	int64_t iRequired = ::GetEnvironmentVariableW(pName, nullptr, 0);
	if (iRequired == 0)
	{
		return std::nullopt;
	}
	std::wstring value(static_cast<size_t>(iRequired), L'\0');
	int64_t iWritten = ::GetEnvironmentVariableW(pName, value.data(), static_cast<DWORD>(iRequired));
	if (iWritten == 0 || iWritten >= iRequired)
	{
		return std::nullopt;
	}
	value.resize(static_cast<size_t>(iWritten));
	return value;
}

std::filesystem::path GetLocalApplicationDataPath()
{
	return std::filesystem::path(GetEnvironmentValue(L"LOCALAPPDATA").value_or(std::wstring()));
}

std::filesystem::path ExtendedLengthPath(std::filesystem::path path)
{
	// Coordination and queue-store files nest hashed directories under LOCALAPPDATA and, in deep CI/test
	// trees, can exceed MAX_PATH. std::filesystem forwards the path to Win32 unchanged, exactly like the raw
	// Win32 file APIs (CreateFileW/MoveFileExW/DeleteFileW) and ifstream — prefix absolute drive paths for all.
	// The raw prefix disables Win32 path normalization, so collapse redundant separators and dot components
	// first; an empty component under \\?\ fails with ERROR_INVALID_NAME.
	path.make_preferred();
	const std::wstring& rNative = path.native();
	if (rNative.size() < 2 || rNative.front() == L'\\' || !path.is_absolute())
	{
		return path;
	}
	return std::filesystem::path(LR"(\\?\)" + path.lexically_normal().native());
}

std::wstring ToLowerInvariant(std::wstring value)
{
	if (!value.empty())
	{
		int64_t iResult = ::LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, value.data(), static_cast<int>(value.size()), value.data(), static_cast<int>(value.size()), nullptr, nullptr, 0);
		if (iResult == 0)
		{
			return {};
		}
	}
	return value;
}

bool EndsWithCaseInsensitive(std::wstring_view value, std::wstring_view suffix)
{
	if (value.size() < suffix.size())
	{
		return false;
	}
	std::wstring valueEnd(value.substr(value.size() - suffix.size()));
	return ToLowerInvariant(std::move(valueEnd)) == ToLowerInvariant(std::wstring(suffix));
}

FileIoResult ReadBinaryFile(const std::filesystem::path& rPath, std::string& rBytes)
{
	std::filesystem::path extendedPath = ExtendedLengthPath(rPath);
	Handle handleFile(::CreateFileW(extendedPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
	if (!handleFile.IsValid())
	{
		return FileIoResult {.eErrorPhase = FileIoErrorPhase::kOpen, .uiWindowsError = ::GetLastError()};
	}

	rBytes.clear();
	char pBuffer[65'536] {};
	while (true)
	{
		DWORD uiRead = 0;
		if (::ReadFile(handleFile.Get(), pBuffer, static_cast<DWORD>(sizeof(pBuffer)), &uiRead, nullptr) == FALSE)
		{
			return FileIoResult {.eErrorPhase = FileIoErrorPhase::kIo, .uiWindowsError = ::GetLastError()};
		}
		if (uiRead == 0)
		{
			break;
		}
		rBytes.append(pBuffer, uiRead);
	}
	return FileIoResult {};
}

FileIoResult WriteBinaryFile(const std::filesystem::path& rPath, std::string_view bytes)
{
	std::filesystem::path parentPath = rPath.parent_path();
	if (!parentPath.empty())
	{
		std::error_code errorCode;
		std::filesystem::create_directories(ExtendedLengthPath(parentPath), errorCode);
		if (errorCode)
		{
			return FileIoResult {.eErrorPhase = FileIoErrorPhase::kCreateParentDirectory, .uiWindowsError = static_cast<DWORD>(errorCode.value())};
		}
	}

	std::filesystem::path extendedPath = ExtendedLengthPath(rPath);
	Handle handleFile(::CreateFileW(extendedPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
	if (!handleFile.IsValid())
	{
		return FileIoResult {.eErrorPhase = FileIoErrorPhase::kOpen, .uiWindowsError = ::GetLastError()};
	}

	int64_t iTotalWritten = 0;
	int64_t iByteCount = std::ssize(bytes);
	while (iTotalWritten < iByteCount)
	{
		int64_t iRemaining = iByteCount - iTotalWritten;
		DWORD uiChunkSize = static_cast<DWORD>((std::min)(iRemaining, static_cast<int64_t>((std::numeric_limits<DWORD>::max)())));
		DWORD uiWritten = 0;
		if (::WriteFile(handleFile.Get(), bytes.data() + iTotalWritten, uiChunkSize, &uiWritten, nullptr) == FALSE || uiWritten == 0)
		{
			return FileIoResult {.eErrorPhase = FileIoErrorPhase::kIo, .uiWindowsError = ::GetLastError()};
		}
		iTotalWritten += uiWritten;
	}
	return FileIoResult {};
}

std::string TrimLineEndings(std::string value)
{
	while (!value.empty() && (value.back() == '\r' || value.back() == '\n'))
	{
		value.pop_back();
	}
	return value;
}

} // namespace toolcli
