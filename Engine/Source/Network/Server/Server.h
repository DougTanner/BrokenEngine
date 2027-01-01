#pragma once

#if defined(BT_SERVER)

#include "Frame/GridCoord.h"
#include "Network/Server/ServerBufferedFrames.h"
#include "Network/Server/ServerTypes.h"
#include "Network/NetworkCursor.h"

namespace engine
{

class ServerSessionRuntime;

} // namespace engine

namespace game
{

struct StatusChange;

} // namespace game

namespace engine
{

// A game packet or an engine debug-control request, held for the session drain after the network poll
struct DeferredClientPacket
{
	int64_t iClientId = 0;
	int64_t iPacketType = 0;
	// Heap: raw packet payload (type byte stripped)
	std::vector<uint8_t> payload;
};

struct ClientConnection
{
	struct SlotState
	{
		SlotState()
		{
			ResetResendCooldown();
		}

		void ResetResendCooldown()
		{
			std::fill(std::begin(piLastResentFrame), std::end(piLastResentFrame), -1);
			std::fill(std::begin(piLastResentTick), std::end(piLastResentTick), -1);
		}

		ClientCoordSubscription subscription {};
		AckState ack {};
		int64_t iPreviousResendCount = 0;
		int64_t iResendLogCooldown = 0;
		// Tick of the last full state sent on this slot, until the client's re-baselined ACK floor arrives or
		// ServerBufferedFrames::ApplyAckStream's bounded window closes on it.
		// Server-local: the client derives the same tick from the full state itself, so this stays off the wire.
		int64_t iPendingFullStateTick = -1;
		bool bHoldUpdatesUntilFullStateAck = false;
		// Indexed by missingTick % kiNetworkBufferSize: last resent frame tick and the server tick it was sent on.
		int64_t piLastResentFrame[kiNetworkBufferSize] {};
		int64_t piLastResentTick[kiNetworkBufferSize] {};
	};

	ENetPeer* pPeer = nullptr;
	int64_t iClientId = 0;
	uint8_t puiLoginNonce[NetworkMessages::kiLoginNonceSize] {}; // the random number this connection's Hello must sign
	bool bHandshakeComplete = false;
	std::chrono::steady_clock::time_point connectTime;
	std::vector<OwnedEntity> ownedEntities;
	ClientGuid clientGuid {}; // all zero until Server::ClientHello has checked the login signature
	char pcPlayerName[NetworkMessages::ClientSetPlayerNameMessage::kiMaxNameBytes + 1] {};
	char pcPendingPlayerName[NetworkMessages::ClientSetPlayerNameMessage::kiMaxNameBytes + 1] {};
	std::chrono::steady_clock::time_point playerNameSaveDeadline {};

	// Slot-based coord subscriptions with independent ACK and resend tracking
	std::vector<SlotState> slots;

	// Pipeline RTT: echoed back to client in update packets
	int64_t iClientTimestampNanoseconds = 0;

	// Delta-only floor advance logging: consecutive zero-advance ACK count
	int64_t iConsecutiveZeroAdvanceAcks = 0;

	// Independent wall-clock limits for expensive desync diagnostics
	std::chrono::steady_clock::time_point desynchronizationReportDeadline {};
	std::chrono::steady_clock::time_point debugFrameRequestDeadline {};

	enum class StateFlags : uint8_t
	{
		kCrashReportReceived = 1 << 0, // one crash report is admitted per connection; a repeat counts a rate violation
	};

	common::Flags<StateFlags> stateFlags;

	// Chat token bucket: the epoch default makes the first message refill to the cap
	float fChatTokens = 5.0f;
	std::chrono::steady_clock::time_point chatTokenRefillTime {};

	// Client->server contract enforcement (see NetworkProtocol.h / Server::RecordContractViolation)
	int64_t iCorruptViolations = 0;             // lifetime, never reset
	int64_t iRateViolations = 0;                // too-fast strikes still outstanding after decay
	std::chrono::steady_clock::time_point rateViolationDecayStart {}; // start of the rate decay interval in progress
	int64_t iTickPacketCount = 0;              // reset per update window (Server::Poll, kUpdateStart only)
	int64_t iTickByteCount = 0;                 // reset per update window (Server::Poll, kUpdateStart only)
	uint16_t puiTickTypeCounts[256] {}; // per-type count this update window, indexed by raw type byte; reset in Poll (kUpdateStart only)

	// Game packets that reached Server::Receive on this connection, never reset. It includes packets that are dropped
	// later, so a game that replies with this count leaves no request without an answer.
	int64_t iReceivedGamePacketCount = 0;

	int64_t FindSlotForCoordinate(GridCoord coordinate) const
	{
		for (int64_t i = 0; i < std::ssize(slots); ++i)
		{
			if ((slots.at(i).subscription.flags & SubscriptionFlags::kActive) && slots.at(i).subscription.coordinate == coordinate)
			{
				return i;
			}
		}
		return -1;
	}

	int64_t AllocateSlot()
	{
		for (int64_t i = 0; i < kiCoordinateSlots; ++i)
		{
			if (!(slots.at(i).subscription.flags & SubscriptionFlags::kActive))
			{
				return i;
			}
		}
		return -1;
	}

	void FreeSlot(int64_t iSlot)
	{
		SlotState& rSlot = slots.at(iSlot);
		// Reset ACK state but preserve epoch (incremented on next allocation)
		int64_t iEpoch = rSlot.ack.uiEpoch;
		rSlot = {};
		rSlot.ack.uiEpoch = static_cast<uint16_t>(iEpoch);
	}

};

// Which of an update's two Server::Poll calls is running. The tick-boundary poll continues the admission
// budget window the update-start poll opened, so a hostile client gets one budget window per update.
enum class ServerPollMode : uint8_t
{
	kUpdateStart,
	kTickBoundary,
};

// Which violation count a client->server contract violation charges: corrupt data, or messages sent too fast.
enum class ContractViolationKind : uint8_t
{
	kCorrupt,
	kRate,
};

class Server : public common::Singleton<Server>
{
public:

	explicit Server(int64_t iPort);
	~Server();

	ClientConnection* FindClient(int64_t iClientId);
	void AdvanceLoadGeneration();
	void BroadcastLoadNotification();
	// Sends when TimeStep recorded an applied time-scale change since the last call (consume-once) or GameFlags::kPaused
	// differs from the last broadcast pause value.
	void BroadcastTimespeedIfChanged();

	std::vector<ClientConnection> mClients;
	std::vector<PendingNewSubscription> mPendingNewSubscriptions;
	std::vector<int64_t> mPendingResynchronizationClientIds;
	std::vector<DeferredClientPacket> mDeferredClientPackets;

	bool AdmitGamePacket(ClientConnection& rClient, const DeferredClientPacket& rPacket, const ClientPacketContract& rContract);
	// Runs once after the deferred client-packet drain, so no ClientConnection is removed while the drain holds one.
	void RemoveDisconnectedClients();

	// Records a client->server contract violation against eKind's count; disconnects the peer at
	// kiCorruptViolationDisconnectCount corrupt or kiRateViolationDisconnectCount outstanding rate violations.
	// It never removes the record, so callers may keep using their ClientConnection.
	void RecordContractViolation(ClientConnection& rClient, ContractViolationKind eKind, std::string_view reason, int64_t iPacketType, int64_t iSize);

private:
	friend class ServerBufferedFrames;
	friend class ServerSessionRuntime;
	void Poll(const NetworkTimeState& rTimeState, ServerPollMode ePollMode);
	void ServicePendingPlayerNames();
	void Flush();

	void Connect(const ENetEvent& rEvent);
	void Disconnect(const ENetEvent& rEvent);
	void DispatchIncoming(ENetEvent& rEvent, bool bFastForward);
	void Receive(std::span<const uint8_t> packetData, ENetPeer* pPeer);
	void DeferClientPacket(std::span<const uint8_t> packetData, int64_t iClientId);

	void ClientAcknowledgementStream(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientDesynchronizationReport(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientDebugFrameRequest(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientChat(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientSetPlayerName(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientHello(std::span<const uint8_t> packetData, ClientConnection& rClient);
	// Sends the reason and disconnects the peer. It never removes the record, which RemoveDisconnectedClients does later
	// in the same poll, so callers may keep using their ClientConnection.
	void RejectHello(const ClientConnection& rClient, const char* pcMessage);
	void ClientSubscribe(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientUnsubscribe(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void ClientResynchronizationRequest(std::span<const uint8_t> packetData, const ClientConnection& rClient);
	void ClientCrashReport(std::span<const uint8_t> packetData, ClientConnection& rClient);
	void SendConnectionResponse(ENetPeer* pPeer, bool bAccepted, const char* pcMessage, const ClientGuid* pGuid, std::string_view playerName = {});
	void SendPlayerName(ENetPeer* pPeer, std::string_view name);
	void SendSubscribeAccept(const ClientConnection& rClient, int64_t iSlot, GridCoord coordinate);
	void SendTimespeedUpdate(ENetPeer* pPeer, int64_t iMultiply, int64_t iDivide, bool bPaused);

	void RemoveClient(int64_t iClientId);

	ENetHost* mpHost = nullptr;
	int64_t miNextClientId = 1;

	// Budget stall grace (see Server::Poll): before mBudgetGraceDeadline gate 2 records no violation and does not
	// count a handshaken client's acknowledgments.
	std::chrono::steady_clock::time_point mPreviousServiceTime = std::chrono::steady_clock::time_point();
	std::chrono::steady_clock::time_point mBudgetGraceDeadline {};
	int64_t miLoadGeneration = 0;
	bool mbLastBroadcastPaused = false;

	// Bounds the disk space clients can fill with crash reports however often they reconnect; counts per UTC calendar day.
	static constexpr int64_t kiMaximumStoredCrashReports = 32;
	int64_t miStoredCrashReportCount = 0;
	std::chrono::sys_days mStoredCrashReportDay {};

	ServerBufferedFrames mBufferedFrames = ServerBufferedFrames(*this);

	// Network simulation delay queue
	std::deque<DelayedPacket> mDelayedPackets;
	NetworkSimulationState mNetworkSimulationState;
};

inline Server* gpServer = nullptr;

} // namespace engine

#endif // BT_SERVER
