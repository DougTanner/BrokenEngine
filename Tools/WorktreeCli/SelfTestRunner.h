#pragma once

#include "ToolCliCommon.h"

#include <mutex>

namespace toolcli
{

class GitTestFixture;

enum class SelfTestCaseOutcome
{
	kPassed,
	kFailed,
	kInfrastructureError,
};

struct SelfTestDirectoryIdentity
{
	DWORD uiVolumeSerial = 0;
	DWORD uiFileIndexHigh = 0;
	DWORD uiFileIndexLow = 0;
};

struct SelfTestResetProbeState
{
	std::mutex mutex;
	bool bRecorded = false;
	int64_t iWorkerIndex = -1;
	SelfTestDirectoryIdentity gitDirectoryIdentity {};
};

std::string TrimWhitespace(std::string value);
SelfTestCaseOutcome TestGitRoutingEnvironmentStrippingAndIdentity(GitTestFixture* pFixture, bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage);
SelfTestCaseOutcome TestGitFixtureMutateState(GitTestFixture* pFixture, bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage);
SelfTestCaseOutcome TestGitFixtureVerifyResetState(GitTestFixture* pFixture, bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage);
int64_t RunSelfTestCommand(std::span<const wchar_t* const> argumentValues);

} // namespace toolcli
