#include "CoordinationStore.h"

#include "../../Common/ProcessPriority.h"
#include "../../Common/Sha256Hasher.h"
#include "ToolCliCommon.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>

#pragma comment(lib, "bcrypt.lib")

namespace toolcli::coordination
{

static std::string FailureReasonFor(int64_t iError)
{
	return iError == ERROR_SHARING_VIOLATION || iError == ERROR_LOCK_VIOLATION ? "timed out" : "Windows error " + std::to_string(iError);
}

Guard::Guard(const std::filesystem::path& rPath, bool& rbContentionObserved, std::string& rFailureReason, int64_t iMaximumWaitMilliseconds, int64_t iMaximumDeniedAccessMilliseconds) :
	mPath(ExtendedLengthPath(rPath))
{
	rbContentionObserved = false;
	rFailureReason = FailureReasonFor(ERROR_SUCCESS);
	std::chrono::milliseconds maximumWait = std::chrono::milliseconds((std::max)(0i64, iMaximumWaitMilliseconds));
	if (maximumWait == std::chrono::milliseconds::zero())
	{
		return;
	}
	std::chrono::steady_clock::time_point endTime = std::chrono::steady_clock::now() + maximumWait;
	std::optional<std::chrono::steady_clock::time_point> optionalDeniedRunStart;
	do
	{
		mHandleFile.Reset(::CreateFileW(mPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr));
		if (mHandleFile.IsValid())
		{
			mbValid = true;
			return;
		}
		int64_t iLastError = ::GetLastError();
		rFailureReason = FailureReasonFor(iLastError);
		// ERROR_ACCESS_DENIED covers the delete-pending window while a releasing holder unlinks the guard file.
		if (iLastError != ERROR_SHARING_VIOLATION && iLastError != ERROR_LOCK_VIOLATION && iLastError != ERROR_ACCESS_DENIED)
		{
			return;
		}
		rbContentionObserved = rbContentionObserved || iLastError == ERROR_SHARING_VIOLATION || iLastError == ERROR_LOCK_VIOLATION;
		std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		// The denied-access budget covers the current consecutive run only: a sharing or lock violation proves a live holder rather than a stuck delete-pending window, so the next denied observation starts a fresh budget.
		if (iLastError == ERROR_ACCESS_DENIED)
		{
			if (!optionalDeniedRunStart)
			{
				optionalDeniedRunStart = now;
			}
			if (std::chrono::duration_cast<std::chrono::milliseconds>(now - *optionalDeniedRunStart).count() >= iMaximumDeniedAccessMilliseconds)
			{
				return;
			}
		}
		else
		{
			optionalDeniedRunStart.reset();
		}
		std::chrono::milliseconds remainingWait = (std::max)(std::chrono::milliseconds::zero(), std::chrono::duration_cast<std::chrono::milliseconds>(endTime - now));
		if (remainingWait == std::chrono::milliseconds::zero())
		{
			return;
		}
		std::this_thread::sleep_for((std::min)(std::chrono::milliseconds(25), remainingWait));
	}
	while (std::chrono::steady_clock::now() < endTime);
}

Guard::~Guard()
{
	if (mHandleFile.IsValid())
	{
		mHandleFile.Reset();
		// Best effort: a waiter that reopened the guard first keeps it alive and deletes it on its own release.
		std::error_code error;
		std::filesystem::remove(mPath, error);
	}
}

std::string CurrentUtcTimestamp()
{
	SYSTEMTIME time {};
	::GetSystemTime(&time);
	char pBuffer[32] {};
	std::snprintf(pBuffer, sizeof(pBuffer), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
	return pBuffer;
}

bool ParseUtcTimestamp(const std::string& rValue, int64_t& rTicks)
{
	SYSTEMTIME time {};
	char cSuffix = 0;
	int64_t iRead = std::sscanf(rValue.c_str(), "%hu-%hu-%huT%hu:%hu:%hu.%hu%c", &time.wYear, &time.wMonth, &time.wDay, &time.wHour, &time.wMinute, &time.wSecond, &time.wMilliseconds, &cSuffix);
	FILETIME fileTime {};
	if (iRead != 8)
	{
		return false;
	}
	if (cSuffix != 'Z')
	{
		return false;
	}
	if (rValue.size() != 24)
	{
		return false;
	}
	if (::SystemTimeToFileTime(&time, &fileTime) == FALSE)
	{
		return false;
	}
	rTicks = static_cast<int64_t>((static_cast<uint64_t>(fileTime.dwHighDateTime) << 32) | fileTime.dwLowDateTime);
	return true;
}

uint64_t CurrentUtcTicks()
{
	FILETIME fileTime {};
	::GetSystemTimeAsFileTime(&fileTime);
	return (static_cast<uint64_t>(fileTime.dwHighDateTime) << 32) | fileTime.dwLowDateTime;
}

std::string FormatUtcTimestamp(uint64_t uiTicks)
{
	FILETIME fileTime
	{
		.dwLowDateTime = static_cast<DWORD>(uiTicks),
		.dwHighDateTime = static_cast<DWORD>(uiTicks >> 32),
	};
	SYSTEMTIME time {};
	::FileTimeToSystemTime(&fileTime, &time);
	char pBuffer[32] {};
	std::snprintf(pBuffer, sizeof(pBuffer), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
	return pBuffer;
}

std::optional<std::string> HashSha256(std::string value)
{
	common::Sha256Hasher hasher;
	hasher.Update(std::as_writable_bytes(std::span(value)));
	std::array<uint8_t, 32> pDigest {};
	if (!hasher.Finish(pDigest))
	{
		return std::nullopt;
	}
	static constexpr char pHex[] = "0123456789abcdef";
	std::string result;
	result.reserve(sizeof(pDigest) * 2);
	for (UCHAR uiByte : pDigest)
	{
		result.push_back(pHex[uiByte >> 4]);
		result.push_back(pHex[uiByte & 0x0f]);
	}
	return result;
}

std::optional<std::wstring> CanonicalizeDirectoryPath(std::wstring_view value)
{
	std::error_code error;
	std::filesystem::path path = std::filesystem::canonical(ExtendedLengthPath(value), error);
	// canonical() strips the extended-length prefix from its result, so re-apply it for the remaining OS calls.
	std::filesystem::path osPath = ExtendedLengthPath(path);
	if (error)
	{
		return std::nullopt;
	}
	if (!std::filesystem::is_directory(osPath, error))
	{
		return std::nullopt;
	}
	Handle handleDirectory(::CreateFileW(osPath.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
	if (!handleDirectory.IsValid())
	{
		return std::nullopt;
	}
	std::wstring finalPath(32'768, L'\0');
	int64_t iWritten = ::GetFinalPathNameByHandleW(handleDirectory.Get(), finalPath.data(), static_cast<DWORD>(finalPath.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
	if (iWritten == 0 || std::cmp_greater_equal(iWritten, finalPath.size()))
	{
		return std::nullopt;
	}
	finalPath.resize(static_cast<size_t>(iWritten));
	// A network share normalizes to \\?\UNC\server\share\..., which the prefix strip below would turn into a
	// mangled relative key that is then persisted, hashed, and handed to Git.  No logical key form covers a UNC
	// checkout, so canonicalization fails here where the reason is still visible.
	if (finalPath.starts_with(LR"(\\?\UNC\)"))
	{
		Fail("network-share (UNC) checkouts are unsupported by the coordination tooling: " + WideToUtf8(finalPath));
		return std::nullopt;
	}
	if (finalPath.starts_with(LR"(\\?\)"))
	{
		finalPath.erase(0, 4);
	}
	std::replace(finalPath.begin(), finalPath.end(), L'/', L'\\');
	while (finalPath.size() > 3 && finalPath.back() == L'\\')
	{
		finalPath.pop_back();
	}
	finalPath = ToLowerInvariant(std::move(finalPath));
	return finalPath.empty() ? std::nullopt : std::optional<std::wstring>(std::move(finalPath));
}

std::optional<std::wstring> NormalizeRelativeKey(std::wstring_view value)
{
	std::filesystem::path path(value);
	if (value.empty() || path.is_absolute())
	{
		return std::nullopt;
	}
	std::filesystem::path normalized = path.lexically_normal();
	if (normalized.empty() || normalized == L".")
	{
		return std::nullopt;
	}
	for (const std::filesystem::path& rPart : normalized)
	{
		if (rPart == L"..")
		{
			return std::nullopt;
		}
	}
	std::wstring result = normalized.native();
	std::replace(result.begin(), result.end(), L'/', L'\\');
	result = ToLowerInvariant(std::move(result));
	return result.empty() ? std::nullopt : std::optional<std::wstring>(std::move(result));
}

std::optional<std::wstring> NormalizeRepositoryRelativeKey(std::wstring_view value)
{
	std::filesystem::path path(value);
	if (value.empty() || path.has_root_name() || path.has_root_directory())
	{
		return std::nullopt;
	}
	for (const std::filesystem::path& rPart : path)
	{
		if (rPart == L"..")
		{
			return std::nullopt;
		}
	}
	return NormalizeRelativeKey(value);
}

std::optional<Locator> MakeLocator(std::wstring_view domain, std::wstring_view logicalKey)
{
	std::optional<std::string> optionalHash = HashSha256(WideToUtf8(logicalKey));
	std::filesystem::path localApplicationData = GetLocalApplicationDataPath();
	if (!optionalHash)
	{
		return std::nullopt;
	}
	if (localApplicationData.empty())
	{
		return std::nullopt;
	}
	return Locator
	{
		.domain = std::wstring(domain),
		.logicalKey = std::wstring(logicalKey),
		.path = localApplicationData / L"BrokenEngineLocks" / domain / Utf8ToWide(*optionalHash + ".lock"),
	};
}

bool EnsureParentDirectory(const std::filesystem::path& rPath)
{
	std::error_code error;
	std::filesystem::create_directories(ExtendedLengthPath(rPath).parent_path(), error);
	return !error;
}

bool ReadMetadata(const std::filesystem::path& rPath, nlohmann::json& rMetadata)
{
	std::string bytes;
	if (!ReadBinaryFile(rPath, bytes).Succeeded())
	{
		return false;
	}
	try
	{
		rMetadata = nlohmann::json::parse(bytes);
		return rMetadata.is_object();
	}
	catch (const std::exception&)
	{
		return false;
	}
}

bool WriteMetadataAtomic(const std::filesystem::path& rPath, const nlohmann::json& rMetadata)
{
	return WriteBytesAtomic(rPath, rMetadata.dump(2) + "\n");
}

bool WriteBytesAtomic(const std::filesystem::path& rPath, std::string_view contents)
{
	std::filesystem::path targetPath = ExtendedLengthPath(rPath);
	std::filesystem::path temporaryPath = targetPath;
	temporaryPath += L".tmp." + std::to_wstring(::GetCurrentProcessId());
	std::vector<uint8_t> renameInfoBytes = common::BuildReplaceRenameInfo(targetPath);
	// The handle stays open across the rename, so it shares read access for readers that open the new target before it closes.
	Handle handleFile(::CreateFileW(temporaryPath.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY, nullptr));
	if (!handleFile.IsValid())
	{
		return false;
	}
	DWORD uiWritten = 0;
	bool bSucceeded = ::WriteFile(handleFile.Get(), contents.data(), static_cast<DWORD>(contents.size()), &uiWritten, nullptr) != FALSE;
	int64_t iWritten = uiWritten;
	bSucceeded = bSucceeded && std::cmp_equal(iWritten, contents.size());
	if (bSucceeded && ::SetFileInformationByHandle(handleFile.Get(), FileRenameInfoEx, renameInfoBytes.data(), static_cast<DWORD>(std::ssize(renameInfoBytes))) != FALSE)
	{
		return true;
	}
	int64_t iLastError = ::GetLastError();
	handleFile.Reset();
	std::error_code error;
	std::filesystem::remove(temporaryPath, error);
	::SetLastError(static_cast<DWORD>(iLastError));
	return false;
}

void PrintMetadata(const nlohmann::json& rMetadata)
{
	std::cout << rMetadata.dump(2) << '\n';
}

bool HasOwner(const nlohmann::json& rMetadata, std::wstring_view owner)
{
	return rMetadata.contains("owner") && rMetadata["owner"].is_string() && rMetadata["owner"].get<std::string>() == WideToUtf8(owner);
}

bool JsonIntegerEquals(const nlohmann::json& rValue, int64_t iExpected)
{
	if (rValue.is_number_unsigned())
	{
		return std::cmp_equal(rValue.get<uint64_t>(), iExpected);
	}
	return rValue.is_number_integer() && rValue.get<int64_t>() == iExpected;
}

std::optional<int64_t> JsonInt64(const nlohmann::json& rValue)
{
	if (rValue.is_number_unsigned())
	{
		uint64_t uiValue = rValue.get<uint64_t>();
		return std::in_range<int64_t>(uiValue) ? std::optional<int64_t>(static_cast<int64_t>(uiValue)) : std::nullopt;
	}
	return rValue.is_number_integer() ? std::optional<int64_t>(rValue.get<int64_t>()) : std::nullopt;
}

bool ValidateMetadataEnvelope(const nlohmann::json& rMetadata, const Locator& rLocator, int64_t iExpectedSchemaVersion)
{
	const char* const pFields[] = {"owner", "session", "worktree", "claimedAt", "heartbeatAt"};
	if (!std::ranges::all_of(pFields, [&rMetadata](std::string_view field)
	{
		return rMetadata.contains(field) && rMetadata[field].is_string() && !rMetadata[field].get<std::string>().empty();
	}))
	{
		return false;
	}
	int64_t iClaimedTicks = 0;
	int64_t iHeartbeatTicks = 0;
	std::optional<int64_t> optionalClaimantPid = rMetadata.contains("claimantPid") ? JsonInt64(rMetadata["claimantPid"]) : std::nullopt;
	bool bValidMetadata = rMetadata.contains("schemaVersion") && JsonIntegerEquals(rMetadata["schemaVersion"], iExpectedSchemaVersion)
	    && rMetadata.contains("domain") && rMetadata["domain"].is_string()
	    && rMetadata["domain"].get<std::string>() == WideToUtf8(rLocator.domain) && rMetadata.contains("logicalKey")
	    && rMetadata["logicalKey"].is_string() && rMetadata["logicalKey"].get<std::string>() == WideToUtf8(rLocator.logicalKey)
	    && optionalClaimantPid && std::in_range<uint32_t>(*optionalClaimantPid)
	    && ParseUtcTimestamp(rMetadata["claimedAt"].get<std::string>(), iClaimedTicks)
	    && ParseUtcTimestamp(rMetadata["heartbeatAt"].get<std::string>(), iHeartbeatTicks);
	return bValidMetadata && iClaimedTicks <= iHeartbeatTicks;
}

nlohmann::json NewMetadata(const Locator& rLocator, std::wstring_view owner, std::wstring_view session, std::wstring_view worktree)
{
	std::string timestamp = CurrentUtcTimestamp();
	return
	{
		{"schemaVersion", kiSchemaVersion},
		{"domain", WideToUtf8(rLocator.domain)},
		{"logicalKey", WideToUtf8(rLocator.logicalKey)},
		{"owner", WideToUtf8(owner)},
		{"session", WideToUtf8(session)},
		{"worktree", WideToUtf8(worktree)},
		{"claimantPid", ::GetCurrentProcessId()},
		{"claimedAt", timestamp},
		{"heartbeatAt", std::move(timestamp)},
	};
}

} // namespace toolcli::coordination
