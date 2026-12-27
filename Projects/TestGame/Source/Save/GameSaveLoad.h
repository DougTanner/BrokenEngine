#pragma once

#if defined(BT_SERVER)

#include "Network/Server/ServerFleetSerialization.h"

namespace game
{

// Isolated replay metadata: staged by ReadReplayMetadata, applied only once the whole replay generation validates.
struct ReplayStagedMeta
{
	std::vector<ReplayFleetRecord> fleetRecords;
	int64_t iFirstFleetChecksumTick = 0;
	std::vector<common::crc_t> fleetChecksums;
};

// The game half of the engine replay lifetime: metadata, the tick-keyed fleet records, and the per-tick fleet
// checksums.
bool WriteReplayMetadata(const std::filesystem::path& rFilename);
bool ReadReplayMetadata(const std::filesystem::path& rFilename, int64_t iNextGlobalId, ReplayStagedMeta& rStagedMetadata);
void AdoptReplayMetadata(ReplayStagedMeta&& rStagedMetadata);

// Recording start, after the tick's writers exist and its fleet step ran.
void StartReplayRecording();
// Each dispatching playback tick, after its inputs and post-dispatch records are loaded.
void PrepareReplayPlaybackTick();
// After each recording or playback tick's CompleteTick.
void FinalizeReplayTick(bool bRecording);

} // namespace game

#endif // defined(BT_SERVER)
