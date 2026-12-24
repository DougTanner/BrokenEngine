#include "BuildCommand.h"
#include "LandingLockCommands.h"
#include "PlanScheduler.h"
#include "SelfTestRunner.h"
#include "ToolCliCommon.h"

#include <iostream>
#include <string_view>

namespace toolcli
{

static void PrintUsage(std::ostream& rOutput)
{
	rOutput << "Usage: WorktreeCli.exe lock <token|claim|status|refresh|recover|release> ...\n";
	rOutput << "       WorktreeCli.exe plan validate --repo COMMON-DIR --worktree CHECKOUT [--plan [Projects/<Name>/]Documents/Plans/...md] [--lint-only]\n";
	rOutput << "       WorktreeCli.exe plan list --repo COMMON-DIR --worktree CHECKOUT\n";
	rOutput << "       WorktreeCli.exe plan claim-next --repo COMMON-DIR --primary-worktree PRIMARY --worktree SESSION --branch TARGET --owner TOKEN --session TOKEN [--plan [Projects/<Name>/]Documents/Plans/...md [--allow-agent-cli-mismatch] [--user-authorized-takeover] | [--tier 1|2|3] [--among [Projects/<Name>/]Documents/Plans/...md]...]\n";
	rOutput << "       WorktreeCli.exe plan claim-status --repo COMMON-DIR --worktree SESSION --owner TOKEN --session TOKEN [--plan [Projects/<Name>/]Documents/Plans/...md]\n";
	rOutput << "       WorktreeCli.exe plan unclaim --repo COMMON-DIR --worktree SESSION --owner TOKEN --session TOKEN\n";
	rOutput << "       WorktreeCli.exe plan complete --repo COMMON-DIR --worktree SESSION --owner TOKEN --session TOKEN\n";
	rOutput << "       WorktreeCli.exe plan reject --repo COMMON-DIR --worktree SESSION --owner TOKEN --session TOKEN --user-authorized-rejection\n";
	rOutput << "       WorktreeCli.exe build [--files <cpp...> --] <project-or-solution> <MSBuild args...>\n";
	rOutput << "       WorktreeCli.exe self-test [--filter SUBSTRING] [--workers COUNT] [--scratch-root DIR]\n";
	rOutput << "       WorktreeCli.exe --help\n";
}

} // namespace toolcli

int wmain(int iArgumentCount, wchar_t* pArgumentValues[])
{
	toolcli::SetToolName("WorktreeCli");
	if (iArgumentCount < 2)
	{
		toolcli::Fail("a command is required");
		return toolcli::kiExitFailure;
	}

	std::wstring_view mode = pArgumentValues[1];
	if (mode == L"--help")
	{
		if (iArgumentCount != 2)
		{
			toolcli::Fail("--help accepts no arguments");
			return toolcli::kiExitFailure;
		}
		toolcli::PrintUsage(std::cout);
		return toolcli::kiExitOk;
	}
	if (mode == L"lock")
	{
		if (iArgumentCount == 3 && toolcli::ToLowerInvariant(pArgumentValues[2]) == L"token")
		{
			return static_cast<int>(toolcli::PrintOwnerToken());
		}
		return static_cast<int>(toolcli::RunLandingLockCommand(std::span<const wchar_t* const>(pArgumentValues, static_cast<size_t>(iArgumentCount))));
	}
	if (mode == L"plan")
	{
		return static_cast<int>(toolcli::RunPlanSchedulerCommand(std::span<wchar_t* const>(pArgumentValues, static_cast<size_t>(iArgumentCount))));
	}
	if (mode == L"build")
	{
		return static_cast<int>(toolcli::RunBuildCommand(iArgumentCount, pArgumentValues));
	}
	if (mode == L"self-test")
	{
		return static_cast<int>(toolcli::RunSelfTestCommand(std::span<const wchar_t* const>(pArgumentValues, static_cast<size_t>(iArgumentCount))));
	}
	toolcli::Fail("unknown command");
	return toolcli::kiExitFailure;
}
