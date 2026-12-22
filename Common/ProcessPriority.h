#pragma once

// The PCH-less AgentTools compile this header by path, so it includes no header: its includer supplies
// <windows.h>, plus <cstddef>, <cstdint>, <cstring>, <filesystem>, <optional>, and <vector>, through Pch.h or
// ToolCliCommon.h.

namespace common
{

inline std::optional<int64_t> TryPhysicalCoreCount()
{
	std::vector<uint8_t> buffer;
	DWORD uiBufferBytes = 0;
	while (true)
	{
		PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX pInfo = buffer.empty() ? nullptr : reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data());
		if (::GetLogicalProcessorInformationEx(RelationProcessorCore, pInfo, &uiBufferBytes) != FALSE)
		{
			break;
		}
		if (::GetLastError() != ERROR_INSUFFICIENT_BUFFER)
		{
			return std::nullopt;
		}
		if (uiBufferBytes == 0)
		{
			return std::nullopt;
		}
		buffer.resize(uiBufferBytes);
	}

	int64_t iTotalBytes = uiBufferBytes;
	if (iTotalBytes > std::ssize(buffer))
	{
		return std::nullopt;
	}

	int64_t iHeaderBytes = static_cast<int64_t>(offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, Size) + sizeof(DWORD));
	int64_t iCoreCount = 0;
	int64_t iOffset = 0;
	while (iOffset + iHeaderBytes <= iTotalBytes)
	{
		const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX* pEntry = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + iOffset);
		int64_t iEntrySize = pEntry->Size;
		if (iEntrySize < iHeaderBytes)
		{
			return std::nullopt;
		}
		if (iOffset + iEntrySize > iTotalBytes)
		{
			return std::nullopt;
		}
		if (pEntry->Relationship == RelationProcessorCore)
		{
			++iCoreCount;
		}
		iOffset += iEntrySize;
	}

	if (iCoreCount < 1)
	{
		return std::nullopt;
	}
	return iCoreCount;
}

inline bool ApplyLowResourcePriorityToCurrentProcess()
{
	HANDLE handleProcess = ::GetCurrentProcess();
	bool bPrioritySet = ::SetPriorityClass(handleProcess, BELOW_NORMAL_PRIORITY_CLASS) != FALSE;
	MEMORY_PRIORITY_INFORMATION memoryPriority {.MemoryPriority = MEMORY_PRIORITY_LOW};
	bool bMemoryPrioritySet = ::SetProcessInformation(handleProcess, ProcessMemoryPriority, &memoryPriority, sizeof(memoryPriority)) != FALSE;
	return bPrioritySet && bMemoryPrioritySet;
}

class [[nodiscard]] ScopedBackgroundThreadPriority
{
public:
	ScopedBackgroundThreadPriority() noexcept :
		mbActive(::SetThreadPriority(::GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN) != FALSE)
	{
	}

	~ScopedBackgroundThreadPriority()
	{
		if (mbActive)
		{
			::SetThreadPriority(::GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
		}
	}

	ScopedBackgroundThreadPriority(const ScopedBackgroundThreadPriority&) = delete;
	ScopedBackgroundThreadPriority& operator=(const ScopedBackgroundThreadPriority&) = delete;
	ScopedBackgroundThreadPriority(ScopedBackgroundThreadPriority&&) = delete;
	ScopedBackgroundThreadPriority& operator=(ScopedBackgroundThreadPriority&&) = delete;

	const bool mbActive = false;
};

// The FileRenameInfoEx buffer for one POSIX replace-if-exists rename of a handle's file onto the full path rTargetFile
inline std::vector<uint8_t> BuildReplaceRenameInfo(const std::filesystem::path& rTargetFile)
{
	int64_t iFileNameBytes = std::ssize(rTargetFile.native()) * static_cast<int64_t>(sizeof(wchar_t));
	// The zeroed buffer leaves RootDirectory null and NUL-terminates the full-path FileName
	std::vector<uint8_t> renameInfoBytes(sizeof(FILE_RENAME_INFO) + static_cast<size_t>(iFileNameBytes));
	FILE_RENAME_INFO* pRenameInfo = reinterpret_cast<FILE_RENAME_INFO*>(renameInfoBytes.data());
	pRenameInfo->Flags = FILE_RENAME_FLAG_POSIX_SEMANTICS | FILE_RENAME_FLAG_REPLACE_IF_EXISTS;
	pRenameInfo->FileNameLength = static_cast<DWORD>(iFileNameBytes);
	// Written through the byte buffer because FileName is declared with one element
	std::memcpy(renameInfoBytes.data() + offsetof(FILE_RENAME_INFO, FileName), rTargetFile.native().data(), static_cast<size_t>(iFileNameBytes));
	return renameInfoBytes;
}

} // namespace common
