#include "PlanMetadata.h"

#include "CoordinationStore.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <ranges>
#include <unordered_map>

namespace toolcli
{

bool IsValidAgentCli(std::string_view value)
{
	return value == "claude" || value == "codex" || value == "agy";
}

bool IsValidPrivateProjectName(std::wstring_view name)
{
	if (name.empty())
	{
		return false;
	}
	if (name == L"." || name == L"..")
	{
		return false;
	}
	return std::ranges::all_of(name, [](wchar_t cValue)
	{
		return (cValue >= L'A' && cValue <= L'Z') || (cValue >= L'a' && cValue <= L'z') || (cValue >= L'0' && cValue <= L'9') || cValue == L'.' || cValue == L'_' || cValue == L'-';
	});
}

bool Utf8PathLess(std::wstring_view left, std::wstring_view right)
{
	return WideToUtf8(left) < WideToUtf8(right);
}

bool ParseCanonicalUtcTimestamp(std::string_view value, int64_t& rTicks)
{
	return coordination::ParseUtcTimestamp(std::string(value), rTicks) && coordination::FormatUtcTimestamp(static_cast<uint64_t>(rTicks)) == value;
}

static bool IsPrivateProjectPlanPath(std::wstring_view path)
{
	return path.starts_with(kProjectsPrefix);
}

bool NormalizePlanPath(std::wstring_view value, std::wstring& rPath)
{
	if (value.contains(L'\\'))
	{
		return false;
	}
	if (value.contains(L"//"))
	{
		return false;
	}
	std::filesystem::path path(value);
	std::wstring_view rootRelative = value;
	if (value.starts_with(kProjectsPrefix))
	{
		std::wstring_view remainder = value.substr(kProjectsPrefix.size());
		int64_t iSlash = static_cast<int64_t>(remainder.find(L'/'));
		if (iSlash <= 0)
		{
			return false;
		}
		std::wstring_view projectName = remainder.substr(0, static_cast<size_t>(iSlash));
		if (!IsValidPrivateProjectName(projectName))
		{
			return false;
		}
		if (projectName.back() == L'.')
		{
			return false;
		}
		rootRelative = remainder.substr(static_cast<size_t>(iSlash + 1));
	}
	if (!rootRelative.starts_with(L"Documents/Plans/"))
	{
		return false;
	}
	if (!value.ends_with(L".md"))
	{
		return false;
	}
	if (std::ranges::any_of(path, [](const std::filesystem::path& rPart)
	{
		return rPart == L"." || rPart == L"..";
	}))
	{
		return false;
	}
	if (path.generic_wstring() != value)
	{
		return false;
	}
	rPath = value;
	return true;
}

static bool ParsePlanBytes(Plan& rPlan, std::string_view bytes)
{
	if (bytes.starts_with("\xEF\xBB\xBF"))
	{
		rPlan.diagnostic = "manual";
		return true;
	}
	if (!bytes.starts_with(kMarkerPrefix))
	{
		// Classifying rather than failing keeps the stale-baseline erase and dependency blocking working; the
		// reporting sites, not this classification, make a marker-less plan document loud.
		rPlan.diagnostic = "manual";
		return true;
	}
	int64_t iLineEnd = static_cast<int64_t>(bytes.find('\n'));
	int64_t iMarkerEnd = iLineEnd == -1 ? std::ssize(bytes) : iLineEnd;
	if (bytes[static_cast<size_t>(iMarkerEnd - 1)] == '\r')
	{
		--iMarkerEnd;
	}
	std::string_view marker(bytes.data(), static_cast<size_t>(iMarkerEnd));
	if (!marker.ends_with(kMarkerSuffix))
	{
		rPlan.diagnostic = "malformed plan metadata marker";
		return false;
	}
	try
	{
		int64_t iJsonBegin = std::ssize(kMarkerPrefix);
		int64_t iJsonLength = std::ssize(marker) - iJsonBegin - std::ssize(kMarkerSuffix);
		nlohmann::json metadata = nlohmann::json::parse(std::string(marker.substr(static_cast<size_t>(iJsonBegin), static_cast<size_t>(iJsonLength))));
		bool bHasAgentCli = metadata.is_object() && metadata.contains("agentCli");
		if (bHasAgentCli && metadata["agentCli"].is_string())
		{
			std::string agentCli = metadata["agentCli"].get<std::string>();
			if (IsValidAgentCli(agentCli))
			{
				rPlan.agentCli = std::move(agentCli);
			}
		}
		bool bHasPriority = metadata.is_object() && metadata.contains("priority");
		int64_t iKeyCount = 3 + (bHasAgentCli ? 1 : 0) + (bHasPriority ? 1 : 0);
		if (!metadata.is_object() || std::cmp_not_equal(metadata.size(), iKeyCount) || !metadata.contains("createdUtc") || !metadata["createdUtc"].is_string() || !metadata.contains("dependsOn") || !metadata["dependsOn"].is_array() || !metadata.contains("tier"))
		{
			rPlan.diagnostic = "metadata requires createdUtc, dependsOn, tier, and optional priority and agentCli";
			return false;
		}
		std::optional<int64_t> optionalTier = coordination::JsonInt64(metadata["tier"]);
		if (!optionalTier || *optionalTier < 1 || *optionalTier > 3)
		{
			rPlan.diagnostic = "tier must be the integer 1, 2, or 3";
			return false;
		}
		rPlan.iTier = *optionalTier;
		if (bHasPriority)
		{
			std::optional<int64_t> optionalPriority = coordination::JsonInt64(metadata["priority"]);
			if (!optionalPriority || *optionalPriority < 0)
			{
				rPlan.diagnostic = "priority must be an integer of 0 or more";
				return false;
			}
			rPlan.iPriority = *optionalPriority;
		}
		int64_t iTicks = 0;
		if (!ParseCanonicalUtcTimestamp(metadata["createdUtc"].get<std::string>(), iTicks))
		{
			rPlan.diagnostic = "createdUtc is invalid";
			return false;
		}
		rPlan.createdUtc = metadata["createdUtc"].get<std::string>();
		std::vector<std::wstring> dependencies;
		for (const nlohmann::json& rDependency : metadata["dependsOn"])
		{
			std::wstring path;
			if (!rDependency.is_string() || !NormalizePlanPath(Utf8ToWide(rDependency.get<std::string>()), path))
			{
				rPlan.diagnostic = "dependency is not a canonical Documents/Plans or Projects/<Name>/Documents/Plans Markdown path";
				return false;
			}
			dependencies.push_back(std::move(path));
		}
		rPlan.dependencies = std::move(dependencies);
		if (!IsPrivateProjectPlanPath(rPlan.path) && std::ranges::any_of(rPlan.dependencies, IsPrivateProjectPlanPath))
		{
			rPlan.diagnostic = "engine plan cannot depend on a private project plan";
			return false;
		}
		if (!std::is_sorted(rPlan.dependencies.begin(), rPlan.dependencies.end(), Utf8PathLess) || std::adjacent_find(rPlan.dependencies.begin(), rPlan.dependencies.end()) != rPlan.dependencies.end())
		{
			rPlan.diagnostic = "dependencies must be unique ordinal-sorted";
			return false;
		}
		if (bHasAgentCli && rPlan.agentCli.empty())
		{
			rPlan.diagnostic = "agentCli must be claude, codex, or agy";
			return false;
		}
		rPlan.bValid = true;
		return true;
	}
	catch (const nlohmann::json::exception&)
	{
		rPlan.diagnostic = "metadata JSON is invalid";
		return false;
	}
}

// Returns false only when the file is gone.  The read's own error decides that, because another command can delete the
// Plan between a separate existence query and the read.
static bool ParsePlan(Plan& rPlan)
{
	std::string bytes;
	FileIoResult readResult = ReadBinaryFile(rPlan.diskPath, bytes);
	if (readResult.eErrorPhase == FileIoErrorPhase::kOpen && (readResult.uiWindowsError == ERROR_FILE_NOT_FOUND || readResult.uiWindowsError == ERROR_PATH_NOT_FOUND))
	{
		return false;
	}
	if (!readResult.Succeeded())
	{
		rPlan.diagnostic = "could not read plan bytes";
		return true;
	}
	ParsePlanBytes(rPlan, bytes);
	return true;
}

static bool IsDirectoryGuidance(std::wstring_view path)
{
	std::wstring filename = std::filesystem::path(path).filename().wstring();
	return filename == L"AGENTS.md";
}

// Guidance is never executable; keeping it in the Plan map lets MarkCycles exclude any Plan that depends on it.
static void ClassifyDirectoryGuidance(Plan& rPlan)
{
	rPlan.bValid = false;
	rPlan.diagnostic = "manual";
}

// Every plan document carries byte-zero metadata, so a marker-less one is a defect rather than a reference file.
static void ReportInvalidMetadata(const Plan& rPlan, nlohmann::json& rDiagnostics)
{
	std::string message = rPlan.diagnostic == "manual" ? "plan document requires byte-zero broken-engine-plan/v3 metadata" : rPlan.diagnostic;
	rDiagnostics.push_back({{"plan", WideToUtf8(rPlan.path)}, {"code", "invalid-metadata"}, {"message", std::move(message)}});
}

bool BuildPlans(const std::filesystem::path& rRepository, std::wstring_view prefix, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics)
{
	std::optional<std::string> optionalListing = RunGit({L"-C", rRepository.wstring(), L"ls-files", L"-z", L"--", L"Documents/Plans"});
	if (!optionalListing)
	{
		return false;
	}
	int64_t iOffset = 0;
	while (iOffset < std::ssize(*optionalListing))
	{
		int64_t iEnd = static_cast<int64_t>(optionalListing->find('\0', static_cast<size_t>(iOffset)));
		if (iEnd == -1)
		{
			return false;
		}
		std::wstring repositoryPath = Utf8ToWide(std::string_view(optionalListing->data() + iOffset, static_cast<size_t>(iEnd - iOffset)));
		std::wstring path;
		if (!NormalizePlanPath(std::wstring(prefix) + repositoryPath, path))
		{
			iOffset = iEnd + 1;
			continue;
		}
		iOffset = iEnd + 1;
		Plan plan {};
		plan.path = path;
		plan.diskPath = rRepository / repositoryPath;
		if (IsDirectoryGuidance(plan.path))
		{
			std::error_code error;
			if (!std::filesystem::exists(ExtendedLengthPath(plan.diskPath), error) && !error)
			{
				continue;
			}
			ClassifyDirectoryGuidance(plan);
		}
		else
		{
			if (!ParsePlan(plan))
			{
				continue;
			}
			if (!plan.bValid)
			{
				ReportInvalidMetadata(plan, rDiagnostics);
			}
		}
		rPlans.emplace(std::move(path), std::move(plan));
	}
	return true;
}

// Maps the repository path of each file under Documents/Plans to its first line, which holds all the metadata
// ParsePlanBytes reads.  An empty file and one whose blob is missing get no entry.  Fails when Git fails or its output is
// malformed.
static std::optional<std::unordered_map<std::string, std::string>> ReadFirstLinesAtCommit(const std::filesystem::path& rRepository, std::wstring_view commit)
{
	RunProcessOptions options;
	options.uiFlags = kuiRunProcessNoWindow;
	// The empty pattern matches every line, so -m1 prints the first one.
	std::optional<ProcessResult> optionalResult = RunGitWithOptions({L"-C", rRepository.wstring(), L"grep", L"-a", L"-z", L"-m1", L"--no-line-number", L"--no-column", L"--no-color", L"-e", L"", std::wstring(commit), L"--", L"Documents/Plans"}, options);
	// Git exits 1 when no file has a line.
	if (!optionalResult || optionalResult->uiExitCode > 1)
	{
		return std::nullopt;
	}
	const std::string& rOutput = optionalResult->output;
	std::unordered_map<std::string, std::string> firstLines;
	int64_t iOffset = 0;
	while (iOffset < std::ssize(rOutput))
	{
		// Each record is <commit>:<path>, a NUL, the line, and a line feed.  The line itself can hold a NUL.
		int64_t iPath = iOffset + std::ssize(commit) + 1;
		int64_t iPathEnd = static_cast<int64_t>(rOutput.find('\0', static_cast<size_t>(iPath)));
		if (iPathEnd == -1)
		{
			return std::nullopt;
		}
		int64_t iLine = iPathEnd + 1;
		int64_t iLineEnd = static_cast<int64_t>(rOutput.find('\n', static_cast<size_t>(iLine)));
		if (iLineEnd == -1)
		{
			return std::nullopt;
		}
		firstLines.emplace(rOutput.substr(static_cast<size_t>(iPath), static_cast<size_t>(iPathEnd - iPath)), rOutput.substr(static_cast<size_t>(iLine), static_cast<size_t>(iLineEnd - iLine)));
		iOffset = iLineEnd + 1;
	}
	return firstLines;
}

bool BuildPlansAtCommit(const std::filesystem::path& rRepository, std::wstring_view commit, std::wstring_view prefix, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics)
{
	// -z keeps paths unambiguous.  Every path still passes the scheduler's stricter canonical check.
	std::optional<std::string> optionalListing = RunGit({L"-C", rRepository.wstring(), L"ls-tree", L"-rz", L"-l", L"--full-tree", std::wstring(commit), L"--", L"Documents/Plans"});
	if (!optionalListing)
	{
		return false;
	}
	std::optional<std::unordered_map<std::string, std::string>> optionalFirstLines = ReadFirstLinesAtCommit(rRepository, commit);
	if (!optionalFirstLines)
	{
		return false;
	}
	int64_t iOffset = 0;
	while (iOffset < std::ssize(*optionalListing))
	{
		int64_t iEnd = static_cast<int64_t>(optionalListing->find('\0', static_cast<size_t>(iOffset)));
		if (iEnd == -1)
		{
			return false;
		}
		std::string_view entry(optionalListing->data() + iOffset, static_cast<size_t>(iEnd - iOffset));
		iOffset = iEnd + 1;
		int64_t iTab = static_cast<int64_t>(entry.find('\t'));
		if (iTab == -1)
		{
			continue;
		}

		// Both ordinary regular-file modes hold Plan documents.  Symlinks, gitlinks, and trees stay excluded.
		if (!entry.starts_with("100644 blob ") && !entry.starts_with("100755 blob "))
		{
			continue;
		}
		std::wstring repositoryPath = Utf8ToWide(entry.substr(static_cast<size_t>(iTab + 1)));
		std::wstring path;
		if (!NormalizePlanPath(std::wstring(prefix) + repositoryPath, path))
		{
			continue;
		}
		Plan plan {};
		plan.path = path;
		if (IsDirectoryGuidance(plan.path))
		{
			ClassifyDirectoryGuidance(plan);
		}
		else
		{
			auto it = optionalFirstLines->find(std::string(entry.substr(static_cast<size_t>(iTab + 1))));
			bool bHasFirstLine = it != optionalFirstLines->end();
			// Without a first line, only a Plan of size 0 is empty.  Any other could not be read, and reporting it as
			// invalid would let healing delete its live claim.
			if (!bHasFirstLine && !entry.substr(0, static_cast<size_t>(iTab)).ends_with(" 0"))
			{
				return false;
			}
			ParsePlanBytes(plan, bHasFirstLine ? std::string_view(it->second) : std::string_view());
			if (!plan.bValid)
			{
				ReportInvalidMetadata(plan, rDiagnostics);
			}
		}
		rPlans.emplace(std::move(path), std::move(plan));
	}
	return true;
}

std::optional<std::wstring_view> FindNonCanonicalProjectName(std::wstring_view path, std::span<const std::wstring> knownProjects)
{
	if (!path.starts_with(kProjectsPrefix))
	{
		return std::nullopt;
	}
	std::wstring_view remainder = path.substr(kProjectsPrefix.size());
	int64_t iSlash = static_cast<int64_t>(remainder.find(L'/'));
	std::wstring_view projectName = remainder.substr(0, static_cast<size_t>(iSlash));
	std::wstring lowerName = ToLowerInvariant(std::wstring(projectName));
	if (lowerName.empty())
	{
		return std::nullopt;
	}
	for (const std::wstring& rKnown : knownProjects)
	{
		if (rKnown != projectName && ToLowerInvariant(rKnown) == lowerName)
		{
			return std::wstring_view(rKnown);
		}
	}
	return std::nullopt;
}

void RejectNonCanonicalProjectDependencies(std::unordered_map<std::wstring, Plan>& rPlans, std::span<const std::wstring> knownProjects, nlohmann::json& rDiagnostics)
{
	if (knownProjects.empty())
	{
		return;
	}
	for (const std::wstring& rPath : GetSortedPlanPaths(rPlans))
	{
		Plan& rPlan = rPlans.at(rPath);
		if (!rPlan.bValid)
		{
			continue;
		}
		for (const std::wstring& rDependency : rPlan.dependencies)
		{
			std::optional<std::wstring_view> optionalCanonical = FindNonCanonicalProjectName(rDependency, knownProjects);
			if (!optionalCanonical)
			{
				continue;
			}
			rPlan.bValid = false;
			rPlan.diagnostic = "dependency project name must match canonical casing '" + WideToUtf8(*optionalCanonical) + "'";
			rDiagnostics.push_back({{"plan", WideToUtf8(rPath)}, {"code", "invalid-metadata"}, {"message", rPlan.diagnostic}});
			break;
		}
	}
}

bool IsBlockedByDependencies(const Plan& rPlan, const std::unordered_map<std::wstring, Plan>& rPlans)
{
	return std::ranges::any_of(rPlan.dependencies, [&rPlans](std::wstring_view dependency)
	{
		return rPlans.contains(std::wstring(dependency));
	});
}

std::vector<std::wstring> GetSortedPlanPaths(const std::unordered_map<std::wstring, Plan>& rPlans)
{
	std::vector<std::wstring> paths;
	for (const auto& [rPath, rPlan] : rPlans)
	{
		paths.push_back(rPath);
	}
	std::sort(paths.begin(), paths.end());
	return paths;
}

// Marks every Plan in a dependency cycle, and every Plan that depends on an invalid one, invalid.  Then raises each
// Plan that a valid Plan waits on, directly or through others, to the waiting Plan's priority when that is higher.
void MarkCycles(std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics)
{
	std::unordered_map<std::wstring, int64_t> colors;
	std::vector<std::wstring> stack;
	std::vector<std::wstring> finishedPaths;
	std::function<void(std::wstring_view)> Visit = [&](std::wstring_view path)
	{
		std::wstring ownedPath(path);
		colors.insert_or_assign(ownedPath, 1); stack.push_back(ownedPath);
		for (const std::wstring& rDependency : rPlans.at(ownedPath).dependencies)
		{
			auto found = rPlans.find(rDependency);
			if (found == rPlans.end() || !found->second.bValid)
			{
				continue;
			}
			int64_t iDependencyColor = 0;
			{
				auto it = colors.find(rDependency);
				if (it != colors.end())
				{
					iDependencyColor = it->second;
				}
			}
			if (iDependencyColor == 0)
			{
				Visit(rDependency);
			}
			else if (iDependencyColor == 1)
			{
				for (auto it = std::find(stack.begin(), stack.end(), rDependency); it != stack.end(); ++it)
				{
					rPlans.at(*it).bValid = false;
					rPlans.at(*it).diagnostic = "dependency cycle";
					rDiagnostics.push_back({{"plan", WideToUtf8(*it)}, {"code", "dependency-cycle"}, {"message", "plan belongs to a dependency cycle"}});
				}
			}
		}
		stack.pop_back(); colors.insert_or_assign(ownedPath, 2); finishedPaths.push_back(ownedPath);
	};
	std::vector<std::wstring> paths = GetSortedPlanPaths(rPlans);
	for (const std::wstring& rPath : paths)
	{
		const Plan& rPlan = rPlans.at(rPath);
		if (rPlan.bValid && !colors.contains(rPath))
		{
			Visit(rPath);
		}
	}
	bool bChanged = true;
	while (bChanged)
	{
		bChanged = false;
		for (const std::wstring& rPath : paths)
		{
			Plan& rPlan = rPlans.at(rPath);
			if (!rPlan.bValid)
			{
				continue;
			}
			for (const std::wstring& rDependency : rPlan.dependencies)
			{
				auto it = rPlans.find(rDependency);
				if (it != rPlans.end() && !it->second.bValid)
				{
					rPlan.bValid = false;
					rPlan.diagnostic = "dependency is excluded from selection";
					rDiagnostics.push_back({{"plan", WideToUtf8(rPath)}, {"code", "dependency-excluded"}, {"message", rPlan.diagnostic}});
					bChanged = true;
					break;
				}
			}
		}
	}
	// A valid Plan finishes after every Plan it waits on, so in reverse each priority is final before it is passed on.
	for (const std::wstring& rPath : std::views::reverse(finishedPaths))
	{
		const Plan& rPlan = rPlans.at(rPath);
		if (!rPlan.bValid)
		{
			continue;
		}
		for (const std::wstring& rDependency : rPlan.dependencies)
		{
			auto it = rPlans.find(rDependency);
			if (it != rPlans.end() && it->second.iPriority < rPlan.iPriority)
			{
				it->second.iPriority = rPlan.iPriority;
				it->second.priorityFrom = rPlan.priorityFrom.empty() ? rPlan.path : rPlan.priorityFrom;
			}
		}
	}
}

} // namespace toolcli
