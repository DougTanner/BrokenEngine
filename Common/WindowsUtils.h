#pragma once

namespace common
{

struct HandleDeleter
{
	void operator()(HANDLE handle) const noexcept
	{
		CloseHandle(handle);
	}
};

using ScopedHandle = std::unique_ptr<void, HandleDeleter>;

std::string LastErrorString();

std::string HresultToString(HRESULT hresult);

// Converts the file time to the user's local timezone and formats it as yyyy-MM-dd and h:mm tt.
std::tuple<std::string, std::string> FileTimeString(const std::filesystem::file_time_type& rFileTime);

struct ExecutableResult
{
	std::string output;
	int64_t iExitCode = 0;
};

// CreateProcessW writes into rCommandLine, so it cannot be const. The result is empty when the child
// process could not be started.
std::optional<ExecutableResult> RunExecutable(const std::filesystem::path& rExecutableFile, std::wstring& rCommandLine, const std::filesystem::path& rWorkingDirectory = {});

// Gaea.Swarm.exe requires real console handles, so the child runs synchronously with
// CREATE_NEW_CONSOLE; output is not captured and `output` remains empty. CreateProcessW mutates
// rCommandLine, so it must stay mutable.
ExecutableResult RunExecutableInNewConsole(const std::filesystem::path& rExecutableFile, std::wstring& rCommandLine);

// Falls back to 1 when std::thread::hardware_concurrency() reports 0.
int64_t LogicalCoreCount();

// Counts RelationProcessorCore entries, grows the query buffer on ERROR_INSUFFICIENT_BUFFER, and falls
// back to LogicalCoreCount() when the API fails or finds no cores.
int64_t HardwareCoreCount();

} // namespace common
