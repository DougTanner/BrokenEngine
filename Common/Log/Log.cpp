#include "Log.h"

#include "AllocationTracking.h"

// Library-phase dynamic initialization: this TU is constructed before every default-phase (user) static and destroyed
// after them, so ordinary static initializers and destructors are inside the window where logging is safe.
#pragma init_seg(lib)

namespace common
{

constexpr int64_t kiAsyncLogBufferCapacity = 1 * 1'024 * 1'024;
static_assert(kiLogBufferSize <= kiAsyncLogBufferCapacity);

enum class AsyncLogState
{
	kInactive,
	kActive,
	kDraining,
};

static std::mutex sLogMutex;
static std::condition_variable sLogDataAvailable;
static std::condition_variable sLogSpaceAvailable;
static std::unique_ptr<char[]> spAsyncLogFrontBuffer;
static std::unique_ptr<char[]> spAsyncLogBackBuffer;
static int64_t siFrontBufferUsed = 0;
static int64_t siLogEnqueuedGeneration = 0;
static int64_t siLogFlushedGeneration = 0;
static AsyncLogState seAsyncLogState = AsyncLogState::kInactive;

static constinit char spcLogGlobalLines[kiGlobalBufferLineCount][kiLogBufferSize] {}; // Non-wrapping; freezes after kiGlobalBufferLineCount lines — feeds the crash-dump path (do not repurpose).
static constinit std::atomic<int64_t> siLogGlobalWritePosition = 0;

// Constant-initialized, so it reads false before this TU's dynamic initialization and after its destruction.
static constinit std::atomic<bool> sbLogAlive = false;
// True on the async worker thread and while a producer holds or is entering sLogMutex, so a nested/reentrant fault routes to the lock-free emergency path.
static constinit thread_local bool sbBypassAsyncLog = false;

// Whole-stream file sink (Log.h EnableLogFile); opened before ScopedAsyncLogSink starts and written by the worker while active or under sLogMutex while inactive.
static std::ofstream sLogFileStream;

struct [[nodiscard]] ScopedBypassAsyncLog
{
	ScopedBypassAsyncLog()
	{
		sbBypassAsyncLog = true;
	}

	ScopedBypassAsyncLog(const ScopedBypassAsyncLog&) = delete;
	ScopedBypassAsyncLog& operator=(const ScopedBypassAsyncLog&) = delete;

	~ScopedBypassAsyncLog()
	{
		sbBypassAsyncLog = false;
	}
};

static void EmitDebugString(std::string_view logBuffer)
{
	if (IsDebuggerPresent() == 0)
	{
		return;
	}

	// OutputDebugString single-call limit (ThreadLocal.h).
	static constexpr int64_t kiMaxDebugStringChunk = 4'096 - static_cast<int64_t>(sizeof(DWORD));
	char pcChunk[kiMaxDebugStringChunk + 1] {};
	++giMyOutputDebugString;
	int64_t iLength = static_cast<int64_t>(logBuffer.size());
	int64_t iOffset = 0;
	while (iOffset < iLength)
	{
		std::string_view remaining = logBuffer.substr(static_cast<size_t>(iOffset));
		int64_t iChunkLength = Utf8CutSize(remaining, kiMaxDebugStringChunk);
		if (iChunkLength == 0)
		{
			// Utf8CutSize returns 0 when malformed continuation bytes fill indices 1..kiMaxDebugStringChunk.
			iChunkLength = kiMaxDebugStringChunk;
		}
		std::memcpy(pcChunk, remaining.data(), static_cast<size_t>(iChunkLength));
		pcChunk[iChunkLength] = '\0';
		OutputDebugString(pcChunk);
		iOffset += iChunkLength;
	}
	--giMyOutputDebugString;
}

static void AsyncLogWorker()
{
	ScopedBackgroundThreadPriority backgroundPriority;

	while (true)
	{
		int64_t iDrainLength = 0;
		int64_t iDrainGeneration = 0;
		const char* pDrainBuffer = nullptr;
		{
			std::unique_lock lockGuard(sLogMutex);
			sLogDataAvailable.wait(lockGuard, []()
			{
				return siFrontBufferUsed > 0 || seAsyncLogState == AsyncLogState::kDraining;
			});

			if (siFrontBufferUsed == 0 && seAsyncLogState == AsyncLogState::kDraining)
			{
				return;
			}

			std::swap(spAsyncLogFrontBuffer, spAsyncLogBackBuffer);
			iDrainLength = siFrontBufferUsed;
			siFrontBufferUsed = 0;
			iDrainGeneration = siLogEnqueuedGeneration;
			pDrainBuffer = spAsyncLogBackBuffer.get();
		}
		sLogSpaceAvailable.notify_all();

		// Heap: the file sink and console output may allocate while emitting a log batch.
		ScopedSuppressAllocationTracking suppress;
		if (sLogFileStream.is_open())
		{
			sLogFileStream.write(pDrainBuffer, iDrainLength);
			sLogFileStream.flush();
		}
		EmitDebugString(std::string_view(pDrainBuffer, static_cast<size_t>(iDrainLength)));
		{
			std::unique_lock lockGuard(sLogMutex);
			siLogFlushedGeneration = iDrainGeneration;
		}
		sLogSpaceAvailable.notify_all();

		if constexpr (kbAlsoLogToPrintf)
		{
			// Skip piped stdout while the file sink is open so a stalled pipe reader cannot block the worker from draining later batches to disk.
			HANDLE handleStandardOutput = GetStdHandle(STD_OUTPUT_HANDLE);
			if (!sLogFileStream.is_open() || handleStandardOutput == nullptr || handleStandardOutput == INVALID_HANDLE_VALUE || GetFileType(handleStandardOutput) != FILE_TYPE_PIPE)
			{
				std::ignore = std::fwrite(pDrainBuffer, 1, static_cast<size_t>(iDrainLength), stdout);
			}
		}
	}
}

// Declaration order relative to sLogFileStream is load-bearing: dynamic init runs in declaration order within a TU and
// destruction in reverse, so declaring the guard after the stream opens the flag once the stream exists and closes it
// again before the stream is destroyed.
struct [[nodiscard]] LogAliveGuard
{
	LogAliveGuard()
	{
		sbLogAlive.store(true, std::memory_order_relaxed);
	}

	LogAliveGuard(const LogAliveGuard&) = delete;
	LogAliveGuard& operator=(const LogAliveGuard&) = delete;

	~LogAliveGuard()
	{
		sbLogAlive.store(false, std::memory_order_relaxed);
	}
};
static LogAliveGuard sLogAliveGuard;

void SetLogRuntimeLevel(LogCategory eCategory, LogLevel eLevel)
{
	gpeLogRuntimeLevels[static_cast<int64_t>(eCategory)].store(eLevel, std::memory_order_relaxed);
}

void EnableLogFile(const std::filesystem::path& rPath)
{
	bool bInactive = false;
	bool bOpened = false;
	{
		std::unique_lock lockGuard(sLogMutex);
		bInactive = (seAsyncLogState == AsyncLogState::kInactive);
		if (bInactive)
		{
			sLogFileStream.open(rPath, std::ios::out | std::ios::trunc);
			bOpened = sLogFileStream.is_open();
		}
	}
	ASSERT(bInactive);

	// LOG tees through LogWrite, which locks sLogMutex — must log only after the lock above releases (sLogMutex is
	// non-recursive). Runs at startup before allocation tracking arms, so rPath.string() allocating is acceptable.
	if (!bOpened)
	{
		LOG(kDefault, kWarning, "EnableLogFile failed to open log file: {}", rPath.string());
	}
}

ScopedAsyncLogSink::ScopedAsyncLogSink()
{
	bool bInactive = false;
	{
		std::unique_lock lockGuard(sLogMutex);
		bInactive = (seAsyncLogState == AsyncLogState::kInactive);
	}
	ASSERT(bInactive);

	std::unique_ptr<char[]> pFrontBuffer = std::make_unique<char[]>(static_cast<size_t>(kiAsyncLogBufferCapacity));
	std::unique_ptr<char[]> pBackBuffer = std::make_unique<char[]>(static_cast<size_t>(kiAsyncLogBufferCapacity));
	// Set the bypass before ThreadLocal::Entry and leave it set through thread exit so startup, teardown, or callable-cleanup faults on this thread cannot deadlock shutdown.
	mWorkerThread = std::thread([]()
	{
		sbBypassAsyncLog = true;
		ThreadLocal::Entry(AsyncLogWorker, kiMinWorkbufferSize, std::nullopt, true)();
	});

	std::unique_lock lockGuard(sLogMutex);
	spAsyncLogFrontBuffer = std::move(pFrontBuffer);
	spAsyncLogBackBuffer = std::move(pBackBuffer);
	siFrontBufferUsed = 0;
	seAsyncLogState = AsyncLogState::kActive;
}

ScopedAsyncLogSink::~ScopedAsyncLogSink()
{
	{
		std::unique_lock lockGuard(sLogMutex);
		seAsyncLogState = AsyncLogState::kDraining;
	}
	sLogDataAvailable.notify_one();

	mWorkerThread.join();

	std::unique_ptr<char[]> pFrontBuffer;
	std::unique_ptr<char[]> pBackBuffer;
	{
		std::unique_lock lockGuard(sLogMutex);
		pFrontBuffer = std::move(spAsyncLogFrontBuffer);
		pBackBuffer = std::move(spAsyncLogBackBuffer);
		siFrontBufferUsed = 0;
		seAsyncLogState = AsyncLogState::kInactive;
	}
	sLogSpaceAvailable.notify_all();
}

void FlushLogSink()
{
	if (!sbLogAlive.load(std::memory_order_relaxed)) [[unlikely]]
	{
		return;
	}

	if (sbBypassAsyncLog) [[unlikely]]
	{
		return;
	}

	ScopedBypassAsyncLog bypassAsyncLog;
	std::unique_lock lockGuard(sLogMutex);
	if (seAsyncLogState == AsyncLogState::kInactive)
	{
		return;
	}

	if (!sLogFileStream.is_open() && IsDebuggerPresent() == 0)
	{
		return;
	}

	int64_t iTargetGeneration = siLogEnqueuedGeneration;
	if (siLogFlushedGeneration >= iTargetGeneration)
	{
		return;
	}

	sLogSpaceAvailable.wait(lockGuard, [iTargetGeneration]()
	{
		return siLogFlushedGeneration >= iTargetGeneration || seAsyncLogState == AsyncLogState::kInactive;
	});
}

void LogIndent(int64_t iIndent)
{
	if constexpr (kbLogging)
	{
		if (gpThreadLocal != nullptr)
		{
			gpThreadLocal->miLogIndent += iIndent;
		}
	}
}

char* LogPrefix(char* pLogBuffer, char* pEnd)
{
	char* pWrite = pLogBuffer;

	auto Put = [&pWrite, pEnd](char c)
	{
		if (pWrite < pEnd)
		{
			*(pWrite++) = c;
		}
	};

	if (gpThreadLocal != nullptr) [[likely]]
	{
		int64_t iLogIndent = gpThreadLocal->miLogIndent;
		for (int64_t i = 0; i < iLogIndent; ++i)
		{
			Put(' ');
			Put(' ');
		}

		if (gpThreadLocal->mOptionalThreadId.has_value())
		{
			std::to_chars_result threadIdResult = std::to_chars(pWrite, pEnd, gpThreadLocal->mOptionalThreadId.value());
			pWrite = threadIdResult.ptr;

			Put(':');
			Put(' ');
		}

		if (gpThreadLocal->miLogTickCounter >= 0)
		{
			Put('[');
			Put('T');
			Put('i');
			Put('c');
			Put('k');
			Put(':');
			Put(' ');
			std::to_chars_result toCharsResult = std::to_chars(pWrite, pEnd, gpThreadLocal->miLogTickCounter);
			pWrite = toCharsResult.ptr;
			Put(']');
			Put(' ');
		}
	}
	else
	{
		Put('#');
		Put(':');
		Put(' ');
	}

	return pWrite;
}

void LogWrite(std::string_view logBuffer)
{
	bool bAlive = sbLogAlive.load(std::memory_order_relaxed);
	if (!bAlive || sbBypassAsyncLog) [[unlikely]]
	{
		// Outside this TU's lifetime sLogMutex and sLogFileStream may not exist, and on a fault/worker reentrancy
		// taking sLogMutex, CRT FILE* locks, or a potentially full stdout pipe could deadlock or allocate.
		EmitDebugString(logBuffer);
		if (!bAlive)
		{
			DEBUG_BREAK_NO_LOG();
		}
		return;
	}

	int64_t iLength = static_cast<int64_t>(logBuffer.size());
	// Declared before lockGuard so sLogMutex is released before sbBypassAsyncLog clears on scope exit.
	ScopedBypassAsyncLog bypassAsyncLog;
	std::unique_lock lockGuard(sLogMutex);

	if (seAsyncLogState == AsyncLogState::kActive) [[likely]]
	{
		while (seAsyncLogState == AsyncLogState::kActive && siFrontBufferUsed + iLength > kiAsyncLogBufferCapacity)
		{
			sLogSpaceAvailable.wait(lockGuard);
		}

		if (seAsyncLogState == AsyncLogState::kActive) [[likely]]
		{
			std::memcpy(spAsyncLogFrontBuffer.get() + siFrontBufferUsed, logBuffer.data(), logBuffer.size());
			siFrontBufferUsed += iLength;
			++siLogEnqueuedGeneration;
			lockGuard.unlock();
			sLogDataAvailable.notify_one();
			return;
		}
	}

	if (seAsyncLogState == AsyncLogState::kDraining) [[unlikely]]
	{
		sLogSpaceAvailable.wait(lockGuard, []()
		{
			return seAsyncLogState == AsyncLogState::kInactive;
		});
	}

	EmitDebugString(logBuffer);
	// Heap: the file sink and console output may allocate while emitting a tracked-loop log.
	ScopedSuppressAllocationTracking suppress;
	if (sLogFileStream.is_open())
	{
		sLogFileStream.write(logBuffer.data(), iLength);
		sLogFileStream.flush();
	}
	if constexpr (kbAlsoLogToPrintf)
	{
		std::ignore = std::fwrite(logBuffer.data(), 1, logBuffer.size(), stdout);
	}
}

void LogWriteRingBuffers(std::string_view logBuffer, LogCategory eCategory)
{
	auto CopyToLine = [logBuffer](char* pLine)
	{
		if (pLine == nullptr)
		{
			return;
		}
		std::memcpy(pLine, logBuffer.data(), logBuffer.size());
	};

	int64_t iCategory = static_cast<int64_t>(eCategory);
	CopyToLine(LogAcquireLine<true>(gpcLogRingLines[iCategory], gpiLogRingWritePositions[iCategory]));
	CopyToLine(LogAcquireLine<false>(spcLogGlobalLines, siLogGlobalWritePosition));
	CopyToLine(LogAcquireLine<true>(gpcLogAgentLines, giLogAgentWritePosition));
}

void LogDumpBuffers(CrashFileWriter& rWriter)
{
	rWriter.Write("\n\n\n<Begin Global Log>\n");
	LogDump<false>(spcLogGlobalLines, siLogGlobalWritePosition, rWriter);
	rWriter.Write("<End Global Log>\n");

	for (int64_t i = 0; i < kiLogCategoryCount; ++i)
	{
		rWriter.Write("\n\n\n<Begin ");
		rWriter.Write(kpcLogCategoryNames[i]);
		rWriter.Write(" Log>\n");
		LogDump<true>(gpcLogRingLines[i], gpiLogRingWritePositions[i], rWriter);
		rWriter.Write("<End ");
		rWriter.Write(kpcLogCategoryNames[i]);
		rWriter.Write(" Log>\n");
	}
}

} // namespace common
