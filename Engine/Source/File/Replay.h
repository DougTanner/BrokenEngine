#pragma once

#if defined(BT_SERVER)

#include "File/DifferenceStreamReader.h"
#include "File/DifferenceStreamWriter.h"

#include "Save/GameSaveLoad.h"

namespace engine
{

class Replay : public common::Singleton<Replay>
{
public:
	enum class ReplayTickDecision : uint8_t
	{
		kDispatch,
		kStopBeforeDispatch,
	};

	struct ReplayWriterState
	{
		std::unique_ptr<DifferenceStreamWriter> pWriter;
		std::unique_ptr<game::Frame> pRetainedEndFrame;
		int64_t iActivationTick = 0;
		bool bTerminal = false;
	};

	std::unordered_map<GridCoord, std::vector<ReplayWriterState>> mReplayWriters;

	Replay();
	~Replay();

	void SaveLoadReplay();
	[[nodiscard]] ReplayTickDecision SyncReplayTick();

	void ResetStreams();
	// Returns false when capture failed and the recording was invalidated.
	[[nodiscard]] bool CaptureAcceptedTransfers(GridCoord destination, std::span<const game::StatusChange> sortedTransfers, const game::Frame& rPreTransferFrame);
	void ActivateCoordinate(GridCoord coordinate, const game::Frame& rStartFrame);
	void RetireCoordinate(GridCoord coordinate, std::unique_ptr<game::Frame> pLastCompleteFrame);

private:

	// Rebuilds its replay active set from mReplayReaders.
	friend class GameBase;

	void ClearReplayTransientState();
	void ClearReplayAbortState();

	struct PendingReplayReader
	{
		GridCoord coordinate {};
		std::unique_ptr<DifferenceStreamReader> pReader;
		std::unique_ptr<game::Frame> pSavedStart;
		game::FrameInput initialInput;
	};

	std::unordered_map<GridCoord, std::unique_ptr<DifferenceStreamReader>> mReplayReaders;
	std::vector<PendingReplayReader> mPendingReplayReaders;

	void InvalidateReplayRecording();
	ReplayWriterState* EnsureActiveWriter(GridCoord coordinate, const game::Frame& rStartFrame);
	void UpdateTerminalReplayWriter(GridCoord coordinate, const ReplayWriterState& rWriterState, const game::Frame& rEndFrame);
	void ActivateReplayReader(PendingReplayReader&& rPendingReader);
};

inline Replay* gpReplay = nullptr;

} // namespace engine

#endif // defined(BT_SERVER)
