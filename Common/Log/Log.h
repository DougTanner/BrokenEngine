#pragma once

#include "Threading/ThreadLocal.h"
#include "LogFormatters.h"
#include "LogTypes.h"
#include "StringUtils.h"

namespace common
{

// Category names for crash dump labels
inline constexpr const char* kpcLogCategoryNames[] = {"Default", "Temp", "Audio", "Graphics", "Loading", "NavData", "Network", "Input", "Replay"};
static_assert(std::size(kpcLogCategoryNames) == kiLogCategoryCount, "kpcLogCategoryNames out of sync with LogCategory");

// Nonzero while the log sink emits OutputDebugString, so the vectored exception handler does not re-log the engine's own debug string
inline constinit std::atomic<int64_t> giMyOutputDebugString = 0;
static_assert(decltype(giMyOutputDebugString)::is_always_lock_free);

// Runtime per-category log threshold — checked by LOG() after compile-time filtering but before any argument
// formatting, so a suppressed line costs one relaxed atomic load plus a branch. Default kInfo (the documented
// out-of-box threshold; kVerbose in DataPacker); the agent lowers it live via set_log_level. Written from the
// main-thread agent Drain, read from every logging thread.
#if defined(BT_DATA_PACKER)
inline constexpr LogLevel keLogRuntimeDefault = kVerbose; // Offline tool: no agent / set_log_level, keep full verbosity
#else
inline constexpr LogLevel keLogRuntimeDefault = kInfo;
#endif
inline constinit std::atomic<LogLevel> gpeLogRuntimeLevels[kiLogCategoryCount]
{
	keLogRuntimeDefault, kVerbose, // [1] kTemp: transient agent/dev diagnostics — always emit (compile floor keLogLevelTemporary = kVerbose)
	keLogRuntimeDefault, keLogRuntimeDefault, keLogRuntimeDefault, keLogRuntimeDefault, keLogRuntimeDefault, keLogRuntimeDefault,
	keLogRuntimeDefault, // [8] kReplay: compiled in at kVerbose but silent by default — the agent lowers this category alone to scrape per-tick checksums
};
static_assert(std::size(gpeLogRuntimeLevels) == kiLogCategoryCount, "gpeLogRuntimeLevels out of sync with LogCategory");
void SetLogRuntimeLevel(LogCategory eCategory, LogLevel eLevel);

// Whole-stream log-file sink — opened once from startup (--log-file) before ScopedAsyncLogSink starts. Distinct from
// the selective per-file DiagnosticLog (FILE_LOG); the two coexist.
void EnableLogFile(const std::filesystem::path& rPath);

class [[nodiscard]] ScopedAsyncLogSink
{
public:

	ScopedAsyncLogSink();
	~ScopedAsyncLogSink();

	ScopedAsyncLogSink(const ScopedAsyncLogSink&) = delete;
	ScopedAsyncLogSink& operator=(const ScopedAsyncLogSink&) = delete;
	ScopedAsyncLogSink(ScopedAsyncLogSink&&) = delete;
	ScopedAsyncLogSink& operator=(ScopedAsyncLogSink&&) = delete;

private:

	std::thread mWorkerThread;
};

// Waits until every log record enqueued before this call has been flushed to the file and debugger sinks (if active).
void FlushLogSink();

void LogIndent(int64_t iIndent);
char* LogPrefix(char* pLogBuffer, char* pEnd);
void LogWrite(std::string_view logBuffer);
void LogWriteRingBuffers(std::string_view logBuffer, LogCategory eCategory);
void LogDumpBuffers(CrashFileWriter& rWriter);

// Single per-thread fallback buffer for threads without a ThreadLocal (early startup; OS / driver / COM / gamepad
// threads). Hoisted out of the Log() template so there is exactly one kiLogBufferSize thread_local per thread rather
// than one per template instantiation. thread_local makes it race-free across threads, and a zero-init POD array is
// safe at the earliest startup (no dynamic init).
inline char* GetLogFallbackBuffer()
{
	static thread_local char spcLogBuffer[kiLogBufferSize] {};
	return spcLogBuffer;
}

// Unfiltered log writer — called by LOG() macro after compile-time filtering
template <typename... TUV>
void Log(LogCategory eCategory, std::format_string<const TUV&...> format, const TUV&... parameters)
{
	char* pLogBuffer = gpThreadLocal != nullptr ? gpThreadLocal->mpLogBuffer : GetLogFallbackBuffer();
	char* pEnd = pLogBuffer + kiLogBufferSize - 2; // Reserve 2 bytes for the trailing '\n' and '\0'.
	char* pWrite = LogPrefix(pLogBuffer, pEnd);

	if (eCategory == LogCategory::kTemp)
	{
		static constexpr const char kpcTempPrefix[] = "kTemp: ";
		int64_t iTempLength = std::min(static_cast<int64_t>(sizeof(kpcTempPrefix) - 1), pEnd - pWrite);
		std::memcpy(pWrite, kpcTempPrefix, iTempLength);
		pWrite += iTempLength;
	}

	char* pFormatStart = pWrite;
	int64_t iAvailable = pEnd - pWrite;
	// Format one byte into the reserved newline slot at pEnd[0] so Utf8CutSize can inspect the first dropped byte on truncation.
	std::format_to_n_result<char*> formatResult = std::format_to_n(pWrite, iAvailable + 1, format, parameters...);
	if (formatResult.size <= iAvailable)
	{
		pWrite = formatResult.out;
	}
	else
	{
		pWrite = pFormatStart + Utf8CutSize(std::string_view(pFormatStart, static_cast<size_t>(iAvailable + 1)), iAvailable);
	}

	*(pWrite++) = '\n';
	*(pWrite++) = 0;

	int64_t iLength = static_cast<int64_t>(pWrite - pLogBuffer) - 1;
	LogWriteRingBuffers(std::string_view(pLogBuffer, static_cast<size_t>(iLength + 1)), eCategory);
	LogWrite(std::string_view(pLogBuffer, static_cast<size_t>(iLength)));
}

class [[nodiscard]] ScopedLogIndent
{
public:

	ScopedLogIndent()
	{
		if constexpr (kbLogging)
		{
			LogIndent(1);
		}
	}

	~ScopedLogIndent()
	{
		if constexpr (kbLogging)
		{
			LogIndent(-1);
		}
	}

	ScopedLogIndent(const ScopedLogIndent&) = delete;
	ScopedLogIndent& operator=(const ScopedLogIndent&) = delete;
};

} // namespace common

using common::Log;
using common::LogIndent;
using common::ScopedLogIndent;

// Per-category compile-time thresholds (keLogLevel* defined before Common.h by each project's Pch.h; the game's come from Engine/Source/EngineSwitches.h, which its Pch.h includes)
inline constexpr LogLevel kpeLogLevels[]
{
	keLogLevelDefault, keLogLevelTemporary,
	keLogLevelAudio, keLogLevelGraphics, keLogLevelLoading, keLogLevelNavigationData, keLogLevelNetwork, keLogLevelInput, keLogLevelReplay,
};
static_assert(std::size(kpeLogLevels) == common::kiLogCategoryCount, "kpeLogLevels out of sync with LogCategory");

// Log.cpp initializes in the library phase for ordinary static initializers and destructors; LogWrite
// handles calls outside its lifetime without the log mutex or the file sink.
#define LOG(category, level, format, ...) \
do { \
	if constexpr (kbLogging && (level) >= kpeLogLevels[static_cast<int64_t>(category)]) \
	{ \
		if ((level) >= common::gpeLogRuntimeLevels[static_cast<int64_t>(category)].load(std::memory_order_relaxed)) \
		{ \
			common::Log((category), format __VA_OPT__(,) __VA_ARGS__); \
		} \
	} \
} while (false)
