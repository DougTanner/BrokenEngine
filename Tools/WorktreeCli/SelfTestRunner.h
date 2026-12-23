#pragma once

#include "ToolCliCommon.h"

namespace toolcli
{

class GitTestFixture;

enum class SelfTestCaseOutcome
{
	kPassed,
	kFailed,
	kInfrastructureError,
};

std::string TrimWhitespace(std::string value);
SelfTestCaseOutcome TestGitRoutingEnvironmentStrippingAndIdentity(GitTestFixture* pFixture, bool bWorkerBackgroundActive, std::string& rFailureMessage);
SelfTestCaseOutcome TestGitFixtureMutateState(GitTestFixture* pFixture, bool bWorkerBackgroundActive, std::string& rFailureMessage);
SelfTestCaseOutcome TestGitFixtureVerifyResetState(GitTestFixture* pFixture, bool bWorkerBackgroundActive, std::string& rFailureMessage);
int64_t RunSelfTestCommand(std::span<const wchar_t* const> argumentValues);

} // namespace toolcli
