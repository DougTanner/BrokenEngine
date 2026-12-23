#include "Pch.h"

#if defined(BT_SERVER)

#include "Network/Server/ServerBufferedFrames.h"

#include "Frame/CellStaticData.h"
#include "Network/Server/Server.h"
#include "Network/NetworkCursor.h"

#include "Game.h"

namespace engine
{

// Full-state adoption freezes the client's floor at the adopted tick; repeated flushes tolerate ACK loss.
// Client::TrackReceivedTick disconnects when received ticks exceed that floor by more than kiNetworkBufferSize.
// Twice that window covers full-state delivery and the ACK trip while bounding relaxation of the monotonic floor guard.
constexpr int64_t kiPendingFullStateWindowTicks = 2 * kiNetworkBufferSize;

ServerBufferedFrames::ServerBufferedFrames(Server& rServer)
:	mrServer(rServer)
{
	ScopedSuppressAllocationTracking suppress;
	// Heap: one-time compression scratch buffer, sized so a kiMaximumStatusChangesPerCell StatusChange batch always fits
	// (BufferFrame grows it for a larger batch, CompressToBuffer for full debug frames)
	mCompressionBuffer.resize(static_cast<size_t>(MaxCompressedStatusChangeBatchBytes(kiMaximumStatusChangesPerCell)));
}

void ServerBufferedFrames::BufferFrame(int64_t iTick, std::span<const std::pair<GridCoord, GridUpdateData>> gridUpdates)
{
	miLatestBufferedTick = iTick;
	ScopedSuppressAllocationTracking suppress;

	for (const std::pair<GridCoord, GridUpdateData>& rGridUpdate : gridUpdates)
	{
		const auto& [rCoordinate, rUpdateData] = rGridUpdate;

		// Heap: per-coord ring buffer grows until steady state
		PerCoordBufferedFrame buffered {};
		buffered.iTick = iTick;
		buffered.uiSharedCrc = rUpdateData.uiSharedCrc;

		if (!rUpdateData.statusChanges.empty())
		{
			int64_t iStatusChangeCount = std::ssize(rUpdateData.statusChanges);
			if (iStatusChangeCount > kiMaximumStatusChangesPerCell)
			{
				// Breaks on every over-constant batch, not only on growth: full-frame compression may already have grown
				// mCompressionBuffer past the bound, and the break is what signals that the constant should be raised.
				LOG(kNetwork, kWarning, "Server::BufferFrame status change count {} exceeds capacity {}. Increase kiMaximumStatusChangesPerCell in NetworkProtocol.h Coord: ({},{}) Frame: {}", iStatusChangeCount, kiMaximumStatusChangesPerCell, rCoordinate.iQ, rCoordinate.iR, iTick);
				DEBUG_BREAK();
				int64_t iCompressedBound = MaxCompressedStatusChangeBatchBytes(iStatusChangeCount);
				if (std::ssize(mCompressionBuffer) < iCompressedBound)
				{
					// Heap: grows the reused compression scratch to fit a batch above kiMaximumStatusChangesPerCell
					mCompressionBuffer.resize(static_cast<size_t>(iCompressedBound));
				}
			}

			int64_t iCompressedSize = CompressStatusChangeBatch(std::span<const game::StatusChange>(rUpdateData.statusChanges.data(), static_cast<size_t>(iStatusChangeCount)), std::span<uint8_t>(mCompressionBuffer));
			buffered.compressedData.assign(mCompressionBuffer.begin(), mCompressionBuffer.begin() + iCompressedSize);
		}

		std::deque<PerCoordBufferedFrame>& rCoordinateBuffer = mPerCoordinateBufferedFrames.try_emplace(rCoordinate).first->second;
		rCoordinateBuffer.push_back(std::move(buffered));
		while (static_cast<int64_t>(rCoordinateBuffer.size()) > game::kiMaximumBufferedFrames)
		{
			rCoordinateBuffer.pop_front();
		}
	}

	// Prune ring buffers for coords not supplied to this tick's BufferFrame.
	std::erase_if(mPerCoordinateBufferedFrames, [iTick](const std::pair<const GridCoord, std::deque<PerCoordBufferedFrame>>& rEntry)
	{
		return rEntry.second.back().iTick != iTick;
	});
}

void ServerBufferedFrames::BufferFullFrame(int64_t iTick, std::span<const std::pair<GridCoord, GridUpdateData>> gridUpdates)
{
	ScopedSuppressAllocationTracking suppress;

	// Evict oldest entries first, recycling their per-coord string storage into the pool so the build
	// loop below serializes into reused capacity (no large allocation once at steady state).
	// Heap: ring/pool grow until steady state
	while (static_cast<int64_t>(mBufferedFullFrames.size()) >= game::kiMaximumBufferedFrames)
	{
		for (auto& [rCoordinate, rSerialized] : mBufferedFullFrames.front().serializedFrames)
		{
			mFullFramePool.push_back(std::move(rSerialized));
		}
		mBufferedFullFrames.pop_front();
	}

	BufferedFullFrame buffered {};
	buffered.iTick = iTick;

	for (const std::pair<GridCoord, GridUpdateData>& rGridUpdate : gridUpdates)
	{
		std::string serialized;
		if (!mFullFramePool.empty())
		{
			serialized = std::move(mFullFramePool.back());
			mFullFramePool.pop_back();
		}
		serialized.clear();

		mFrameStreamBuffer.mpTarget = &serialized;
		mFrameStream << *game::gpGame->mCells.at(rGridUpdate.first).pCurrent;

		buffered.serializedFrames.insert_or_assign(rGridUpdate.first, std::move(serialized));
	}

	mBufferedFullFrames.push_back(std::move(buffered));
}

void ServerBufferedFrames::ClearBufferedFrames()
{
	mPerCoordinateBufferedFrames.clear();
	mBufferedFullFrames.clear();
	miLatestBufferedTick = -1;
}

const PerCoordBufferedFrame* ServerBufferedFrames::FindBufferedFrame(GridCoord coordinate, int64_t iTick) const
{
	auto it = mPerCoordinateBufferedFrames.find(coordinate);
	if (it == mPerCoordinateBufferedFrames.end())
	{
		return nullptr;
	}
	const std::deque<PerCoordBufferedFrame>& rCoordinateBuffer = it->second;
	if (rCoordinateBuffer.empty())
	{
		return nullptr;
	}
	int64_t iIndex = iTick - rCoordinateBuffer.front().iTick;
	if (iIndex < 0 || iIndex >= std::ssize(rCoordinateBuffer))
	{
		return nullptr;
	}
	return &rCoordinateBuffer.at(static_cast<size_t>(iIndex));
}

int64_t ServerBufferedFrames::CompressToBuffer(std::span<const char> data)
{
	int64_t iSize = std::ssize(data);
	int64_t iMaxCompressed = LZ4_compressBound(static_cast<int>(iSize));
	if (std::ssize(mCompressionBuffer) < iMaxCompressed)
	{
		mCompressionBuffer.resize(static_cast<size_t>(iMaxCompressed));
	}
	return LZ4_compress_default(data.data(), reinterpret_cast<char*>(mCompressionBuffer.data()), static_cast<int>(iSize), static_cast<int>(iMaxCompressed));
}

void ServerBufferedFrames::SendCoordinateFullState(ClientConnection& rClient, int64_t iSlot, int64_t iTick, GridCoord coordinate, const game::Frame* pFrame)
{
	// Adopting this full state makes iTick the client's ACK floor, which moves that floor backward whenever the
	// client had already received later ticks. Record the tick so ServerBufferedFrames::ApplyAckStream admits that one
	// regression; without it the monotonic floor guard rejects every later ack for this slot, the ticks the
	// client discarded on adoption are never resent, and the client self-disconnects on its frozen floor.
	// Pre-adoption ACKs keep raising the server's floor until the reliable full state arrives.
	ClientConnection::SlotState& rSlot = rClient.slots.at(iSlot);
	LOG(kNetwork, kDebug, "Server::SendCoordFullState Client: {} Frame: {} Slot: {} Coord: ({},{}) AckFloor: {}", rClient.iClientId, iTick, iSlot, coordinate.iQ, coordinate.iR, rSlot.ack.iAcknowledgmentFloor);
	rSlot.iPendingFullStateTick = iTick;
	if (rSlot.ack.iAcknowledgmentFloor < 0)
	{
		// The slot's first full state is the lowest floor the client can acknowledge, so SendUpdate measures a ring
		// restart that precedes the first ACK from it.
		rSlot.ack.iAcknowledgmentFloor = iTick;
	}
	rSlot.ResetResendCooldown();

	// Serialize frame into the reusable scratch (server main thread only - single-writer contract)
	ScopedSuppressAllocationTracking suppress;
	// Heap: scratch grows until steady state
	mSendScratch.clear();
	mFrameStreamBuffer.mpTarget = &mSendScratch;
	mFrameStream << *pFrame;

	// LZ4 compress
	int64_t iCompressedSize = CompressToBuffer(std::span<const char>(mSendScratch.data(), mSendScratch.size()));

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();

	NetworkMessages::ServerCoordFullStateMessage message
	{
		.uiLoadGeneration = static_cast<uint8_t>(mrServer.miLoadGeneration),
		.uiSlotIndex = static_cast<uint8_t>(iSlot),
		.uiEpoch = rSlot.ack.uiEpoch,
		.iTick = iTick,
		.coord = coordinate,
		.iUncompressedSize = static_cast<int32_t>(mSendScratch.size()),
		.compressedPayload = {.puiData = mCompressionBuffer.data(), .iSize = static_cast<int32_t>(iCompressedSize)},
	};
	NetworkMessages::Write(rWorkbuffer, message);

	NetworkManager::SendPacket(rClient.pPeer, NetworkManager::CoordinateSlotReliable(iSlot), rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
}

ENetPacket* ServerBufferedFrames::SendCoordinateStaticData(const ClientConnection& rClient, int64_t iSlot, GridCoord coordinate, Cell& rCell, ENetPacketFreeCallback pFreeCallback)
{
	LOG(kNetwork, kDebug, "Server::SendCoordStaticData Client: {} Slot: {} Coord: ({},{})", rClient.iClientId, iSlot, coordinate.iQ, coordinate.iR);

	if (rCell.encodedStaticData.empty())
	{
		// Heap: serialization/compression scratch and the Cell's retained network body grow on preparation.
		ScopedSuppressAllocationTracking suppress;
		mSendScratch.clear();
		mFrameStreamBuffer.mpTarget = &mSendScratch;
		WriteNavigationData(mFrameStream, rCell.staticData.navigationData);
		int64_t iRawSize = std::ssize(mSendScratch);
		ASSERT(iRawSize <= INT32_MAX - NetworkMessages::ServerCoordStaticDataMessage::kiFixedSize);
		int64_t iCompressedSize = CompressToBuffer(std::span<const char>(mSendScratch.data(), mSendScratch.size()));
		if (iCompressedSize > 0 && iCompressedSize < iRawSize)
		{
			rCell.encodedStaticData.assign(mCompressionBuffer.begin(), mCompressionBuffer.begin() + iCompressedSize);
			rCell.iStaticDataDecodedSize = iRawSize;
		}
		else
		{
			const uint8_t* puiRawData = reinterpret_cast<const uint8_t*>(mSendScratch.data());
			rCell.encodedStaticData.assign(puiRawData, puiRawData + iRawSize);
			rCell.iStaticDataDecodedSize = 0;
		}
	}

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();

	NetworkMessages::ServerCoordStaticDataMessage message
	{
		.uiLoadGeneration = static_cast<uint8_t>(mrServer.miLoadGeneration),
		.uiSlotIndex = static_cast<uint8_t>(iSlot),
		.uiEpoch = rClient.slots.at(iSlot).ack.uiEpoch,
		.coord = coordinate,
		.uiDecodedSize = static_cast<uint32_t>(rCell.iStaticDataDecodedSize),
		.staticData = {.puiData = rCell.encodedStaticData.data(), .iSize = static_cast<int32_t>(rCell.encodedStaticData.size())},
	};
	NetworkMessages::Write(rWorkbuffer, message);

	return NetworkManager::SendPacket(rClient.pPeer, NetworkManager::CoordinateSlotReliable(iSlot), rWorkbuffer, ENET_PACKET_FLAG_RELIABLE, pFreeCallback);
}

void ServerBufferedFrames::SendBufferedFramePacket(const ClientConnection& rClient, PacketType eType, int64_t iSlot, const PerCoordBufferedFrame& rBuffered)
{
	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();

	NetworkMessages::CoordUpdateFields fields
	{
		.uiLoadGeneration = static_cast<uint8_t>(mrServer.miLoadGeneration),
		.uiSlotIndex = static_cast<uint8_t>(iSlot),
		.uiEpoch = rClient.slots.at(iSlot).ack.uiEpoch,
		.iTick = rBuffered.iTick,
		.iEchoedTimestampNanoseconds = rClient.iClientTimestampNanoseconds,
		.uiSharedCrc = rBuffered.uiSharedCrc,
		.compressedPayload = {.puiData = rBuffered.compressedData.data(), .iSize = static_cast<int32_t>(std::ssize(rBuffered.compressedData))},
	};
	if (eType == PacketType::kServerCoordinateUpdate)
	{
		NetworkMessages::ServerCoordUpdateMessage message {fields};
		NetworkMessages::Write(rWorkbuffer, message);
	}
	else
	{
		ASSERT(eType == PacketType::kServerCoordinateResend);
		NetworkMessages::ServerCoordResendMessage message {fields};
		NetworkMessages::Write(rWorkbuffer, message);
	}

	NetworkManager::SendPacket(rClient.pPeer, NetworkManager::CoordinateSlotUnreliable(iSlot), rWorkbuffer, 0);
}

void ServerBufferedFrames::SendUpdate(ClientConnection& rClient, int64_t iTick)
{
	// Heap: workbuffer Push (per-slot scope) and ENet packet creation in SendPacket
	ScopedSuppressAllocationTracking suppress;

	for (int64_t i = 0; i < std::ssize(rClient.slots); ++i)
	{
		ClientConnection::SlotState& rSlot = rClient.slots.at(i);
		if (!(rSlot.subscription.flags & SubscriptionFlags::kActive))
		{
			continue;
		}

		GridCoord coordinate = rSlot.subscription.coordinate;

		const PerCoordBufferedFrame* pBuffered = FindBufferedFrame(coordinate, iTick);
		if (pBuffered == nullptr)
		{
			continue;
		}

		bool bRestartedStream = mPerCoordinateBufferedFrames.at(coordinate).front().iTick == iTick && rSlot.ack.iAcknowledgmentFloor >= 0
		                     && iTick > rSlot.ack.iAcknowledgmentFloor + 1;
		if (bRestartedStream)
		{
			rSlot.bHoldUpdatesUntilFullStateAck = true;
			if (rSlot.iPendingFullStateTick != iTick)
			{
				SendCoordinateFullState(rClient, i, iTick, coordinate, &(*game::gpGame->mCells.at(coordinate).pCurrent));
			}
		}
		if (rSlot.bHoldUpdatesUntilFullStateAck)
		{
			continue;
		}

		SendBufferedFramePacket(rClient, PacketType::kServerCoordinateUpdate, i, *pBuffered);
		if (!(rSlot.subscription.flags & SubscriptionFlags::kFirstUpdateLogged))
		{
			LOG(kNetwork, kVerbose, "Server::SendUpdate Client: {} Slot: {} Coord: ({},{}) Tick: {}", rClient.iClientId, i, coordinate.iQ, coordinate.iR, iTick);
			rSlot.subscription.flags.Set(SubscriptionFlags::kFirstUpdateLogged);
		}
	}
}

void ServerBufferedFrames::SendResends(ClientConnection& rClient, int64_t iTick)
{
	static constexpr int64_t kiMinimumResendCooldownTicks = 4;
	static constexpr int64_t kiMaximumResendCooldownTicks = 32;

	// Heap: workbuffer Push and ENet packet creation per resend frame
	ScopedSuppressAllocationTracking suppress;

	int64_t iRoundTripTimeMilliseconds = static_cast<int64_t>(rClient.pPeer->roundTripTime);
	if constexpr (keNetworkSimulation != NetworkSimulationLevel::kDisabled)
	{
		// NetworkSimulation delays packets above ENet, so ENet's loopback roundTripTime excludes simulated latency.
		static constexpr NetworkSimulationConfig kSimulationConfiguration = GetNetworkSimulationConfiguration(keNetworkSimulation);
		iRoundTripTimeMilliseconds += (kSimulationConfiguration.iPingMinimumMilliseconds + kSimulationConfiguration.iPingMaximumMilliseconds) / 2;
	}
	int64_t iCooldownTicks = std::clamp((iRoundTripTimeMilliseconds * game::kiTickRate + 999) / 1'000, kiMinimumResendCooldownTicks, kiMaximumResendCooldownTicks);

	// Iterate per-slot: each active subscription has its own ACK state and coord ring buffer
	for (int64_t i = 0; i < std::ssize(rClient.slots); ++i)
	{
		ClientConnection::SlotState& rSlot = rClient.slots.at(i);
		GridCoord coordinate = rSlot.subscription.coordinate;

		if (!(rSlot.subscription.flags & SubscriptionFlags::kActive))
		{
			continue;
		}
		if (rSlot.bHoldUpdatesUntilFullStateAck)
		{
			UpdateResendLogState(rClient, i, 0, coordinate);
			continue;
		}

		const AckState& rAcknowledgmentState = rSlot.ack;
		if (rAcknowledgmentState.iAcknowledgmentFloor < 0)
		{
			UpdateResendLogState(rClient, i, 0, coordinate);
			continue;
		}

		int64_t iAcknowledgmentGap = iTick - rAcknowledgmentState.iAcknowledgmentFloor;
		if (iAcknowledgmentGap > 64)
		{
			LOG(kNetwork, kVerbose, "Server::SendResends Client: {} Slot: {} Coord: ({},{}) AckFloor: {} CurrentTick: {} Gap: {}", rClient.iClientId, i, coordinate.iQ, coordinate.iR, rAcknowledgmentState.iAcknowledgmentFloor, iTick, iAcknowledgmentGap);
		}

		if (rAcknowledgmentState.uiReceivedBitfieldLow == 0 && rAcknowledgmentState.uiReceivedBitfieldHigh == 0)
		{
			UpdateResendLogState(rClient, i, 0, coordinate);
			continue;
		}
		int64_t iScanLimit = (rAcknowledgmentState.uiReceivedBitfieldHigh != 0)
			? std::max(static_cast<int64_t>(std::bit_width(rAcknowledgmentState.uiReceivedBitfieldLow)), 64 + static_cast<int64_t>(std::bit_width(rAcknowledgmentState.uiReceivedBitfieldHigh)))
			: static_cast<int64_t>(std::bit_width(rAcknowledgmentState.uiReceivedBitfieldLow));

		int64_t iSlotResendCount = 0;
		for (int64_t j = 0; j < iScanLimit && iSlotResendCount < kiMaximumResendFrames; ++j)
		{
			bool bReceived = (j < 64) ? (rAcknowledgmentState.uiReceivedBitfieldLow & (1ui64 << j)) != 0 : (rAcknowledgmentState.uiReceivedBitfieldHigh & (1ui64 << (j - 64))) != 0;
			if (bReceived)
			{
				continue;
			}

			int64_t iMissingFrame = rAcknowledgmentState.iAcknowledgmentFloor + 1 + j;
			if (iMissingFrame >= iTick)
			{
				break;
			}

			int64_t iRingIndex = iMissingFrame % kiNetworkBufferSize;
			// Bypass cooldown once remaining receive-window ticks no longer cover a cooldown plus a max catch-up update.
			int64_t iRemainingWindowTicks = (iMissingFrame - 1 + kiNetworkBufferSize) - iTick;
			if (iRemainingWindowTicks > iCooldownTicks + game::kiMaximumAccumulatorTicks && rSlot.piLastResentFrame[iRingIndex] == iMissingFrame && (iTick - rSlot.piLastResentTick[iRingIndex]) < iCooldownTicks)
			{
				continue;
			}

			const PerCoordBufferedFrame* pBuffered = FindBufferedFrame(coordinate, iMissingFrame);
			if (pBuffered == nullptr)
			{
				LOG(kNetwork, kVerbose, "Server::SendResends Evicted frame Client: {} Slot: {} Coord: ({},{}) MissingTick: {} LatestBuffered: {}", rClient.iClientId, i, coordinate.iQ, coordinate.iR, iMissingFrame, miLatestBufferedTick);
				continue;
			}

			SendBufferedFramePacket(rClient, PacketType::kServerCoordinateResend, i, *pBuffered);
			rSlot.piLastResentFrame[iRingIndex] = iMissingFrame;
			rSlot.piLastResentTick[iRingIndex] = iTick;
			++iSlotResendCount;
		}

		UpdateResendLogState(rClient, i, iSlotResendCount, coordinate);
	}
}

void ServerBufferedFrames::UpdateResendLogState(ClientConnection& rClient, int64_t iSlot, int64_t iSlotResendCount, GridCoord coordinate)
{
	static constexpr int64_t kiResendLogCooldownTicks = 64;

	bool bWasResending = rClient.slots.at(iSlot).iPreviousResendCount > 0;
	bool bIsResending = iSlotResendCount > 0;

	if (rClient.slots.at(iSlot).iResendLogCooldown > 0)
	{
		--rClient.slots.at(iSlot).iResendLogCooldown;
	}

	if (bWasResending != bIsResending && rClient.slots.at(iSlot).iResendLogCooldown <= 0)
	{
		LOG(kNetwork, kVerbose, "Server::SendResends Client: {} Slot: {} Coord: ({},{}) Count: {}", rClient.iClientId, iSlot, coordinate.iQ, coordinate.iR, iSlotResendCount);
		rClient.slots.at(iSlot).iResendLogCooldown = kiResendLogCooldownTicks;
	}
	rClient.slots.at(iSlot).iPreviousResendCount = iSlotResendCount;
}

void ServerBufferedFrames::ApplyAckStream(ClientConnection& rClient, const NetworkMessages::ClientAckStreamMessage& rMessage)
{
	int64_t iFloorAdvanceCount = 0;
	for (int64_t i = 0; i < rMessage.uiSlotCount; ++i)
	{
		const NetworkMessages::AckStreamEntry& rEntry = rMessage.pEntries[i];
		int64_t iSlotIndex = rEntry.uiSlotIndex;
		int64_t iSlotEpoch = rEntry.uiEpoch;
		int64_t iSlotAcknowledgementFloor = rEntry.iAckFloor;
		uint64_t uiSlotBitfieldLow = rEntry.uiReceivedBitfieldLow;
		uint64_t uiSlotBitfieldHigh = rEntry.uiReceivedBitfieldHigh;

		if (!(iSlotIndex < std::ssize(rClient.slots) && (rClient.slots.at(static_cast<size_t>(iSlotIndex)).subscription.flags & SubscriptionFlags::kActive)))
		{
			continue;
		}

		ClientConnection::SlotState& rSlot = rClient.slots.at(static_cast<size_t>(iSlotIndex));

		// Adopting a full state re-baselines the client's floor to that full state's tick, so the floor legitimately
		// moves backward when the client had already received later ticks. Admit exactly that regression, never below
		// the tick whose authoritative state the client now holds. The acks the client sent before it adopted still
		// carry higher floors and satisfy the monotonic floor guard, so they cannot consume a backward target. A held
		// restart target is consumed when an accepted ACK crosses it; a backward target is consumed by the bounded
		// regression.
		bool bFullStateRebaseline = rSlot.iPendingFullStateTick >= 0 && miLatestBufferedTick - rSlot.iPendingFullStateTick <= kiPendingFullStateWindowTicks && iSlotAcknowledgementFloor < rSlot.ack.iAcknowledgmentFloor && iSlotAcknowledgementFloor >= rSlot.iPendingFullStateTick;

		if (iSlotEpoch == rSlot.ack.uiEpoch && (iSlotAcknowledgementFloor >= rSlot.ack.iAcknowledgmentFloor || bFullStateRebaseline))
		{
			// Prevent future ACK floors: clamp to the later of the latest buffered tick and the slot's own floor, which
			// is its full state's tick when nothing has been buffered since a load
			iSlotAcknowledgementFloor = std::min(iSlotAcknowledgementFloor, std::max(miLatestBufferedTick, rSlot.ack.iAcknowledgmentFloor));
			AckState& rAcknowledgementState = rSlot.ack;
			bool bFullStateAcknowledgement = bFullStateRebaseline || (rSlot.bHoldUpdatesUntilFullStateAck && rSlot.iPendingFullStateTick >= 0 && rAcknowledgementState.iAcknowledgmentFloor < rSlot.iPendingFullStateTick && iSlotAcknowledgementFloor >= rSlot.iPendingFullStateTick);
			if (bFullStateRebaseline)
			{
				LOG(kNetwork, kDebug, "Server::ClientAckStream Full-state floor re-baseline Client: {} Slot: {} Floor: {} -> {} FullStateTick: {}", rClient.iClientId, iSlotIndex, rAcknowledgementState.iAcknowledgmentFloor, iSlotAcknowledgementFloor, rSlot.iPendingFullStateTick);
			}
			if (iSlotAcknowledgementFloor == rAcknowledgementState.iAcknowledgmentFloor)
			{
				rAcknowledgementState.uiReceivedBitfieldLow |= uiSlotBitfieldLow;
				rAcknowledgementState.uiReceivedBitfieldHigh |= uiSlotBitfieldHigh;
			}
			else
			{
				++iFloorAdvanceCount;
				rAcknowledgementState.iAcknowledgmentFloor = iSlotAcknowledgementFloor;
				rAcknowledgementState.uiReceivedBitfieldLow = uiSlotBitfieldLow;
				rAcknowledgementState.uiReceivedBitfieldHigh = uiSlotBitfieldHigh;
			}
			if (bFullStateAcknowledgement)
			{
				bool bReleasedHold = rSlot.bHoldUpdatesUntilFullStateAck;
				rSlot.iPendingFullStateTick = -1;
				rSlot.bHoldUpdatesUntilFullStateAck = false;
				rSlot.ResetResendCooldown();

				// SendUpdate skipped every tick buffered while held, and SendResends returns at most kiMaximumResendFrames
				// per call, too slowly for a stalled client to stay within its kiNetworkBufferSize gap limit. Resend them
				// once here, capped at kiNetworkBufferSize; SendResends recovers any that are lost. The release ACK's
				// bitfield is always empty, so no tick is skipped as received.
				if (bReleasedHold)
				{
					// Heap: workbuffer Push and ENet packet creation per resend frame
					ScopedSuppressAllocationTracking suppress;

					GridCoord coordinate = rSlot.subscription.coordinate;
					int64_t iLastHeldTick = std::min(miLatestBufferedTick, iSlotAcknowledgementFloor + kiNetworkBufferSize);
					for (int64_t j = iSlotAcknowledgementFloor + 1; j <= iLastHeldTick; ++j)
					{
						const PerCoordBufferedFrame* pBuffered = FindBufferedFrame(coordinate, j);
						if (pBuffered == nullptr)
						{
							continue;
						}

						SendBufferedFramePacket(rClient, PacketType::kServerCoordinateResend, iSlotIndex, *pBuffered);
					}
				}
			}
		}
		else if (iSlotEpoch != rSlot.ack.uiEpoch)
		{
			LOG(kNetwork, kVerbose, "Server::ClientAckStream EpochMismatch Client: {} Slot: {} ClientEpoch: {} ServerEpoch: {}", rClient.iClientId, iSlotIndex, iSlotEpoch, rSlot.ack.uiEpoch);
		}
	}

	if (iFloorAdvanceCount > 0)
	{
		if (rClient.iConsecutiveZeroAdvanceAcks >= kiFloorStallLogThreshold)
		{
			LOG(kNetwork, kVerbose, "Server::ClientAckStream FloorStallResolved Client: {} PeakStalledAcks: {} Slots: {}", rClient.iClientId, rClient.iConsecutiveZeroAdvanceAcks, rMessage.uiSlotCount);
		}
		rClient.iConsecutiveZeroAdvanceAcks = 0;
	}
	else if (rMessage.uiSlotCount > 0)
	{
		++rClient.iConsecutiveZeroAdvanceAcks;
	}

	// Pipeline RTT: store the client timestamp for echo in SendUpdate. It only increases, because
	// Client::ServerCoordinateUpdateOrResend uses an echo only when it is newer than the last one it used.
	int64_t iClientTimestampNanoseconds = rMessage.iTimestampNanoseconds;
	if (iClientTimestampNanoseconds > rClient.iClientTimestampNanoseconds)
	{
		rClient.iClientTimestampNanoseconds = iClientTimestampNanoseconds;
	}
}

void ServerBufferedFrames::SendDebugFrame(ENetPeer* pPeer, int64_t iTick, GridCoord coordinate)
{
	if constexpr (kbDesynchronizationDebugFrames)
	{
		LOG(kNetwork, kError, "Server::ClientDebugFrameRequest Frame: {} Grid: ({},{})", iTick, coordinate.iQ, coordinate.iR);
		ScopedLogIndent scopedLogIndent;

		const BufferedFullFrame* pBuffered = nullptr;
		for (const BufferedFullFrame& rBuffered : mBufferedFullFrames)
		{
			if (rBuffered.iTick == iTick)
			{
				pBuffered = &rBuffered;
				break;
			}
		}

		if (pBuffered == nullptr)
		{
			LOG(kNetwork, kError, "Server::ClientDebugFrameRequest Frame {} not found in buffer", iTick);
			return;
		}

		auto it = pBuffered->serializedFrames.find(coordinate);
		if (it == pBuffered->serializedFrames.end())
		{
			LOG(kNetwork, kError, "Server::ClientDebugFrameRequest Frame: {} Coord: ({},{}) not found", iTick, coordinate.iQ, coordinate.iR);
			return;
		}

		const std::string& rFrameData = it->second;

		// Heap: compression buffer may grow when LZ4 expansion bound exceeds current capacity
		ScopedSuppressAllocationTracking suppress;

		// LZ4 compress (reuse persistent compression buffer)
		int64_t iCompressedSize = CompressToBuffer(std::span<const char>(rFrameData.data(), rFrameData.size()));

		common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
		common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();

		NetworkMessages::ServerDebugFrameMessage response
		{
			.iTick = iTick,
			.coord = coordinate,
			.iUncompressedSize = static_cast<int32_t>(rFrameData.size()),
			.compressedPayload = {.puiData = mCompressionBuffer.data(), .iSize = static_cast<int32_t>(iCompressedSize)},
		};
		NetworkMessages::Write(rWorkbuffer, response);

		NetworkManager::SendPacket(pPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
	}
}

} // namespace engine

#endif // BT_SERVER
