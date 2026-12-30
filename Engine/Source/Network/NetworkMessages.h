#pragma once

#include "Frame/Collections/CollectionId.h"
#include "Network/NetworkCursor.h"

namespace engine
{

// Serialized in kServerOwnedEntityState: append values before kCount, each with its descriptor row.
enum class OwnedEntityState : uint8_t
{
	kSpawned,
	kChangedCell,
	kDied,

	kCount,
};

struct OwnedEntityStateDescriptor
{
	OwnedEntityState eState = OwnedEntityState::kSpawned;
	const char* pcName = "";
};

// Indexed by OwnedEntityState value.
inline constexpr OwnedEntityStateDescriptor kpOwnedEntityStateDescriptors[] =
{
	{.eState = OwnedEntityState::kSpawned, .pcName = "Spawned"},
	{.eState = OwnedEntityState::kChangedCell, .pcName = "ChangedCell"},
	{.eState = OwnedEntityState::kDied, .pcName = "Died"},
};
static_assert(std::size(kpOwnedEntityStateDescriptors) == static_cast<size_t>(OwnedEntityState::kCount));

struct ReceivedOwnedEntityEvent
{
	OwnedEntityState eState = OwnedEntityState::kSpawned;
	GlobalId globalId {};
	GridCoord coordinate {};
};

struct OwnedEntity
{
	GlobalId globalId {};
	GridCoord coord {};
};

} // namespace engine

namespace engine::NetworkMessages
{

inline constexpr int64_t kiPacketTypeSize = sizeof(uint8_t);
inline constexpr int64_t kiGridCoordSize = sizeof(int32_t) * 2;
inline constexpr int64_t kiLoginNonceSize = 32;
inline constexpr int64_t kiLoginPublicKeySize = 64; // P-256 X then Y
inline constexpr int64_t kiLoginSignatureSize = 64; // P-256 r then s

struct PacketPayload
{
	const uint8_t* puiData = nullptr;
	int32_t iSize = 0;
};

class MessageWriter
{
public:

	explicit MessageWriter(common::Workbuffer& rWorkbuffer)
	: mrWorkbuffer(rWorkbuffer)
	{
	}

	void Type(PacketType eType) const
	{
		mrWorkbuffer.PushBack<uint8_t>(static_cast<uint8_t>(eType));
	}

	void Field(const uint8_t& ruiValue) const
	{
		mrWorkbuffer.PushBack<uint8_t>(ruiValue);
	}
	void Field(const uint16_t& ruiValue) const
	{
		mrWorkbuffer.PushBack<uint16_t>(ruiValue);
	}
	void Field(const int32_t& riValue) const
	{
		mrWorkbuffer.PushBack<int32_t>(riValue);
	}
	void Field(const uint32_t& ruiValue) const
	{
		mrWorkbuffer.PushBack<uint32_t>(ruiValue);
	}
	void Field(const int64_t& riValue) const
	{
		mrWorkbuffer.PushBack<int64_t>(riValue);
	}
	void Field(const uint64_t& ruiValue) const
	{
		mrWorkbuffer.PushBack<uint64_t>(ruiValue);
	}
	void Field(const float& rfValue) const
	{
		mrWorkbuffer.PushBack<float>(rfValue);
	}

	void BoundedCount(const int64_t& riCount, int64_t, int64_t) const
	{
		Field(riCount);
	}

	void Field(const GridCoord& rCoord) const
	{
		WriteGridCoord(mrWorkbuffer, rCoord);
	}

	void Payload(const PacketPayload& rPayload) const
	{
		if (rPayload.iSize > 0)
		{
			mrWorkbuffer.Append(std::string_view(reinterpret_cast<const char*>(rPayload.puiData), rPayload.iSize));
		}
	}

	void TrailingString(const std::string_view& rValue) const
	{
		mrWorkbuffer.Append(rValue);
	}

	void ConnectionResponseTail(const uint8_t& ruiAccepted, const uint8_t& ruiDebugInput, const uint8_t& ruiReplaying, const ClientGuid& rGuid, const std::string_view& rPlayerName, const std::string_view& rRejectionMessage) const
	{
		if (ruiAccepted != 0)
		{
			Field(ruiDebugInput);
			Field(ruiReplaying);
			Field(rGuid.uiHigh);
			Field(rGuid.uiLow);
			TrailingString(rPlayerName);
		}
		else
		{
			TrailingString(rRejectionMessage);
		}
	}

	void Invalidate() const
	{
	}

	common::Workbuffer& mrWorkbuffer;
};

class MessageReader
{
public:

	MessageReader(std::span<const uint8_t> packetData)
	: mCursor {.pCursor = packetData.data(), .pEnd = packetData.data() + packetData.size()}
	{
	}

	void Type(PacketType eExpected)
	{
		if (!mCursor.Has(kiPacketTypeSize) || ReadUint8(mCursor.pCursor) != static_cast<uint8_t>(eExpected))
		{
			mbValid = false;
		}
	}

	void Field(uint8_t& ruiValue)
	{
		Read(ruiValue, sizeof(ruiValue), ReadUint8);
	}
	void Field(uint16_t& ruiValue)
	{
		Read(ruiValue, sizeof(ruiValue), ReadUint16);
	}
	void Field(int32_t& riValue)
	{
		Read(riValue, sizeof(riValue), ReadInt32);
	}
	void Field(uint32_t& ruiValue)
	{
		Read(ruiValue, sizeof(ruiValue), ReadUint32);
	}
	void Field(int64_t& riValue)
	{
		Read(riValue, sizeof(riValue), ReadInt64);
	}
	void Field(uint64_t& ruiValue)
	{
		Read(ruiValue, sizeof(ruiValue), ReadUint64);
	}
	void Field(float& rfValue)
	{
		Read(rfValue, sizeof(rfValue), ReadFloat);
	}

	void BoundedCount(int64_t& riCount, int64_t iItemMinSize, int64_t iTrailingBytes)
	{
		Field(riCount);
		if (!mbValid || riCount < 0 || iTrailingBytes > mCursor.Remaining()
		 || riCount > (mCursor.Remaining() - iTrailingBytes) / iItemMinSize)
		{
			mbValid = false;
		}
	}

	void Field(GridCoord& rCoord)
	{
		if (!mCursor.Has(kiGridCoordSize))
		{
			mbValid = false;
			return;
		}
		rCoord = ReadGridCoord(mCursor.pCursor);
	}

	void Payload(PacketPayload& rPayload)
	{
		if (rPayload.iSize < 0 || !mCursor.Has(rPayload.iSize))
		{
			mbValid = false;
			return;
		}
		rPayload.puiData = mCursor.pCursor;
		mCursor.pCursor += rPayload.iSize;
	}

	void TrailingString(std::string_view& rValue)
	{
		if (!mbValid)
		{
			return;
		}

		rValue = std::string_view(reinterpret_cast<const char*>(mCursor.pCursor), static_cast<size_t>(mCursor.Remaining()));
		mCursor.pCursor = mCursor.pEnd;
	}

	void ConnectionResponseTail(const uint8_t& ruiAccepted, uint8_t& ruiDebugInput, uint8_t& ruiReplaying, ClientGuid& rGuid, std::string_view& rPlayerName, std::string_view& rRejectionMessage)
	{
		rPlayerName = {};
		rRejectionMessage = {};
		if (!mbValid)
		{
			return;
		}

		if (ruiAccepted != 0)
		{
			Field(ruiDebugInput);
			Field(ruiReplaying);
			Field(rGuid.uiHigh);
			Field(rGuid.uiLow);
			TrailingString(rPlayerName);
			return;
		}

		TrailingString(rRejectionMessage);
	}

	void Invalidate()
	{
		mbValid = false;
	}

private:

	template <typename TVALUE, typename TREAD>
	void Read(TVALUE& rValue, int64_t iSize, TREAD pRead)
	{
		if (!mbValid || !mCursor.Has(iSize))
		{
			mbValid = false;
			return;
		}
		rValue = pRead(mCursor.pCursor);
	}

	BoundedCursor mCursor;

public:

	bool mbValid = true;
};

// The one corruption signal on the receive path: a reader that decided the peer's bytes are impossible
// raises this, and the dispatch catch owning that direction decides the response (client-fatal, server
// drop-and-count). pcReader identifies the reader; the suppress scope covers std::ios_base::failure's
// string copy for reader sites that have no ambient one.
[[noreturn]] inline void ThrowCorruptStream(const char* pcReader)
{
	ScopedSuppressAllocationTracking suppress;
	throw std::ios_base::failure(pcReader);
}

template <typename TMESSAGE>
inline void Write(common::Workbuffer& rWorkbuffer, TMESSAGE& rMessage)
{
	MessageWriter writer(rWorkbuffer);
	TMESSAGE::Visit(writer, rMessage);
}

template <typename TMESSAGE>
inline void Read(std::span<const uint8_t> packetData, TMESSAGE& rMessage)
{
	MessageReader reader(packetData);
	TMESSAGE::Visit(reader, rMessage);
	if (!reader.mbValid)
	{
		ThrowCorruptStream("NetworkMessages::Read");
	}
}

struct AckStreamEntry
{
	static constexpr int64_t kiSize = sizeof(uint8_t) + sizeof(uint16_t) + sizeof(int64_t) + sizeof(uint64_t) + sizeof(uint64_t);

	uint8_t uiSlotIndex = 0;
	uint16_t uiEpoch = 0;
	int64_t iAckFloor = -1;
	uint64_t uiReceivedBitfieldLow = 0;
	uint64_t uiReceivedBitfieldHigh = 0;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, AckStreamEntry& rMessage)
	{
		rVisitor.Field(rMessage.uiSlotIndex);
		rVisitor.Field(rMessage.uiEpoch);
		rVisitor.Field(rMessage.iAckFloor);
		rVisitor.Field(rMessage.uiReceivedBitfieldLow);
		rVisitor.Field(rMessage.uiReceivedBitfieldHigh);
	}
};

struct ClientAckStreamMessage
{
	static constexpr PacketType keType = PacketType::kClientAcknowledgmentStream;
	static constexpr int64_t kiMaxSlotCount = 64;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint8_t) + sizeof(int64_t);

	uint8_t uiSlotCount = 0;
	AckStreamEntry* pEntries = nullptr;
	int64_t iEntryCapacity = 0;
	int64_t iTimestampNanoseconds = 0;

	static constexpr int64_t GetSize(int64_t iSlotCount)
	{
		return kiFixedSize + iSlotCount * AckStreamEntry::kiSize;
	}

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientAckStreamMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiSlotCount);
		if (rMessage.uiSlotCount > rMessage.iEntryCapacity)
		{
			rVisitor.Invalidate();
			return;
		}
		for (int64_t i = 0; i < rMessage.uiSlotCount; ++i)
		{
			AckStreamEntry::Visit(rVisitor, rMessage.pEntries[i]);
		}
		rVisitor.Field(rMessage.iTimestampNanoseconds);
	}
};

struct ClientDesyncReportMessage
{
	static constexpr PacketType keType = PacketType::kClientDesynchronizationReport;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(int64_t) + kiGridCoordSize + sizeof(uint64_t) + sizeof(uint64_t);

	int64_t iTick = 0;
	GridCoord coord {};
	uint64_t uiExpectedCrc = 0;
	uint64_t uiActualCrc = 0;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientDesyncReportMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.iTick);
		rVisitor.Field(rMessage.coord);
		rVisitor.Field(rMessage.uiExpectedCrc);
		rVisitor.Field(rMessage.uiActualCrc);
	}
};

struct ClientDebugFrameRequestMessage
{
	static constexpr PacketType keType = PacketType::kClientDebugFrameRequest;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(int64_t) + kiGridCoordSize;

	int64_t iTick = 0;
	GridCoord coord {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientDebugFrameRequestMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.iTick);
		rVisitor.Field(rMessage.coord);
	}
};

struct ClientHelloMessage
{
	static constexpr PacketType keType = PacketType::kClientHello;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(int64_t) + sizeof(common::crc_t) + kiLoginPublicKeySize + kiLoginSignatureSize;

	uint32_t uiProtocolVersion = 0;
	uint32_t uiGameProtocolVersion = 0;
	int64_t iFrameVersion = 0;
	common::crc_t uiPackIntegrityToken = 0;
	PacketPayload publicKey {.iSize = kiLoginPublicKeySize};
	PacketPayload signature {.iSize = kiLoginSignatureSize};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientHelloMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiProtocolVersion);
		rVisitor.Field(rMessage.uiGameProtocolVersion);
		rVisitor.Field(rMessage.iFrameVersion);
		rVisitor.Field(rMessage.uiPackIntegrityToken);
		rVisitor.Payload(rMessage.publicKey);
		rVisitor.Payload(rMessage.signature);
	}
};

// Temporary player-key login for early testing.
// ClientHelloMessage::signature covers this digest; the client signs it and the server checks it.
[[nodiscard]] inline bool ComputeLoginDigest(const PacketPayload& rNonce, const PacketPayload& rPublicKey, std::array<uint8_t, 32>& rDigest)
{
	common::Workbuffer& rWorkbuffer = common::gpThreadLocal->mWorkbuffer;
	common::ScopedWorkbufferArena scopedWorkbufferArena = rWorkbuffer.Push();
	MessageWriter writer(rWorkbuffer);
	writer.TrailingString("Broken Engine player login");
	writer.Field(kiProtocolVersion);
	writer.Payload(rNonce);
	writer.Payload(rPublicKey);

	common::Sha256Hasher hasher;
	hasher.Update(rWorkbuffer.Span<std::byte>());
	return hasher.Finish(rDigest);
}

struct ServerConnectionResponseMessage
{
	static constexpr PacketType keType = PacketType::kServerConnectionResponse;

	uint8_t uiLoadGeneration = 0;
	uint8_t uiAccepted = 0;
	// Server kbDebugInput (0 or 1): whether it accepts debug-control requests. This and uiReplaying are accepted
	// tail only, so a protocol-mismatch rejection keeps its message where an older peer reads it.
	uint8_t uiDebugInput = 0;
	uint8_t uiReplaying = 0; // server mbReplaying (0 or 1) when it accepted the client
	ClientGuid guid {};
	std::string_view playerName;
	std::string_view rejectionMessage;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerConnectionResponseMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.uiAccepted);
		rVisitor.ConnectionResponseTail(rMessage.uiAccepted, rMessage.uiDebugInput, rMessage.uiReplaying, rMessage.guid, rMessage.playerName, rMessage.rejectionMessage);
	}
};

// This layout must stay the same in later protocol versions: a client sends the versions it speaks only after it has
// read this packet.
struct ServerChallengeMessage
{
	static constexpr PacketType keType = PacketType::kServerChallenge;

	PacketPayload nonce {.iSize = kiLoginNonceSize};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerChallengeMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Payload(rMessage.nonce);
	}
};

struct ClientSubscribeMessage
{
	static constexpr PacketType keType = PacketType::kClientSubscribe;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint8_t) + kiGridCoordSize;

	uint8_t uiLoadGeneration = 0;
	GridCoord coord {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientSubscribeMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.coord);
	}
};

struct ClientUnsubscribeMessage
{
	static constexpr PacketType keType = PacketType::kClientUnsubscribe;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint8_t) + sizeof(uint16_t);

	uint8_t uiSlotIndex = 0;
	uint16_t uiEpoch = 0;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientUnsubscribeMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiSlotIndex);
		rVisitor.Field(rMessage.uiEpoch);
	}
};

struct ClientResyncRequestMessage
{
	static constexpr PacketType keType = PacketType::kClientResynchronizationRequest;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientResyncRequestMessage&)
	{
		rVisitor.Type(keType);
	}
};

struct ClientCrashReportMessage
{
	static constexpr PacketType keType = PacketType::kClientCrashReport;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(int32_t);
	static constexpr int64_t kiMinSize = kiFixedSize + 1;
	static constexpr int64_t kiMaxSize = kiFixedSize + kiMaximumCrashReportSize;

	PacketPayload report {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientCrashReportMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.report.iSize);
		rVisitor.Payload(rMessage.report);
	}
};

struct ServerSubscribeAcceptMessage
{
	static constexpr PacketType keType = PacketType::kServerSubscribeAccept;

	uint8_t uiLoadGeneration = 0;
	uint8_t uiSlotIndex = 0;
	uint16_t uiEpoch = 0;
	GridCoord coord {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerSubscribeAcceptMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.uiSlotIndex);
		rVisitor.Field(rMessage.uiEpoch);
		rVisitor.Field(rMessage.coord);
	}
};

struct ServerUnsubscribeAckMessage
{
	static constexpr PacketType keType = PacketType::kServerUnsubscribeAck;

	uint8_t uiSlotIndex = 0;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerUnsubscribeAckMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiSlotIndex);
	}
};

struct ServerLoadNotificationMessage
{
	static constexpr PacketType keType = PacketType::kServerLoadNotification;

	uint8_t uiLoadGeneration = 0;
	uint8_t uiReplaying = 0; // server mbReplaying (0 or 1) after the load

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerLoadNotificationMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.uiReplaying);
	}
};

struct ServerTimespeedUpdateMessage
{
	static constexpr PacketType keType = PacketType::kServerTimespeedUpdate;

	int64_t iMultiply = 1;
	int64_t iDivide = 1;
	uint8_t uiPaused = 0; // server GameFlags::kPaused (0 or 1)

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerTimespeedUpdateMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.iMultiply);
		rVisitor.Field(rMessage.iDivide);
		rVisitor.Field(rMessage.uiPaused);
	}
};

struct ClientChatMessage
{
	static constexpr PacketType keType = PacketType::kClientChat;
	static constexpr int64_t kiMaxTextBytes = 256;
	static constexpr int64_t kiMinSize = kiPacketTypeSize + 1; // one text byte
	static constexpr int64_t kiMaxSize = kiPacketTypeSize + kiMaxTextBytes;

	std::string_view text;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientChatMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.TrailingString(rMessage.text);
	}
};

struct ServerChatMessage
{
	static constexpr PacketType keType = PacketType::kServerChat;
	// Fits both a custom name and the fallback "Player <int64_t>" prefix.
	static constexpr int64_t kiMaxSenderNameBytes = 32;
	static constexpr int64_t kiMaxLineBytes = kiMaxSenderNameBytes + 2 + ClientChatMessage::kiMaxTextBytes;

	std::string_view text;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerChatMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.TrailingString(rMessage.text);
	}
};

struct ClientSetPlayerNameMessage
{
	static constexpr PacketType keType = PacketType::kClientSetPlayerName;
	static constexpr int64_t kiMaxNameBytes = 16;
	static constexpr int64_t kiMinSize = kiPacketTypeSize + 1; // empty names are disallowed
	static constexpr int64_t kiMaxSize = kiPacketTypeSize + kiMaxNameBytes;

	std::string_view name;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientSetPlayerNameMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.TrailingString(rMessage.name);
	}
};

struct ServerPlayerNameMessage
{
	static constexpr PacketType keType = PacketType::kServerPlayerName;

	std::string_view name;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerPlayerNameMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.TrailingString(rMessage.name);
	}
};

struct ServerOwnedEntityStateMessage
{
	static constexpr PacketType keType = PacketType::kServerOwnedEntityState;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint8_t) + sizeof(int64_t) + kiGridCoordSize;
	static_assert(kiFixedSize == 18);

	uint8_t uiState = 0;
	int64_t iGlobalId = 0;
	GridCoord coordinate {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerOwnedEntityStateMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiState);
		rVisitor.Field(rMessage.iGlobalId);
		rVisitor.Field(rMessage.coordinate);
	}
};

struct ClientPauseRequestMessage
{
	static constexpr PacketType keType = PacketType::kClientPauseRequest;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint8_t);

	uint8_t uiPaused = 0;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientPauseRequestMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiPaused);
	}
};

struct ClientTimespeedRequestMessage
{
	static constexpr PacketType keType = PacketType::kClientTimespeedRequest;
	static constexpr int64_t kiFixedSize = kiPacketTypeSize + sizeof(uint8_t);

	uint8_t uiFaster = 0; // 0 = slower, 1 = faster

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ClientTimespeedRequestMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiFaster);
	}
};

struct ServerCoordFullStateMessage
{
	static constexpr PacketType keType = PacketType::kServerCoordinateFullState;

	uint8_t uiLoadGeneration = 0;
	uint8_t uiSlotIndex = 0;
	uint16_t uiEpoch = 0;
	int64_t iTick = 0;
	GridCoord coord {};
	int32_t iUncompressedSize = 0;
	PacketPayload compressedPayload {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerCoordFullStateMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.uiSlotIndex);
		rVisitor.Field(rMessage.uiEpoch);
		rVisitor.Field(rMessage.iTick);
		rVisitor.Field(rMessage.coord);
		rVisitor.Field(rMessage.iUncompressedSize);
		rVisitor.Field(rMessage.compressedPayload.iSize);
		rVisitor.Payload(rMessage.compressedPayload);
	}
};

struct ServerCoordStaticDataMessage
{
	static constexpr PacketType keType = PacketType::kServerCoordinateStaticData;
	static constexpr int64_t kiEnvelopeSize = kiPacketTypeSize + sizeof(uint8_t) + sizeof(uint8_t) + sizeof(uint16_t) + kiGridCoordSize;
	static constexpr int64_t kiFixedSize = kiEnvelopeSize + sizeof(uint32_t) + sizeof(int32_t);

	uint8_t uiLoadGeneration = 0;
	uint8_t uiSlotIndex = 0;
	uint16_t uiEpoch = 0;
	GridCoord coord {};
	uint32_t uiDecodedSize = 0; // Zero selects raw compact bytes; positive selects an LZ4 block.
	PacketPayload staticData {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerCoordStaticDataMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.uiSlotIndex);
		rVisitor.Field(rMessage.uiEpoch);
		rVisitor.Field(rMessage.coord);
		rVisitor.Field(rMessage.uiDecodedSize);
		rVisitor.Field(rMessage.staticData.iSize);
		rVisitor.Payload(rMessage.staticData);
	}
};

struct CoordUpdateFields
{
	uint8_t uiLoadGeneration = 0;
	uint8_t uiSlotIndex = 0;
	uint16_t uiEpoch = 0;
	int64_t iTick = 0;
	int64_t iEchoedTimestampNanoseconds = 0;
	uint64_t uiSharedCrc = 0;
	PacketPayload compressedPayload {};

	template <typename TVISITOR>
	static void VisitFields(TVISITOR& rVisitor, CoordUpdateFields& rMessage)
	{
		rVisitor.Field(rMessage.uiLoadGeneration);
		rVisitor.Field(rMessage.uiSlotIndex);
		rVisitor.Field(rMessage.uiEpoch);
		rVisitor.Field(rMessage.iTick);
		rVisitor.Field(rMessage.iEchoedTimestampNanoseconds);
		rVisitor.Field(rMessage.uiSharedCrc);
		rVisitor.Field(rMessage.compressedPayload.iSize);
		rVisitor.Payload(rMessage.compressedPayload);
	}
};

struct ServerCoordUpdateMessage : CoordUpdateFields
{
	static constexpr PacketType keType = PacketType::kServerCoordinateUpdate;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerCoordUpdateMessage& rMessage)
	{
		rVisitor.Type(keType);
		VisitFields(rVisitor, rMessage);
	}
};

struct ServerCoordResendMessage : CoordUpdateFields
{
	static constexpr PacketType keType = PacketType::kServerCoordinateResend;

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerCoordResendMessage& rMessage)
	{
		rVisitor.Type(keType);
		VisitFields(rVisitor, rMessage);
	}
};

struct ServerDebugFrameMessage
{
	static constexpr PacketType keType = PacketType::kServerDebugFrame;

	int64_t iTick = 0;
	GridCoord coord {};
	int32_t iUncompressedSize = 0;
	PacketPayload compressedPayload {};

	template <typename TVISITOR>
	static void Visit(TVISITOR& rVisitor, ServerDebugFrameMessage& rMessage)
	{
		rVisitor.Type(keType);
		rVisitor.Field(rMessage.iTick);
		rVisitor.Field(rMessage.coord);
		rVisitor.Field(rMessage.iUncompressedSize);
		rVisitor.Field(rMessage.compressedPayload.iSize);
		rVisitor.Payload(rMessage.compressedPayload);
	}
};

} // namespace engine::NetworkMessages
