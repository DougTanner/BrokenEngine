#include "Pch.h"

#include "Network/Client/Client.h"

#if defined(BT_CLIENT)

#include "File/PackChunks.h"
#include "Frame/CellStaticData.h"
#include "Network/Client/ClientSessionRuntime.h"
#include "Network/NetworkCursor.h"

#include "Network/GamePacketType.h"
#include "Game.h"

namespace engine
{

Client::Client(const char* pcServerAddress, int64_t iPort)
: common::Singleton<Client>(gpClient, this)
{
	ScopedSuppressAllocationTracking suppress;

	mReceivedCoordinateUpdates.resize(kiCoordinateSlots);
	mSubscriptions.mCoordinateSlots.resize(kiCoordinateSlots);
	mStatusChangeScratch.resize(kiMaximumStatusChangesPerCell);
	ENetAddress localAddress {};
	localAddress.host = htonl(INADDR_LOOPBACK);
	// Heap: ENet allocates host data internally
	mpHost = enet_host_create((gLaunchOptions.flags & LaunchOptionFlags::kLoopbackOnly) ? &localAddress : nullptr, 1, static_cast<size_t>(NetworkManager::kiChannelCount), 0, 0);
	if (mpHost == nullptr)
	{
		LOG(kNetwork, kWarning, "Client::Client enet_host_create failed");
		return;
	}
	mpHost->checksum = enet_crc32;
	// 1MB send/receive buffers to handle bursty packet traffic
	enet_socket_set_option(mpHost->socket, ENET_SOCKOPT_SNDBUF, 1'024 * 1'024);
	enet_socket_set_option(mpHost->socket, ENET_SOCKOPT_RCVBUF, 1'024 * 1'024);

	ENetAddress address {};
	enet_address_set_host(&address, pcServerAddress);
	address.port = static_cast<uint16_t>(iPort);

	// Heap: ENet allocates peer data internally
	mpServerPeer = enet_host_connect(mpHost, &address, static_cast<size_t>(NetworkManager::kiChannelCount), 0);
}

Client::~Client()
{
	if (mStateFlags & ClientStateFlags::kConnected)
	{
		enet_peer_disconnect(mpServerPeer, 0);

		// Allow time for disconnect to be sent
		ENetEvent event {};
		// Heap: ENet service polls and may allocate event packets during disconnect drain
		ScopedSuppressAllocationTracking suppress;
		while (enet_host_service(mpHost, &event, 100) > 0)
		{
			if (event.type == ENET_EVENT_TYPE_DISCONNECT)
			{
				break;
			}
			if (event.type == ENET_EVENT_TYPE_RECEIVE)
			{
				enet_packet_destroy(event.packet);
			}
		}
	}

	if (mpHost != nullptr)
	{
		// Heap: ENet destroys host data internally
		ScopedSuppressAllocationTracking suppress;
		enet_host_destroy(mpHost);
	}
}

void Client::ResetAllSlots()
{
	mSubscriptions.Reset();
}

void Client::Poll(const NetworkTimeState& rTimeState)
{
	ASSERT(common::gpMultithreading->IsMainThread());
	mTimeState = rTimeState;

	if (mpHost == nullptr)
	{
		return;
	}

	for (std::vector<ReceivedCoordUpdate>& rSlotUpdates : mReceivedCoordinateUpdates)
	{
		rSlotUpdates.clear();
	}
	mReceivedFullStates.clear();
	mReceivedStaticData.clear();
	mReceivedGamePackets.clear();
	mReceivedOwnedEntityEvents.clear();

	ENetEvent event {};
	while (enet_host_service(mpHost, &event, 0) > 0)
	{
		switch (event.type)
		{
			case ENET_EVENT_TYPE_CONNECT:
			{
				LOG(kNetwork, kInfo, "Client::Poll ENET_EVENT_TYPE_CONNECT");
				mStateFlags.Set(ClientStateFlags::kConnected);
				// Disable ENet peer throttle to prevent unreliable packet drops during reconciliation stalls
				enet_peer_throttle_configure(mpServerPeer, UINT32_MAX, 0, 0);
				break;
			}
			case ENET_EVENT_TYPE_DISCONNECT:
				if constexpr (keNetworkSimulation != engine::NetworkSimulationLevel::kDisabled)
				{
					// ENet can acknowledge a reliable rejection before the simulated receive delay releases it.
					// Deliver that rejection before the disconnect tears down the session and its delay queue. Take the
					// last response: a login replaced right away has its rejection queued behind its acceptance.
					auto it = std::find_if(mDelayedPackets.rbegin(), mDelayedPackets.rend(), [](const DelayedPacket& rPacket)
					{
						return static_cast<PacketType>(rPacket.data.at(0)) == PacketType::kServerConnectionResponse;
					});
					if (it != mDelayedPackets.rend())
					{
						Receive(it->data);
					}
					mDelayedPackets.clear();
				}
				mStateFlags.Set(ClientStateFlags::kConnected, false);
				mStateFlags.Set(ClientStateFlags::kConnectionAccepted, false);
				mStateFlags.Set(ClientStateFlags::kDisconnectedEvent);
				mpServerPeer = nullptr;
				LOG(kNetwork, kInfo, "ENET_EVENT_TYPE_DISCONNECT");
				break;
			case ENET_EVENT_TYPE_RECEIVE:
				DispatchIncoming(event, rTimeState.bFastForward);
				break;
			case ENET_EVENT_TYPE_NONE:
				break;
		}
	}

	// Process delayed packets whose release time has passed (or flush all when bypassing simulation)
	if constexpr (keNetworkSimulation != engine::NetworkSimulationLevel::kDisabled)
	{
		NetworkSimulation::ProcessOrFlush(mDelayedPackets, rTimeState.bFastForward, [this](const DelayedPacket& rPacket)
		{
			Receive(rPacket.data);
		});
	}

	uint32_t uiReceivedData = mpHost->totalReceivedData;
	uint32_t uiSentData = mpHost->totalSentData;
	mBytesInPerSecond.Set(static_cast<int64_t>(uiReceivedData - muiPreviousReceivedData));
	mBytesOutPerSecond.Set(static_cast<int64_t>(uiSentData - muiPreviousSentData));
	muiPreviousReceivedData = uiReceivedData;
	muiPreviousSentData = uiSentData;
}

void Client::DispatchIncoming(ENetEvent& rEvent, bool bFastForward)
{
	if constexpr (keNetworkSimulation != engine::NetworkSimulationLevel::kDisabled)
	{
		static constexpr NetworkSimulationConfig kSimulationConfiguration = GetNetworkSimulationConfiguration(keNetworkSimulation);
		NetworkSimulation::DispatchOrEnqueue(mDelayedPackets, mNetworkSimulationState, kSimulationConfiguration, bFastForward, rEvent, [this](ENetEvent& rInner)
		{
			Receive(rInner);
		});
	}
	else
	{
		Receive(rEvent);
		enet_packet_destroy(rEvent.packet);
	}
}

void Client::Receive(ENetEvent& rEvent)
{
	Receive(std::span<const uint8_t>(rEvent.packet->data, rEvent.packet->dataLength));
}

void Client::Receive(std::span<const uint8_t> packetData)
{
	if (packetData.size() < 1)
	{
		return;
	}

	PacketType eType = static_cast<PacketType>(packetData[0]);

	try
	{
		switch (eType)
		{
			case PacketType::kServerCoordinateFullState:
				ServerCoordinateFullState(packetData);
				break;
			case PacketType::kServerCoordinateStaticData:
				ServerCoordinateStaticData(packetData);
				break;
			case PacketType::kServerCoordinateUpdate:
				ServerCoordinateUpdateOrResend(packetData, true);
				break;
			case PacketType::kServerCoordinateResend:
				ServerCoordinateUpdateOrResend(packetData, false);
				break;
			case PacketType::kServerDebugFrame:
				ServerDebugFrame(packetData);
				break;
			case PacketType::kServerConnectionResponse:
				ServerConnectionResponse(packetData);
				break;
			case PacketType::kServerChallenge:
			{
				NetworkMessages::ServerChallengeMessage message {};
				NetworkMessages::Read(packetData, message);
				SendHello(message.nonce);
				break;
			}
			case PacketType::kServerSubscribeAccept:
				ServerSubscribeAccept(packetData);
				break;
			case PacketType::kServerUnsubscribeAck:
				ServerUnsubscribeAcknowledgement(packetData);
				break;
			case PacketType::kServerLoadNotification:
				ServerLoadNotification(packetData);
				break;
			case PacketType::kServerTimespeedUpdate:
				ServerTimespeedUpdate(packetData);
				break;
			case PacketType::kServerChat:
				ServerChat(packetData);
				break;
			case PacketType::kServerPlayerName:
				ServerPlayerName(packetData);
				break;
			case PacketType::kServerOwnedEntityState:
				ServerOwnedEntityState(packetData);
				break;
			default:
				if (static_cast<uint8_t>(eType) >= static_cast<uint8_t>(PacketType::kGamePacketStart))
				{
					ScopedSuppressAllocationTracking suppress;
					// Heap: raw game packet buffer grows on game-specific packets
					mReceivedGamePackets.emplace_back(packetData[0], std::vector<uint8_t>(packetData.begin() + 1, packetData.end()));
				}
				break;
		}
	}
	// The client trusts its server, so a shared reader throwing std::ios_base::failure here means server bytes the
	// client cannot decode, and it cannot keep playing against them — assert so the crash report names the reader.
	// The std::exception catch below is log-and-continue, so an ordinary local failure (bad_alloc, .at(), file I/O
	// beneath a handler) is never blamed on the peer.
	catch (const std::ios_base::failure& rException)
	{
		LOG(kNetwork, kError, "Client::Receive dropped corrupt packet (type {}): {}", static_cast<uint8_t>(eType), rException.what());
		ASSERT(false);
	}
	catch (const std::exception& rException)
	{
		LOG(kNetwork, kWarning, "Client::Receive dropped packet after local failure (type {}): {}", static_cast<uint8_t>(eType), rException.what());
	}
}

bool Client::IsDuplicateReceivedTick(int64_t iSlot, int64_t iTick) const
{
	const AckState& rAcknowledgementState = mSubscriptions.mCoordinateSlots.at(iSlot).acknowledgementState;
	if (iTick <= rAcknowledgementState.iAcknowledgmentFloor)
	{
		return true;
	}

	int64_t iBitIndex = iTick - rAcknowledgementState.iAcknowledgmentFloor - 1;
	if (iBitIndex >= kiNetworkBufferSize)
	{
		return false;
	}

	return (iBitIndex < 64) ? ((rAcknowledgementState.uiReceivedBitfieldLow & (1ui64 << iBitIndex)) != 0) : ((rAcknowledgementState.uiReceivedBitfieldHigh & (1ui64 << (iBitIndex - 64))) != 0);
}

void Client::TrackReceivedTick(int64_t iSlot, int64_t iTick)
{
	AckState& rAcknowledgementState = mSubscriptions.mCoordinateSlots.at(iSlot).acknowledgementState;

	// First frame received, initialize the ACK floor
	if (rAcknowledgementState.iAcknowledgmentFloor < 0)
	{
		rAcknowledgementState.iAcknowledgmentFloor = iTick;
		mFramesReceived.Set(1);
		return;
	}

	int64_t iBitIndex = iTick - rAcknowledgementState.iAcknowledgmentFloor - 1;
	if (iBitIndex >= kiNetworkBufferSize)
	{
		LOG(kNetwork, kWarning, "Client::TrackReceivedTick Too many missing frames, disconnecting Slot: {} Gap: {}", iSlot, iBitIndex + 1);
		mStateFlags.Set(ClientStateFlags::kDisconnectedEvent);
		return;
	}

	// Mark this frame as received and advance the floor past any contiguous run
	if (iBitIndex < 64)
	{
		rAcknowledgementState.uiReceivedBitfieldLow |= (1ui64 << iBitIndex);
	}
	else
	{
		rAcknowledgementState.uiReceivedBitfieldHigh |= (1ui64 << (iBitIndex - 64));
	}
	mFramesReceived.Set(1);

	int64_t iPreviousFloor = rAcknowledgementState.iAcknowledgmentFloor;
	while ((rAcknowledgementState.uiReceivedBitfieldLow & 1ui64) != 0ui32)
	{
		++rAcknowledgementState.iAcknowledgmentFloor;
		rAcknowledgementState.uiReceivedBitfieldLow >>= 1;
		if ((rAcknowledgementState.uiReceivedBitfieldHigh & 1ui64) != 0ui32)
		{
			rAcknowledgementState.uiReceivedBitfieldLow |= (1ui64 << 63);
		}
		rAcknowledgementState.uiReceivedBitfieldHigh >>= 1;
	}
	if (rAcknowledgementState.iAcknowledgmentFloor != iPreviousFloor && rAcknowledgementState.iAcknowledgmentFloor - iPreviousFloor > 50)
	{
		LOG(kNetwork, kVerbose, "Client::TrackReceivedTick FloorAdvance Slot: {} Floor: {} -> {} Delta: {}", iSlot, iPreviousFloor, rAcknowledgementState.iAcknowledgmentFloor, rAcknowledgementState.iAcknowledgmentFloor - iPreviousFloor);
	}
}

void Client::Flush()
{
	if (mpHost == nullptr)
	{
		return;
	}
	enet_host_flush(mpHost);
}

std::chrono::steady_clock::time_point Client::ServerRunningNow() const
{
	std::chrono::steady_clock::time_point referenceTime = (mStateFlags & ClientStateFlags::kServerPaused) ? mServerPauseStartTime : std::chrono::steady_clock::now();
	return referenceTime - mTotalServerPausedDuration;
}

void Client::Disconnect()
{
	if (mStateFlags & ClientStateFlags::kConnected)
	{
		// Heap: ENet may queue a peer disconnect packet
		ScopedSuppressAllocationTracking suppress;
		enet_peer_disconnect(mpServerPeer, 0);
		mStateFlags.Set(ClientStateFlags::kConnected, false);
		mStateFlags.Set(ClientStateFlags::kConnectionAccepted, false);
	}
}

void Client::SendCrashReport(std::span<const uint8_t> report, ENetPacketFreeCallback pFreeCallback)
{
	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientCrashReportMessage message {.report = {.puiData = report.data(), .iSize = static_cast<int32_t>(std::ssize(report))}};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE, pFreeCallback);
	mStateFlags.Set(ClientStateFlags::kCrashReportSent);
}

void Client::UploadCrashReport(std::span<const uint8_t> report, ENetPacketFreeCallback pFreeCallback)
{
	SendCrashReport(report, pFreeCallback);

	// Heap: ENet queues the disconnect and allocates event packets while servicing.
	ScopedSuppressAllocationTracking suppress;

	// Deferred, not enet_peer_disconnect, which would discard the queued report; ENet sends the disconnect only after
	// the server acknowledges every reliable command.
	enet_peer_disconnect_later(mpServerPeer, 0);

	std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + 5s;
	ENetEvent event {};
	for (std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now(); now < deadline; now = std::chrono::steady_clock::now())
	{
		int64_t iWaitMilliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
		int64_t iServiceResult = enet_host_service(mpHost, &event, static_cast<enet_uint32>(iWaitMilliseconds));
		if (iServiceResult < 0)
		{
			return;
		}
		if (event.type == ENET_EVENT_TYPE_RECEIVE)
		{
			enet_packet_destroy(event.packet);
		}
		else if (event.type == ENET_EVENT_TYPE_DISCONNECT)
		{
			// Same peer state Poll leaves after a disconnect, so ~Client skips its disconnect drain.
			mStateFlags.Set(ClientStateFlags::kConnected, false);
			mStateFlags.Set(ClientStateFlags::kConnectionAccepted, false);
			mpServerPeer = nullptr;
			return;
		}
	}
}

static std::unique_ptr<game::Frame> DecompressAndReadFrame(int64_t iUncompressedSize, const NetworkMessages::PacketPayload& rCompressedPayload)
{
	std::string decompressed(static_cast<size_t>(iUncompressedSize), '\0');
	LZ4_decompress_safe(reinterpret_cast<const char*>(rCompressedPayload.puiData), decompressed.data(), rCompressedPayload.iSize, static_cast<int>(iUncompressedSize));

	std::istringstream frameStream(std::move(decompressed), std::ios::binary);
	std::unique_ptr<game::Frame> pFrame = std::make_unique<game::Frame>();
	pFrame->ServerRead(frameStream);
	return pFrame;
}

std::optional<int64_t> Client::DrainLoadNotification()
{
	if (!(mStateFlags & ClientStateFlags::kLoadNotificationReceived))
	{
		return std::nullopt;
	}
	mStateFlags.Set(ClientStateFlags::kLoadNotificationReceived, false);
	std::optional<int64_t> optionalLoadGeneration = mOptionalPendingLoadGeneration;
	mOptionalPendingLoadGeneration.reset();
	return optionalLoadGeneration;
}

void Client::ServerCoordinateFullState(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerCoordFullStateMessage message {};
	NetworkMessages::Read(packetData, message);
	if (message.uiLoadGeneration != miCommittedLoadGeneration)
	{
		LOG(kNetwork, kWarning, "Client::ServerCoordFullState Dropped mismatched load generation Packet: {} Current: {}", message.uiLoadGeneration, miCommittedLoadGeneration);
		return;
	}

	int64_t iSlotIndex = message.uiSlotIndex;
	int64_t iEpoch = message.uiEpoch;
	int64_t iTick = message.iTick;
	GridCoord coord = message.coord;

	LOG(kNetwork, kVerbose, "Client::ServerCoordFullState Frame: {} Slot: {} Coord: ({},{})", iTick, iSlotIndex, coord.iQ, coord.iR);
	ScopedLogIndent scopedLogIndent;

	ScopedSuppressAllocationTracking suppress;

	ClientCoordSlot& rSlot = mSubscriptions.mCoordinateSlots.at(static_cast<size_t>(iSlotIndex));
	ClientSubscriptions::FullStateFlags_t actions = mSubscriptions.ClassifyFullState(iSlotIndex, iEpoch, coord);

	if (actions & ClientSubscriptions::FullStateFlags::kRejectAsGhost)
	{
		common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
		common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
		NetworkMessages::ClientUnsubscribeMessage unsubscribe {.uiSlotIndex = static_cast<uint8_t>(iSlotIndex), .uiEpoch = static_cast<uint16_t>(iEpoch)};
		NetworkMessages::Write(rWorkbuffer, unsubscribe);
		NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
		LOG(kNetwork, kVerbose, "Client::ServerCoordFullState coord mismatch, sent unsubscribe for ghost Slot: {} Coord: ({},{}) SlotCoord: ({},{})", iSlotIndex, coord.iQ, coord.iR, rSlot.coordinate.iQ, rSlot.coordinate.iR);
		// Retire the ghost's epoch on a slot with no server-assigned epoch so its late accept is dropped
		bool bHasNoAssignedEpoch = rSlot.eState == CoordSubscriptionState::kUnsubscribed;
		if (bHasNoAssignedEpoch && static_cast<int16_t>(iEpoch - rSlot.acknowledgementState.uiEpoch) > 0)
		{
			rSlot.acknowledgementState.uiEpoch = static_cast<uint16_t>(iEpoch);
		}
		return;
	}

	if (!(actions & ClientSubscriptions::FullStateFlags::kCommit))
	{
		return;
	}

	std::unique_ptr<game::Frame> pFrame = DecompressAndReadFrame(message.iUncompressedSize, message.compressedPayload);

	if (actions & ClientSubscriptions::FullStateFlags::kAdoptCoordinate)
	{
		rSlot.coordinate = coord;
	}

	ReceivedCoordFullState fullState {};
	fullState.identity = {.coordinate = coord, .iSlot = iSlotIndex, .iEpoch = iEpoch, .iLoadGeneration = message.uiLoadGeneration};
	fullState.iTick = iTick;
	fullState.pFrame = std::move(pFrame);

	// Heap: received full states vector grows on new cell data
	mReceivedFullStates.push_back(std::move(fullState));

	rSlot.acknowledgementState.iAcknowledgmentFloor = iTick;
	rSlot.acknowledgementState.uiReceivedBitfieldLow = 0;
	rSlot.acknowledgementState.uiReceivedBitfieldHigh = 0;
	rSlot.acknowledgementState.uiEpoch = static_cast<uint16_t>(iEpoch);
	rSlot.eState = CoordSubscriptionState::kActive;
	rSlot.transitionStartTime = {};
}

void Client::ServerCoordinateStaticData(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerCoordStaticDataMessage message {};
	NetworkMessages::Read(packetData, message);
	if (message.uiLoadGeneration != miCommittedLoadGeneration)
	{
		LOG(kNetwork, kWarning, "Client::ServerCoordStaticData Dropped mismatched load generation Packet: {} Current: {}", message.uiLoadGeneration, miCommittedLoadGeneration);
		return;
	}

	int64_t iSlotIndex = message.uiSlotIndex;
	int64_t iEpoch = message.uiEpoch;
	GridCoord coord = message.coord;

	const ClientCoordSlot& rSlot = mSubscriptions.mCoordinateSlots.at(static_cast<size_t>(iSlotIndex));
	// Before the accept (this lane can overtake it and the unsubscribe ACK), a kUnsubscribed or reallocated kUnsubscribing
	// slot admits only a coord with a live subscribe request
	bool bAwaitingAccept = (rSlot.eState == CoordSubscriptionState::kUnsubscribed || rSlot.eState == CoordSubscriptionState::kUnsubscribing) && mSubscriptions.mSubscribeRequests.IsLive(coord);
	if (rSlot.eState != CoordSubscriptionState::kWaitingFullState && !bAwaitingAccept)
	{
		return;
	}

	// Stale static data from a previous subscription to a different coord (recycled slot) — silently drop (the full-state path owns ghost unsubscribe)
	if (rSlot.eState == CoordSubscriptionState::kWaitingFullState && rSlot.coordinate != coord)
	{
		return;
	}
	// Epoch guard: SubscribeAccept set the epoch
	if (rSlot.eState == CoordSubscriptionState::kWaitingFullState && iEpoch != rSlot.acknowledgementState.uiEpoch)
	{
		return;
	}
	// The other admitted states hold no epoch for this subscription, so they are guarded by the retained epoch instead
	if (rSlot.eState != CoordSubscriptionState::kWaitingFullState && mSubscriptions.IsStaleRetainedEpoch(iSlotIndex, iEpoch, coord))
	{
		return;
	}

	ScopedSuppressAllocationTracking suppress;

	std::string staticBytes;
	if (message.uiDecodedSize != 0)
	{
		staticBytes.resize(static_cast<size_t>(message.uiDecodedSize));
		int64_t iDecodedSize = LZ4_decompress_safe(reinterpret_cast<const char*>(message.staticData.puiData), staticBytes.data(), message.staticData.iSize, static_cast<int>(message.uiDecodedSize));
		ASSERT(std::cmp_equal(iDecodedSize, message.uiDecodedSize));
	}
	else
	{
		staticBytes.assign(reinterpret_cast<const char*>(message.staticData.puiData), message.staticData.iSize);
	}
	std::istringstream staticStream(std::move(staticBytes), std::ios::binary);

	ReceivedStaticData received {};
	received.identity = {.coordinate = coord, .iSlot = iSlotIndex, .iEpoch = iEpoch, .iLoadGeneration = message.uiLoadGeneration};
	ReadNavigationData(staticStream, received.navigationData);

	// Heap: received static data vector grows on new subscription
	mReceivedStaticData.push_back(std::move(received));
}

void Client::ServerCoordinateUpdateOrResend(std::span<const uint8_t> packetData, bool bProcessRoundTripTime)
{
	auto Receive = [this, bProcessRoundTripTime](const NetworkMessages::CoordUpdateFields& rMessage)
	{
		if (rMessage.uiLoadGeneration != miCommittedLoadGeneration)
		{
			LOG(kNetwork, kWarning, "Client::ServerCoordUpdateOrResend Dropped mismatched load generation Packet: {} Current: {}", rMessage.uiLoadGeneration, miCommittedLoadGeneration);
			return;
		}
		// Pipeline RTT: read echoed client timestamp (monotonic guard prevents duplicate processing during multi-frame ticks)
		if (bProcessRoundTripTime && rMessage.iEchoedTimestampNanoseconds > 0 && rMessage.iEchoedTimestampNanoseconds > miLastEchoedTimestampNanoseconds)
		{
			miLastEchoedTimestampNanoseconds = rMessage.iEchoedTimestampNanoseconds;
			int64_t iNowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
			int64_t iRttUs = (iNowNs - rMessage.iEchoedTimestampNanoseconds) / 1'000;
			// The echo is this process's own earlier steady_clock reading, so it cannot be in the future.
			ASSERT(iRttUs >= 0);
			mSmoothedPipelineRoundTripTimeMicroseconds = iRttUs;
			mSmoothedPipelineRoundTripTimeMicroseconds.Update();

			std::chrono::steady_clock::time_point now = ServerRunningNow();
			if (mStateFlags & ClientStateFlags::kHasLastUpdateArrival)
			{
				if (mStateFlags & ClientStateFlags::kSkipNextJitterInterval)
				{
					mStateFlags.Set(ClientStateFlags::kSkipNextJitterInterval, false);
				}
				else
				{
					int64_t iIntervalUs = std::chrono::duration_cast<std::chrono::microseconds>(now - mLastUpdateArrival).count();
					// Server broadcast cadence is wall-scaled by the debug timescale; expect the scaled wall interval, not the fixed sim tick period
					int64_t iExpectedMicroseconds = mTimeState.iExpectedUpdateIntervalMicroseconds;
					int64_t iDeviation = std::abs(iIntervalUs - iExpectedMicroseconds);
					mSmoothedJitterMicroseconds = iDeviation;
					mSmoothedJitterMicroseconds.Update();
				}
			}
			mLastUpdateArrival = now;
			mStateFlags.Set(ClientStateFlags::kHasLastUpdateArrival);
		}

		ClientSubscriptions::CoordUpdateFlags_t actions = mSubscriptions.ClassifyCoordinateUpdate(rMessage.uiSlotIndex, rMessage.uiEpoch);
		if (!(actions & ClientSubscriptions::CoordUpdateFlags::kCommit))
		{
			return;
		}

		bool bTrackTick = (actions & ClientSubscriptions::CoordUpdateFlags::kTrackTick) && !(mStateFlags & ClientStateFlags::kDesynchronizationDebugMode);
		if (bTrackTick && IsDuplicateReceivedTick(rMessage.uiSlotIndex, rMessage.iTick))
		{
			return;
		}

		ScopedSuppressAllocationTracking suppress;

		ReceivedCoordUpdate update {};
		update.identity = {.coordinate = mSubscriptions.mCoordinateSlots.at(rMessage.uiSlotIndex).coordinate, .iSlot = rMessage.uiSlotIndex, .iEpoch = rMessage.uiEpoch, .iLoadGeneration = rMessage.uiLoadGeneration};
		update.iTick = rMessage.iTick;
		update.uiSharedCrc = static_cast<common::crc_t>(rMessage.uiSharedCrc);

		if (rMessage.compressedPayload.iSize > 0)
		{
			int64_t iCount = DecompressStatusChangeBatch(std::span<const uint8_t>(rMessage.compressedPayload.puiData, static_cast<size_t>(rMessage.compressedPayload.iSize)), mStatusChangeScratch);
			// Heap: exact-size copy out of the reused decode scratch (starts at kiMaximumStatusChangesPerCell, grows past it), so the
			// buffered update carries no capacity slack
			update.statusChanges.assign(mStatusChangeScratch.begin(), mStatusChangeScratch.begin() + iCount);
		}

		// Heap: received updates vector grows each tick
		mReceivedCoordinateUpdates.at(rMessage.uiSlotIndex).push_back(std::move(update));
		if (bTrackTick)
		{
			TrackReceivedTick(rMessage.uiSlotIndex, rMessage.iTick);
		}
	};

	if (bProcessRoundTripTime)
	{
		NetworkMessages::ServerCoordUpdateMessage message {};
		NetworkMessages::Read(packetData, message);
		Receive(message);
	}
	else
	{
		NetworkMessages::ServerCoordResendMessage message {};
		NetworkMessages::Read(packetData, message);
		Receive(message);
	}
}

void Client::ServerDebugFrame(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerDebugFrameMessage message {};
	NetworkMessages::Read(packetData, message);

	int64_t iTick = message.iTick;
	GridCoord coord = message.coord;
	LOG(kNetwork, kError, "Client::ServerDebugFrame Frame: {} Grid: ({},{})", iTick, coord.iQ, coord.iR);
	ScopedLogIndent scopedLogIndent;

	// Heap: LZ4 decompresses debug frame; Frame allocated on heap
	ScopedSuppressAllocationTracking suppress;

	std::unique_ptr<game::Frame> pFrame = DecompressAndReadFrame(message.iUncompressedSize, message.compressedPayload);

	mpReceivedDebugFrame = std::make_unique<ReceivedDebugFrame>();
	mpReceivedDebugFrame->iTick = iTick;
	mpReceivedDebugFrame->coordinate = coord;
	mpReceivedDebugFrame->pFrame = std::move(pFrame);
}

void Client::ServerConnectionResponse(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerConnectionResponseMessage message {};
	NetworkMessages::Read(packetData, message);

	bool bAccepted = message.uiAccepted != 0;

	if (bAccepted)
	{
		if (mStateFlags & ClientStateFlags::kConnectionAccepted)
		{
			return;
		}
		miCommittedLoadGeneration = message.uiLoadGeneration;
		mStateFlags.Set(ClientStateFlags::kConnectionAccepted);
		if (message.uiDebugInput == 1)
		{
			mStateFlags.Set(ClientStateFlags::kServerDebugInput);
		}
		mStateFlags.Set(ClientStateFlags::kServerReplaying, message.uiReplaying != 0);

		ASSERT(std::ssize(message.playerName) < std::ssize(mpcPlayerName));
		if (!message.playerName.empty())
		{
			std::memcpy(mpcPlayerName, message.playerName.data(), message.playerName.size());
		}
		mpcPlayerName[message.playerName.size()] = '\0';
		LOG(kNetwork, kInfo, "Client GUID assigned: {} {}", message.guid.uiHigh, message.guid.uiLow);

		// Seed smoothed pipeline RTT from game-layer handshake measurement so the value flows through the network sim
		// The server accepts only in reply to the Hello that answers kServerChallenge.
		ASSERT(miHelloSendTimeNanoseconds > 0);
		int64_t iNowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		int64_t iRttUs = (iNowNs - miHelloSendTimeNanoseconds) / 1'000;
		if (iRttUs > 0 && iRttUs < 60'000'000)
		{
			mSmoothedPipelineRoundTripTimeMicroseconds.Seed(iRttUs);
		}
		LOG(kNetwork, kDebug, "Client::ServerConnectionResponse Handshake RTT: {} us", iRttUs);
	}
	else
	{
		int64_t iCopyLength = std::min(std::ssize(message.rejectionMessage), std::ssize(mpcRejectionReason) - 1);
		std::memcpy(mpcRejectionReason, message.rejectionMessage.data(), static_cast<size_t>(iCopyLength));
		mpcRejectionReason[iCopyLength] = '\0';
		LOG(kNetwork, kWarning, "Client::ServerConnectionResponse Rejected: {}", mpcRejectionReason);
	}
}

void Client::ServerSubscribeAccept(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerSubscribeAcceptMessage message {};
	NetworkMessages::Read(packetData, message);
	if (message.uiLoadGeneration != miCommittedLoadGeneration)
	{
		LOG(kNetwork, kWarning, "Client::ServerSubscribeAccept Dropped mismatched load generation Packet: {} Current: {}", message.uiLoadGeneration, miCommittedLoadGeneration);
		return;
	}

	int64_t iSlotIndex = message.uiSlotIndex;
	int64_t iEpoch = message.uiEpoch;
	GridCoord coord = message.coord;

	if (iSlotIndex == kiSubscribeRejectSlot)
	{
		// Server rejected subscription (not adjacent / no free slot)
		mSubscriptions.mSubscribeRequests.TakeAnswer(coord);
		LOG(kNetwork, kWarning, "Client::ServerSubscribeAccept Rejected Coord: ({},{})", coord.iQ, coord.iR);
		return;
	}

	// This accept answers the coord's oldest request; a cancelled or missing one makes a heal or commit unsubscribe
	bool bLive = mSubscriptions.mSubscribeRequests.TakeAnswer(coord);
	ClientCoordSlot& rSlot = mSubscriptions.mCoordinateSlots.at(static_cast<size_t>(iSlotIndex));
	ClientSubscriptions::SubscribeAcceptFlags_t actions = mSubscriptions.ClassifySubscribeAccept(iSlotIndex, iEpoch, coord);

	if (actions & ClientSubscriptions::SubscribeAcceptFlags::kRejectGhost)
	{
		LOG(kNetwork, kVerbose, "Client::ServerSubscribeAccept Ignoring Slot: {} Coord: ({},{}) SlotCoord: ({},{}) State: {}", iSlotIndex, coord.iQ, coord.iR, rSlot.coordinate.iQ, rSlot.coordinate.iR, static_cast<int>(rSlot.eState));
		common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
		common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
		NetworkMessages::ClientUnsubscribeMessage unsubscribe {.uiSlotIndex = static_cast<uint8_t>(iSlotIndex), .uiEpoch = static_cast<uint16_t>(iEpoch)};
		NetworkMessages::Write(rWorkbuffer, unsubscribe);
		NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
		LOG(kNetwork, kVerbose, "Client::ServerSubscribeAccept sent unsubscribe for ghost Slot: {} Coord: ({},{})", iSlotIndex, coord.iQ, coord.iR);
		return;
	}

	if (actions & ClientSubscriptions::SubscribeAcceptFlags::kHealEpoch)
	{
		rSlot.acknowledgementState.uiEpoch = static_cast<uint16_t>(iEpoch);
		if (!bLive)
		{
			LOG(kNetwork, kVerbose, "Client::ServerSubscribeAccept Healed then cancelled Slot: {} Coord: ({},{})", iSlotIndex, coord.iQ, coord.iR);
			SendUnsubscribe(iSlotIndex);
		}
		else
		{
			LOG(kNetwork, kVerbose, "Client::ServerSubscribeAccept Healed active slot Slot: {} Coord: ({},{}) Epoch: {}", iSlotIndex, coord.iQ, coord.iR, iEpoch);
		}
		return;
	}

	if (actions & ClientSubscriptions::SubscribeAcceptFlags::kCommitInitialization)
	{
		rSlot.coordinate = coord;
		rSlot.eState = CoordSubscriptionState::kWaitingFullState;
		rSlot.transitionStartTime = std::chrono::steady_clock::now();
		rSlot.acknowledgementState.iAcknowledgmentFloor = -1;
		rSlot.acknowledgementState.uiReceivedBitfieldLow = 0;
		rSlot.acknowledgementState.uiReceivedBitfieldHigh = 0;
		rSlot.acknowledgementState.uiEpoch = static_cast<uint16_t>(iEpoch);

		if (!bLive)
		{
			LOG(kNetwork, kDebug, "Client::ServerSubscribeAccept Cancelled Slot: {} Coord: ({},{})", iSlotIndex, coord.iQ, coord.iR);
			SendUnsubscribe(iSlotIndex);
		}
	}
}

void Client::ServerUnsubscribeAcknowledgement(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerUnsubscribeAckMessage message {};
	NetworkMessages::Read(packetData, message);

	int64_t iSlotIndex = message.uiSlotIndex;

	ClientCoordSlot& rSlot = mSubscriptions.mCoordinateSlots.at(static_cast<size_t>(iSlotIndex));
	if (rSlot.eState != CoordSubscriptionState::kUnsubscribing)
	{
		return;
	}

	mSubscriptions.FreeSlot(iSlotIndex);
}

void Client::ServerLoadNotification(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerLoadNotificationMessage message {};
	NetworkMessages::Read(packetData, message);
	if (message.uiLoadGeneration <= miCommittedLoadGeneration)
	{
		return;
	}

	if (!mOptionalPendingLoadGeneration.has_value() || message.uiLoadGeneration > *mOptionalPendingLoadGeneration)
	{
		mOptionalPendingLoadGeneration = message.uiLoadGeneration;
	}

	mReceivedGamePackets.clear();
	mReceivedOwnedEntityEvents.clear();
	mStateFlags.Set(ClientStateFlags::kLoadNotificationReceived);
	mStateFlags.Set(ClientStateFlags::kServerReplaying, message.uiReplaying != 0);
}

void Client::ServerTimespeedUpdate(std::span<const uint8_t> packetData)
{
	// The legitimate server sends its connection response before any timespeed update, so anything
	// arriving earlier is unsolicited and must not reach the time step
	if (!(mStateFlags & ClientStateFlags::kConnectionAccepted))
	{
		return;
	}

	NetworkMessages::ServerTimespeedUpdateMessage message {};
	NetworkMessages::Read(packetData, message);

	LOG(kNetwork, kDebug, "Client::ServerTimespeedUpdate Multiply: {} Divide: {} Paused: {}", message.iMultiply, message.iDivide, message.uiPaused);

	game::gpGame->mTimeStep.SetTimeScale(message.iMultiply, message.iDivide);

	bool bPaused = message.uiPaused != 0;
	bool bWasPaused = mStateFlags & ClientStateFlags::kServerPaused;
	if (bPaused != bWasPaused)
	{
		std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		if (bPaused)
		{
			mServerPauseStartTime = now;
			// A paused server sends no deltas, and a stalled poll can drain pause and unpause together before
			// ServerRunningNow() sees the pause duration. Both flags are needed: a pre-pause delta can still
			// arrive after this message and restart the arrival clock.
			mStateFlags.Set(ClientStateFlags::kHasLastUpdateArrival, false);
			mStateFlags.Set(ClientStateFlags::kSkipNextJitterInterval);
		}
		else
		{
			mTotalServerPausedDuration += now - mServerPauseStartTime;
		}
	}
	mStateFlags.Set(ClientStateFlags::kServerPaused, bPaused);
	game::gpGame->SetPaused(bPaused);
}

void Client::ServerChat(std::span<const uint8_t> packetData)
{
	if (!(mStateFlags & ClientStateFlags::kConnectionAccepted))
	{
		return;
	}

	NetworkMessages::ServerChatMessage message {};
	NetworkMessages::Read(packetData, message);

	game::gpGame->mChatLog.Append(message.text);
	LOG(kNetwork, kInfo, "Client::ServerChat {}", message.text);
}

void Client::ServerPlayerName(std::span<const uint8_t> packetData)
{
	if (!(mStateFlags & ClientStateFlags::kConnectionAccepted))
	{
		return;
	}

	NetworkMessages::ServerPlayerNameMessage message {};
	NetworkMessages::Read(packetData, message);

	ASSERT(std::ssize(message.name) < std::ssize(mpcPlayerName));
	if (!message.name.empty())
	{
		std::memcpy(mpcPlayerName, message.name.data(), message.name.size());
	}
	mpcPlayerName[message.name.size()] = '\0';
	LOG(kNetwork, kInfo, "Client::ServerPlayerName {}", mpcPlayerName);
}

void Client::ServerOwnedEntityState(std::span<const uint8_t> packetData)
{
	NetworkMessages::ServerOwnedEntityStateMessage message {};
	NetworkMessages::Read(packetData, message);

	// Heap: owned-entity event buffer grows on owned-entity state packets
	ScopedSuppressAllocationTracking suppress;
	mReceivedOwnedEntityEvents.push_back({.eState = static_cast<OwnedEntityState>(message.uiState), .globalId = GlobalId {.iValue = message.iGlobalId}, .coordinate = message.coordinate});
}

bool Client::SendAcknowledgement()
{
	if (!(mStateFlags & ClientStateFlags::kConnected))
	{
		return false;
	}

	// ACKs are sent at most once per simulation-tick interval (1/kiTickRate seconds), independently of render rate.
	// They continue while simulation is paused or stalled so server resends and RTT remain active.
	static constexpr std::chrono::nanoseconds kAckInterval(1'000'000'000 / game::kiTickRate);
	std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	if (now - mLastAcknowledgementSendTime < kAckInterval)
	{
		return false;
	}
	mLastAcknowledgementSendTime = now;

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();

	// Per-slot ACK state for proactive re-sends
	NetworkMessages::AckStreamEntry pEntries[NetworkManager::kiMaximumEnetCoordinateSlots] {};
	int64_t iAckSlotCount = 0;
	for (int64_t i = 0; i < std::ssize(mSubscriptions.mCoordinateSlots); ++i)
	{
		if (mSubscriptions.mCoordinateSlots.at(i).eState == CoordSubscriptionState::kActive)
		{
			pEntries[iAckSlotCount] =
			{
				.uiSlotIndex = static_cast<uint8_t>(i),
				.uiEpoch = mSubscriptions.mCoordinateSlots.at(i).acknowledgementState.uiEpoch,
				.iAckFloor = mSubscriptions.mCoordinateSlots.at(i).acknowledgementState.iAcknowledgmentFloor,
				.uiReceivedBitfieldLow = mSubscriptions.mCoordinateSlots.at(i).acknowledgementState.uiReceivedBitfieldLow,
				.uiReceivedBitfieldHigh = mSubscriptions.mCoordinateSlots.at(i).acknowledgementState.uiReceivedBitfieldHigh,
			};
			++iAckSlotCount;
		}
	}

	// Pipeline RTT: embed client timestamp for server to echo back
	int64_t iTimestampNanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	NetworkMessages::ClientAckStreamMessage message
	{
		.uiSlotCount = static_cast<uint8_t>(iAckSlotCount),
		.pEntries = pEntries,
		.iEntryCapacity = NetworkManager::kiMaximumEnetCoordinateSlots,
		.iTimestampNanoseconds = iTimestampNanoseconds,
	};
	NetworkMessages::Write(rWorkbuffer, message);

	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelUnreliable, rWorkbuffer, 0);
	return true;
}

void Client::SendDesynchronizationReport(int64_t iTick, GridCoord coordinate, common::crc_t uiExpectedCrc, common::crc_t uiActualCrc)
{
	if (!(mStateFlags & ClientStateFlags::kConnected))
	{
		return;
	}

	char pcExpected[20] {};
	char pcActual[20] {};
	LOG(kNetwork, kError, "Client::SendDesyncReport Frame: {} Grid: ({},{}) Expected: {} Actual: {}", iTick, coordinate.iQ, coordinate.iR, common::ToHex(std::span(pcExpected), uiExpectedCrc), common::ToHex(std::span(pcActual), uiActualCrc));

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientDesyncReportMessage message
	{
		.iTick = iTick,
		.coord = coordinate,
		.uiExpectedCrc = static_cast<uint64_t>(uiExpectedCrc),
		.uiActualCrc = static_cast<uint64_t>(uiActualCrc),
	};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
}

void Client::SendDebugFrameRequest(int64_t iTick, GridCoord coordinate)
{
	if (!(mStateFlags & ClientStateFlags::kConnected))
	{
		return;
	}

	LOG(kNetwork, kError, "Client::SendDebugFrameRequest Frame: {} Grid: ({},{})", iTick, coordinate.iQ, coordinate.iR);

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientDebugFrameRequestMessage message {.iTick = iTick, .coord = coordinate};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
}

bool Client::SendSubscribe(GridCoord coordinate)
{
	if (!(mStateFlags & ClientStateFlags::kConnectionAccepted))
	{
		return false;
	}

	// The server picks the slot; the client needs a free slot for each unanswered subscribe request, cancelled ones
	// included, so the unanswered count stays within the slot count and under the server's per-update subscribe cap
	int64_t iFreeSlots = std::ranges::count_if(mSubscriptions.mCoordinateSlots, [](const ClientCoordSlot& rSlot)
	{
		return rSlot.eState == CoordSubscriptionState::kUnsubscribed || rSlot.eState == CoordSubscriptionState::kUnsubscribing;
	});
	if (iFreeSlots <= std::ssize(mSubscriptions.mSubscribeRequests.mRecords))
	{
		return false;
	}
	mSubscriptions.mSubscribeRequests.Add(coordinate);

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientSubscribeMessage message {.uiLoadGeneration = static_cast<uint8_t>(miCommittedLoadGeneration), .coord = coordinate};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);

	return true;
}

void Client::SendUnsubscribe(int64_t iSlot)
{
	if (!(mStateFlags & ClientStateFlags::kConnected))
	{
		return;
	}

	ClientCoordSlot& rSlot = mSubscriptions.mCoordinateSlots.at(iSlot);
	rSlot.eState = CoordSubscriptionState::kUnsubscribing;
	rSlot.transitionStartTime = std::chrono::steady_clock::now();
	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientUnsubscribeMessage message
	{
		.uiSlotIndex = static_cast<uint8_t>(iSlot),
		.uiEpoch = rSlot.acknowledgementState.uiEpoch,
	};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
}

void Client::SendResynchronizationRequest()
{
	if (!(mStateFlags & ClientStateFlags::kConnected))
	{
		return;
	}

	LOG(kNetwork, kError, "Client::SendResyncRequest");

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientResyncRequestMessage message {};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
}

void Client::SendChat(std::string_view text)
{
	if (!(mStateFlags & ClientStateFlags::kConnected))
	{
		return;
	}
	if (!(mStateFlags & ClientStateFlags::kConnectionAccepted))
	{
		return;
	}
	if (!IsValidChatText(text))
	{
		return;
	}

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientChatMessage message {.text = text};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
	// Send the chat message now instead of waiting for the tick-cadence ack flush.
	Flush();
}

void Client::SendPlayerName(std::string_view name)
{
	std::string_view trimmed = TrimPlayerName(name);
	if (!IsValidPlayerName(trimmed))
	{
		return;
	}

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	NetworkMessages::ClientSetPlayerNameMessage message {.name = trimmed};
	NetworkMessages::Write(rWorkbuffer, message);
	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
	Flush();
}

void Client::SendHello(const NetworkMessages::PacketPayload& rNonce)
{
	uint8_t puiPublicKey[NetworkMessages::kiLoginPublicKeySize] {};
	uint8_t puiSignature[NetworkMessages::kiLoginSignatureSize] {};
	if (!SignLogin(rNonce, puiPublicKey, puiSignature))
	{
		// Not an ASSERT: Client::Receive catches exceptions, so mpcRejectionReason is what ends the login.
		std::snprintf(mpcRejectionReason, sizeof(mpcRejectionReason), "Login failed: this computer could not sign with its player key");
		LOG(kNetwork, kError, "Client::SendHello {}", mpcRejectionReason);
		return;
	}

	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();

	NetworkMessages::ClientHelloMessage message
	{
		.uiProtocolVersion = static_cast<uint32_t>(kiProtocolVersion),
		.uiGameProtocolVersion = static_cast<uint32_t>(game::kiGameProtocolVersion),
		.iFrameVersion = game::Frame::kiVersion,
		.uiPackIntegrityToken = gpFileManager->mpPackChunks->mPackIntegrityToken,
		.publicKey = {.puiData = puiPublicKey, .iSize = NetworkMessages::kiLoginPublicKeySize},
		.signature = {.puiData = puiSignature, .iSize = NetworkMessages::kiLoginSignatureSize},
	};
	NetworkMessages::Write(rWorkbuffer, message);

	miHelloSendTimeNanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();

	NetworkManager::SendPacket(mpServerPeer, NetworkManager::kiChannelReliable, rWorkbuffer, ENET_PACKET_FLAG_RELIABLE);
}

} // namespace engine

#endif // BT_CLIENT
