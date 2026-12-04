#pragma once

#include "ToolCliCommon.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace toolcli
{

enum class FixtureOperationResult
{
	kOk,
	kFailed,
	kInfrastructureError,
};

class GitTestFixture
{
public:
	GitTestFixture(std::filesystem::path scratchRoot, int64_t iWorkerIndex);
	~GitTestFixture();

	GitTestFixture(const GitTestFixture&) = delete;
	GitTestFixture& operator=(const GitTestFixture&) = delete;
	GitTestFixture(GitTestFixture&&) = delete;
	GitTestFixture& operator=(GitTestFixture&&) = delete;

	bool EnsureInitialized(std::string& rError);
	FixtureOperationResult Reset(std::string& rError);
	bool Cleanup(std::string& rError);
	FixtureOperationResult VerifyIdentity(std::string& rError) const;
	std::optional<ProcessResult> RunGit(const std::vector<std::wstring>& rArguments) const;

	static RunProcessOptions BuildGitRunOptions();
	static std::wstring StripExtendedPrefix(std::wstring value);
	static bool RemoveDirectoryTree(const std::filesystem::path& rDirectory, std::string& rError);

	struct SeedGitFile
	{
		std::filesystem::path relativePath;
		std::string bytes;
		bool bReadOnly = false;
	};

	[[nodiscard]] const std::vector<SeedGitFile>& GetSeedGitFiles() const;

	std::filesystem::path mWorkerRoot;
	std::filesystem::path mRepositoryPath;
	std::string mSeedCommit;
	int64_t miWorkerIndex = 0;

private:
	static constexpr uint32_t kuiStateOwnsWorkerRoot = 1ui32 << 0;

	std::filesystem::path mScratchRoot;
	std::vector<std::filesystem::path> mSeedGitDirectories;
	std::vector<SeedGitFile> mSeedGitFiles;
	uint32_t muiStateFlags = 0;
};

} // namespace toolcli
