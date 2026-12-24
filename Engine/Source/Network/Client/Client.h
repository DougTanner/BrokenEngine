#pragma once

#if defined(BT_CLIENT)

#include "Frame/CellStaticData.h"
#include "Frame/GridCoord.h"
#include "Network/Client/ClientSubscriptions.h"
#include "Network/NetworkCursor.h"

namespace game
{

struct Frame;
struct StatusChange;

} // namespace game

namespace engine
{

class ClientSessionRuntime;

struct ReceivedCellIdentity
{
	GridCoord coordinate {};
	int64_t iSlot = -1;
	int64_t iEpoch = -1;
	int64_t iLoadGeneration = -1;

	bool operator==(const ReceivedCellIdentity&) const = default;
};

// Per-coordinate received update (single coordinate, not multi-coordinate)
struct ReceivedCoordUpdate
{
	ReceivedCellIdentity identity;
	int64_t iTick = 0;
	common::crc_t uiSharedCrc = 0;
	// Heap: ENet packet data, variable per frame
	std::vector<game::StatusChange> statusChanges;
};

struct ReceivedCoordFullState
{
	ReceivedCellIdentity identity;
	int64_t iTick = 0;
	std::unique_ptr<game::Frame> pFrame;
};

// Per-coordinate received static data (sent before a new subscription's full state)
struct ReceivedStaticData
{
	ReceivedCellIdentity identity;
	std::vector<NavData> navigationData;
};

struct ReceivedDebugFrame
{
	int64_t iTick = 0;
	GridCoord coordinate {};
	std::unique_ptr<game::Frame> pFrame;
};

class Client : public common::Singleton<Client>
{
public:

	using GuidAssignedCallback = void (*)(const ClientGuid&);

	Client(const char* pcServerAddress, int64_t iPort, const ClientGuid& rGuid, GuidAssignedCallback pGuidAssignedCallback);
	~Client();

	template <typename TTYPE, typename... TARGS>
	void SendSimplePacket(TTYPE eType, int64_t iChannel, uint32_t uiPacketFlags, const TARGS&... rArguments)
	{
		static_assert(std::is_enum_v<TTYPE>, "SendSimplePacket type tag must be an enum (engine::PacketType or game::GamePacketType)");

		if (!(mStateFlags & ClientStateFlags::kConnected))
		{
			return;
		}

		NetworkManager::SendSimplePacket(mpServerPeer, eType, iChannel, uiPacketFlags, rArguments...);
	}

	void SendDesynchronizationReport(int64_t iTick, GridCoord coordinate, common::crc_t uiExpectedCrc, common::crc_t uiActualCrc);
	void SendDebugFrameRequest(int64_t iTick, GridCoord coordinate);
	void SendResynchronizationRequest();
	// Sends only valid chat text on an accepted connection; anything else is discarded unsent.
	void SendChat(std::string_view text);
	// Requires an accepted connection; trims and sends a valid player name; empty or invalid input is discarded unsent.
	void SendPlayerName(std::string_view name);
	void Disconnect();
	// The caller ensures a connected and accepted client; this send does not check the connection.
	void SendCrashReport(std::span<const uint8_t> report, ENetPacketFreeCallback pFreeCallback);
	// Crash path only, on a connected and accepted client: sends the report with pFreeCallback, then disconnects and
	// services ENet for up to 5 s. The disconnect event does not prove delivery, because a server disconnect or an ENet
	// timeout also ends the wait; the free callback's ENET_PACKET_FLAG_SENT does.
	void UploadCrashReport(std::span<const uint8_t> report, ENetPacketFreeCallback pFreeCallback);

	enum class ClientStateFlags : uint16_t
	{
		kConnected                = 1 << 0,
		kConnectionAccepted       = 1 << 1,
		kDisconnectedEvent        = 1 << 2,
		kHasLastUpdateArrival     = 1 << 3,
		kDesynchronizationDebugMode          = 1 << 4,
		kLoadNotificationReceived = 1 << 5,
		kSkipNextJitterInterval   = 1 << 6,
		kServerDebugInput         = 1 << 7, // the accepting server takes debug-control requests (its kbDebugInput)
		kCrashReportChecked       = 1 << 8, // PollPendingCrashReport has looked for an unsent report on this connection
		kCrashReportSent          = 1 << 9, // this connection carried a crash report; the server counts a second as a violation
		kServerReplaying          = 1 << 10, // the server plays a replay, per its latest connection response or load notification
		kServerPaused             = 1 << 11, // the server is paused, per its latest timespeed update
	};

	ENetPeer* mpServerPeer = nullptr;
	common::Flags<ClientStateFlags> mStateFlags;
	char mpcRejectionReason[256] = {};

	// Heap: raw game packet buffer grows on game-range packets
	std::vector<std::pair<int64_t, std::vector<uint8_t>>> mReceivedGamePackets;
	// Heap: grows on owned-entity state packets
	std::vector<ReceivedOwnedEntityEvent> mReceivedOwnedEntityEvents;
	std::vector<std::vector<ReceivedCoordUpdate>> mReceivedCoordinateUpdates;
	std::vector<ReceivedCoordFullState> mReceivedFullStates;
	std::vector<ReceivedStaticData> mReceivedStaticData;
	std::unique_ptr<ReceivedDebugFrame> mpReceivedDebugFrame;
	ClientSubscriptions mSubscriptions;
	common::Smoothed<int64_t> mSmoothedPipelineRoundTripTimeMicroseconds;
	common::InTheLastSecond mBytesInPerSecond;
	common::InTheLastSecond mBytesOutPerSecond;
	common::InTheLastSecond mFramesReceived;
	common::Smoothed<int64_t> mSmoothedJitterMicroseconds;
	ClientGuid mClientGuid {};
	char mpcPlayerName[NetworkMessages::ClientSetPlayerNameMessage::kiMaxNameBytes + 1] = {};
	NetworkTimeState mTimeState {};

private:
	friend class ClientSessionRuntime;
	void Poll(const NetworkTimeState& rTimeState);
	bool SendAcknowledgement();
	bool SendSubscribe(GridCoord coordinate);
	void SendUnsubscribe(int64_t iSlot);
	void Flush();
	std::chrono::steady_clock::time_point ServerRunningNow() const;
	std::optional<int64_t> DrainLoadNotification();
	void ResetAllSlots();
	void DispatchIncoming(ENetEvent& rEvent, bool bFastForward);
	void Receive(ENetEvent& rEvent);
	void Receive(std::span<const uint8_t> packetData);
	void ServerCoordinateFullState(std::span<const uint8_t> packetData);
	void ServerCoordinateStaticData(std::span<const uint8_t> packetData);
	void ServerCoordinateUpdateOrResend(std::span<const uint8_t> packetData, bool bProcessRoundTripTime);
	void ServerDebugFrame(std::span<const uint8_t> packetData);
	void ServerConnectionResponse(std::span<const uint8_t> packetData);
	void ServerSubscribeAccept(std::span<const uint8_t> packetData);
	void ServerUnsubscribeAcknowledgement(std::span<const uint8_t> packetData);
	void ServerLoadNotification(std::span<const uint8_t> packetData);
	void ServerTimespeedUpdate(std::span<const uint8_t> packetData);
	void ServerChat(std::span<const uint8_t> packetData);
	void ServerPlayerName(std::span<const uint8_t> packetData);
	void ServerOwnedEntityState(std::span<const uint8_t> packetData);
	void SendHello();
	bool IsDuplicateReceivedTick(int64_t iSlot, int64_t iTick) const;
	void TrackReceivedTick(int64_t iSlot, int64_t iTick);

	ENetHost* mpHost = nullptr;

	// Reused status-change decode scratch (same reused-buffer + exact-size-assign pattern as ServerBufferedFrames::mCompressionBuffer):
	// decompress into this buffer, which starts at kiMaximumStatusChangesPerCell and grows past it, then assign() the exact count into
	// each ReceivedCoordUpdate so buffered updates carry no slack
	std::vector<game::StatusChange> mStatusChangeScratch;

	// Pipeline RTT (timestamp echo)
	int64_t miLastEchoedTimestampNanoseconds = 0;
	int64_t miHelloSendTimeNanoseconds = 0;

	// Bandwidth tracking (host-level cumulative counters)
	uint32_t muiPreviousReceivedData = 0;
	uint32_t muiPreviousSentData = 0;

	// Interarrival jitter tracking
	std::chrono::steady_clock::time_point mLastUpdateArrival {};

	// Pause-frozen server-running clock (excludes intervals while kServerPaused is set)
	std::chrono::steady_clock::time_point mServerPauseStartTime {};
	std::chrono::steady_clock::duration mTotalServerPausedDuration = 0ns;

	// Tick-rate-locked ack cadence: last wall-clock ack send time; SendAcknowledgement throttles to one sim-tick
	// interval so packet rate is decoupled from render framerate (interval derived from kiTickRate).
	std::chrono::steady_clock::time_point mLastAcknowledgementSendTime {};

	GuidAssignedCallback mpGuidAssignedCallback = nullptr;

	std::deque<DelayedPacket> mDelayedPackets;
	NetworkSimulationState mNetworkSimulationState;
public:
	int64_t miCommittedLoadGeneration = 0;

private:
	std::optional<int64_t> mOptionalPendingLoadGeneration;
};

inline Client* gpClient = nullptr;

void TryUploadCrashReport();
void PollPendingCrashReport(Client* pClient);

} // namespace engine

#endif // BT_CLIENT
