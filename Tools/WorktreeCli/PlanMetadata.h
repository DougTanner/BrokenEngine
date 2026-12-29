#pragma once

#include "ToolCliCommon.h"

#include <unordered_map>

namespace toolcli
{

inline constexpr std::string_view kMarkerPrefix = "<!-- broken-engine-plan/v3 ";
inline constexpr std::string_view kMarkerSuffix = " -->";
// Private project repositories' Plans are keyed by their session path under Projects/<Name>/.
inline constexpr std::wstring_view kProjectsPrefix = L"Projects/";

struct Plan
{
	std::wstring path;
	std::filesystem::path diskPath;
	std::string createdUtc;
	std::string agentCli;
	std::vector<std::wstring> dependencies;
	int64_t iTier = 0;
	int64_t iPriority = 0;
	// The Plan whose written number MarkCycles raised iPriority to.  claim-next copies a raised iPriority without it, so
	// an empty value does not prove that iPriority is this Plan's own written number.
	std::wstring priorityFrom;
	bool bValid = false;
	std::string diagnostic;
};

bool IsValidAgentCli(std::string_view value);
bool IsValidPrivateProjectName(std::wstring_view name);
bool Utf8PathLess(std::wstring_view left, std::wstring_view right);
bool ParseCanonicalUtcTimestamp(std::string_view value, int64_t& rTicks);
bool NormalizePlanPath(std::wstring_view value, std::wstring& rPath);
bool BuildPlans(const std::filesystem::path& rRepository, std::wstring_view prefix, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics);
bool BuildPlansAtCommit(const std::filesystem::path& rRepository, std::wstring_view commit, std::wstring_view prefix, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics);
std::optional<std::wstring_view> FindNonCanonicalProjectName(std::wstring_view path, std::span<const std::wstring> knownProjects);
void RejectNonCanonicalProjectDependencies(std::unordered_map<std::wstring, Plan>& rPlans, std::span<const std::wstring> knownProjects, nlohmann::json& rDiagnostics);
bool IsBlockedByDependencies(const Plan& rPlan, const std::unordered_map<std::wstring, Plan>& rPlans);
std::vector<std::wstring> GetSortedPlanPaths(const std::unordered_map<std::wstring, Plan>& rPlans);
void MarkCycles(std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics);

} // namespace toolcli
