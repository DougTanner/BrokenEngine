#include "Pch.h"

#include "Network/Client/ClientSessionRuntime.h"

#if defined(BT_CLIENT)

#include "Network/Client/Client.h"
#include "Network/NetworkDiscoveryScanner.h"

#include "Network/Client/ClientSession.h"
#include "Profile/ProfileRows.h"
#include "Game.h"

namespace engine
{

// The body is the P-256 key as CNG exports it with BCRYPT_ECCPRIVATE_BLOB: a BCRYPT_ECCKEY_BLOB, the public key, the private key.
struct PlayerKeyFile
{
	static constexpr int64_t kiVersion = 1;

	uint8_t puiPrivateKeyBlob[104] {};
};
static_assert(sizeof(PlayerKeyFile) == sizeof(BCRYPT_ECCKEY_BLOB) + NetworkMessages::kiLoginPublicKeySize + 32, "PlayerKeyFile must hold exactly one P-256 private-key blob");

constexpr char kpcPlayerKeyPath[] = "PlayerKey.bin";

using ScopedKeyHandle = std::unique_ptr<void, decltype([](BCRYPT_KEY_HANDLE pKey) noexcept
{
	BCryptDestroyKey(pKey);
})>;

static ScopedKeyHandle spPlayerKey;
static uint8_t spuiPlayerPublicKey[NetworkMessages::kiLoginPublicKeySize] {};

static bool ReadPlayerKey(PlayerKeyFile& rKeyFile)
{
	std::fstream fileStream = gpFileManager->OpenFile({FileFlags::kRead}, kpcPlayerKeyPath);
	int64_t iVersion = 0;
	int64_t iSize = 0;
	if (!ReadAndValidateVersionHeader<PlayerKeyFile>(fileStream, iVersion, iSize))
	{
		return false;
	}
	if (!ReadExactVersionedBody(fileStream, rKeyFile))
	{
		return false;
	}

	BCRYPT_KEY_HANDLE pKey = nullptr;
	if (!BCRYPT_SUCCESS(BCryptImportKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPRIVATE_BLOB, &pKey, rKeyFile.puiPrivateKeyBlob, sizeof(rKeyFile.puiPrivateKeyBlob), 0)))
	{
		return false;
	}
	spPlayerKey.reset(pKey);
	return true;
}

static bool MakePlayerKey(PlayerKeyFile& rKeyFile)
{
	BCRYPT_KEY_HANDLE pKey = nullptr;
	if (!BCRYPT_SUCCESS(BCryptGenerateKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, &pKey, 256, 0)))
	{
		return false;
	}
	spPlayerKey.reset(pKey);
	if (!BCRYPT_SUCCESS(BCryptFinalizeKeyPair(pKey, 0)))
	{
		return false;
	}

	ULONG uiSize = 0;
	if (!BCRYPT_SUCCESS(BCryptExportKey(pKey, nullptr, BCRYPT_ECCPRIVATE_BLOB, rKeyFile.puiPrivateKeyBlob, sizeof(rKeyFile.puiPrivateKeyBlob), &uiSize, 0)))
	{
		return false;
	}
	return WriteVersionedFile(kpcPlayerKeyPath, rKeyFile);
}

bool LoadPlayerKey(std::string& rErrorMessage)
{
	std::filesystem::path file = gpFileManager->GetFilePath(kpcPlayerKeyPath);
	std::error_code existsError;
	bool bExists = std::filesystem::exists(file, existsError);
	if (existsError)
	{
		rErrorMessage = std::format("Failed to look for the player key file:\n\n{}\n\nError {}: {}", file, existsError.value(), common::ErrorMessage(existsError));
		return false;
	}

	PlayerKeyFile keyFile {};
	if (bExists)
	{
		if (!ReadPlayerKey(keyFile))
		{
			rErrorMessage = std::format("The player key file cannot be read or is damaged:\n\n{}\n\nThe file was not changed.", file);
			return false;
		}
	}
	else if (!MakePlayerKey(keyFile))
	{
		rErrorMessage = std::format("Failed to make the player key file:\n\n{}", file);
		return false;
	}

	std::memcpy(spuiPlayerPublicKey, keyFile.puiPrivateKeyBlob + sizeof(BCRYPT_ECCKEY_BLOB), sizeof(spuiPlayerPublicKey));
	return true;
}

bool SignLogin(const NetworkMessages::PacketPayload& rNonce, uint8_t (&rpuiPublicKey)[NetworkMessages::kiLoginPublicKeySize], uint8_t (&rpuiSignature)[NetworkMessages::kiLoginSignatureSize])
{
	std::copy(std::begin(spuiPlayerPublicKey), std::end(spuiPlayerPublicKey), std::begin(rpuiPublicKey));

	std::array<uint8_t, 32> digest {};
	if (!NetworkMessages::ComputeLoginDigest(rNonce, {.puiData = rpuiPublicKey, .iSize = NetworkMessages::kiLoginPublicKeySize}, digest))
	{
		return false;
	}

	ULONG uiSize = 0;
	return BCRYPT_SUCCESS(BCryptSignHash(spPlayerKey.get(), nullptr, digest.data(), static_cast<ULONG>(digest.size()), rpuiSignature, sizeof(rpuiSignature), &uiSize, 0));
}

static void ShowConnectionMessage(const char* pcMessage)
{
	if (game::gpGame->meUiState == UiState::kKeybinds)
	{
		game::gpGame->LeaveSettingsScreen();
	}
	std::snprintf(game::gpGame->mpcModalMessage, sizeof(game::gpGame->mpcModalMessage), "%s", pcMessage);
	game::gpGame->meUiState = UiState::kModal;
}

// Lowering miCurrentTargetBehind waits out one mSmoothedJitterMicroseconds window's worth of sim ticks, so in
// loss-free arrival the average has mostly turned over before the lower target is adopted. Measured in
// sim ticks, not EvaluateClock calls: jitter samples arrive one per coord update, so they land at tick
// cadence while EvaluateClock runs at render cadence. Packet loss yields fewer than one sample per tick,
// so the window is an approximation, not a guarantee that every higher-jitter sample has aged out.
constexpr int64_t kiLowerTargetBehindStreakTicks = decltype(Client::mSmoothedJitterMicroseconds)::kiCapacity;

static bool IsSlotActive(const ClientCoordSlot& rSlot)
{
	return rSlot.eState != CoordSubscriptionState::kUnsubscribed && rSlot.eState != CoordSubscriptionState::kUnsubscribing;
}

static bool ContainsCoordinate(std::span<const GridCoord> coordinates, GridCoord coordinate)
{
	return std::ranges::any_of(coordinates, [coordinate](const GridCoord& rCoordinate)
	{
		return rCoordinate == coordinate;
	});
}

ClientSessionRuntime::ClientSessionRuntime() = default;

ClientSessionRuntime::~ClientSessionRuntime() = default;

bool ClientSessionRuntime::IsCurrentIdentity(const ReceivedCellIdentity& rIdentity) const
{
	if (mpClient == nullptr)
	{
		return false;
	}
	if (rIdentity.iLoadGeneration != mpClient->miCommittedLoadGeneration)
	{
		return false;
	}
	const ClientCoordSlot& rSlot = mpClient->mSubscriptions.mCoordinateSlots.at(rIdentity.iSlot);
	if (IsSlotActive(rSlot))
	{
		return rSlot.coordinate == rIdentity.coordinate && rSlot.acknowledgementState.uiEpoch == rIdentity.iEpoch;
	}
	return mpClient->mSubscriptions.mSubscribeRequests.IsLive(rIdentity.coordinate) && !mpClient->mSubscriptions.IsStaleRetainedEpoch(rIdentity.iSlot, rIdentity.iEpoch, rIdentity.coordinate);
}

bool ClientSessionRuntime::HoldsSlotOrRequest(GridCoord coordinate) const
{
	return mpClient != nullptr && (mpClient->mSubscriptions.mSubscribeRequests.IsLive(coordinate) || std::ranges::any_of(mpClient->mSubscriptions.mCoordinateSlots, [coordinate](const ClientCoordSlot& rSlot)
	{
		return IsSlotActive(rSlot) && rSlot.coordinate == coordinate;
	}));
}

ClientSessionRuntime::PendingCell& ClientSessionRuntime::PendingForIdentity(const ReceivedCellIdentity& rIdentity)
{
	auto [it, bInserted] = mPendingCells.try_emplace(rIdentity.coordinate);
	PendingCell& rPending = it->second;
	if (bInserted)
	{
		if (game::gpGame->mCells.contains(rIdentity.coordinate))
		{
			rPending.bTerrainReady = true;
		}
		else
		{
			rPending.optionalStaticData.emplace();
			rPending.optionalStaticData->coordinate = rIdentity.coordinate;
			GenerateIslandChain(rIdentity.coordinate, rPending.optionalStaticData->islands);
		}
	}
	if (rPending.identity.iSlot >= 0 && rPending.identity != rIdentity)
	{
		rPending.optionalNavigationData.reset();
		rPending.optionalFullState.reset();
		rPending.updates.clear();
	}
	rPending.identity = rIdentity;
	return rPending;
}

void ClientSessionRuntime::StageLocalCell(GridCoord coordinate)
{
	// Heap: pending terrain, frame ownership and procedural placements persist until publication.
	ScopedSuppressAllocationTracking suppress;
	if (mPendingCells.contains(coordinate))
	{
		return;
	}
	PendingCell& rPending = PendingForIdentity(ReceivedCellIdentity {.coordinate = coordinate});
	Cell localCell;
	game::gpGame->CreateCellFrame(localCell, coordinate).interpolate.iTick = game::gpGame->miTickCounter;
	rPending.pLocalFrame = std::move(localCell.ppSnapshots[0]);
}

void ClientSessionRuntime::StageStaticData(ReceivedStaticData received)
{
	// Heap: generated placements and received navigation outlive Client's transient poll buffers.
	ScopedSuppressAllocationTracking suppress;
	if (!IsCurrentIdentity(received.identity))
	{
		return;
	}
	PendingCell& rPending = PendingForIdentity(received.identity);
	rPending.optionalNavigationData = std::move(received.navigationData);
}

void ClientSessionRuntime::PollTerrainPreparation()
{
	std::optional<CellStaticData> optionalPrepared = mCellStaticDataPreparer.Poll();
	if (!optionalPrepared.has_value())
	{
		return;
	}
	auto it = mPendingCells.find(optionalPrepared->coordinate);
	if (it == mPendingCells.end())
	{
		return;
	}
	if (it->second.bTerrainReady)
	{
		return;
	}
	it->second.optionalStaticData = std::move(*optionalPrepared);
	it->second.bTerrainReady = true;
}

void ClientSessionRuntime::StartTerrainPreparation()
{
	if (mCellStaticDataPreparer.mFuture.valid())
	{
		return;
	}
	auto it = mPendingCells.find(mClientGridCoordinate);
	auto NeedsPreparation = [](const PendingCell& rPending)
	{
		return rPending.optionalStaticData.has_value() && !rPending.bTerrainReady;
	};
	if (it == mPendingCells.end() || !NeedsPreparation(it->second))
	{
		it = std::ranges::find_if(mPendingCells, [&](const auto& rPair)
		{
			return NeedsPreparation(rPair.second);
		});
	}
	if (it == mPendingCells.end())
	{
		return;
	}
	PendingCell& rPending = it->second;
	for (const IslandPlacement& rPlacement : rPending.optionalStaticData->islands)
	{
		gpIslandTerrainResidency->AcquireTextureSlot(rPlacement.islandCrc);
	}
	mCellStaticDataPreparer.Start(std::move(*rPending.optionalStaticData));
	rPending.optionalStaticData.reset();
}

void ClientSessionRuntime::PublishPreparedCells()
{
	// Heap: publication moves persistent records, snapshot frames and retained updates into cells.
	ScopedSuppressAllocationTracking suppress;
	for (auto& [rCoordinate, rPending] : mPendingCells)
	{
		if (!rPending.bTerrainReady)
		{
			continue;
		}
		bool bAuthoritative = rPending.identity.iSlot >= 0;
		if (bAuthoritative)
		{
			if (!IsCurrentIdentity(rPending.identity))
			{
				continue;
			}
			if (!rPending.optionalFullState.has_value())
			{
				continue;
			}
		}
		if (!bAuthoritative && rPending.pLocalFrame == nullptr)
		{
			continue;
		}
		auto it = game::gpGame->mCells.find(rCoordinate);
		// A pending cell without static data reuses its published cell's terrain.
		ASSERT(rPending.optionalStaticData.has_value() || it != game::gpGame->mCells.end());
		const CellStaticData& rStaticData = rPending.optionalStaticData.has_value() ? *rPending.optionalStaticData : it->second.staticData;
		if (bAuthoritative && !rPending.optionalNavigationData.has_value() && !(rStaticData.flags & CellStaticDataFlags::kNavigationDataBuilt))
		{
			continue;
		}
		Cell& rCell = game::gpGame->mCells.try_emplace(rCoordinate).first->second;
		if (rPending.optionalStaticData.has_value())
		{
			rCell.staticData = std::move(*rPending.optionalStaticData);
			rPending.optionalStaticData.reset();
		}
		if (rPending.optionalNavigationData.has_value())
		{
			rCell.staticData.navigationData = std::move(*rPending.optionalNavigationData);
			rCell.staticData.flags.Set(CellStaticDataFlags::kNavigationDataBuilt);
			rPending.optionalNavigationData.reset();
		}
		if (bAuthoritative)
		{
			AdoptFullState(*rPending.optionalFullState);
			rPending.optionalFullState.reset();
			rPending.pLocalFrame.reset();
		}
		else
		{
			rCell.iSnapshotHead = 0;
			rCell.iSnapshotCount = 1;
			rCell.ppSnapshots[0] = std::move(rPending.pLocalFrame);
		}
		for (auto& [iTick, rUpdate] : rPending.updates)
		{
			if (iTick > rCell.iConfirmedTick)
			{
				rCell.serverUpdates.try_emplace(iTick, Cell::CoordServerUpdate {.uiSharedCrc = rUpdate.uiSharedCrc, .statusChanges = std::move(rUpdate.statusChanges)});
			}
		}
		rPending.updates.clear();
	}
}

void ClientSessionRuntime::ResetPendingFrames()
{
	// Heap: parking subscribed cells inserts pending-cell map entries before clearing mCells.
	ScopedSuppressAllocationTracking suppress;

	const std::vector<ClientCoordSlot>& rSlots = mpClient->mSubscriptions.mCoordinateSlots;
	for (const auto& [i, rSlot] : std::views::enumerate(rSlots))
	{
		if (IsSlotActive(rSlot) && game::gpGame->mCells.contains(rSlot.coordinate))
		{
			PendingForIdentity(ReceivedCellIdentity
			{
				.coordinate = rSlot.coordinate,
				.iSlot = i,
				.iEpoch = rSlot.acknowledgementState.uiEpoch,
				.iLoadGeneration = mpClient->miCommittedLoadGeneration,
			});
		}
	}

	std::erase_if(mPendingCells, [&](std::pair<const GridCoord, PendingCell>& rPair)
	{
		PendingCell& rPending = rPair.second;
		if (rPending.identity.iSlot < 0)
		{
			return true;
		}
		if (!IsCurrentIdentity(rPending.identity))
		{
			return true;
		}
		rPending.optionalFullState.reset();
		rPending.updates.clear();
		rPending.pLocalFrame.reset();
		if (rPending.bTerrainReady && !rPending.optionalStaticData.has_value())
		{
			rPending.optionalStaticData = std::move(game::gpGame->mCells.at(rPair.first).staticData);
		}
		return false;
	});

	game::gpGame->mCells.clear();
	game::gpGame->mActiveCoordinates.clear();
}

void ClientSessionRuntime::InitializeLogTickScope(std::optional<common::LogTickScope>& rOptionalTickScope) const
{
	if (common::gpThreadLocal->miLogTickCounter < 0)
	{
		rOptionalTickScope.emplace(game::gpGame->miTickCounter);
	}
}

void ClientSessionRuntime::ResetClock()
{
	miLatestServerTick = -1;
	miClockError = 0;
	miClockOffset = 0;
	miClockTargetBehind = 0;
	miCurrentTargetBehind = 0;
	miLowerTargetBehindStreakStartTick = -1;
	miLastEvaluateClockTick = -1;
	miLastLoggedClockTargetBehind = -1;
	miLastPeriodicClockLogTick = -1;
	miLastClockErrorLogTick = -1;
}

void ClientSessionRuntime::ResetConnectionState()
{
	ResetClock();
	ClearSubscriptionState();
	mpDiscoveryScanner.reset();
	mStateFlags.Set(ClientSessionStateFlags::kServerDiscovered, false);
	mStateFlags.Set(ClientSessionStateFlags::kNoFreeSlotLogged, false);
	mStateFlags.Set(ClientSessionStateFlags::kConnectionWasAccepted, false);
}

void ClientSessionRuntime::Connect(std::string_view serverAddress, int64_t iPort)
{
	// Heap: address copy and Client/ENet construction
	ScopedSuppressAllocationTracking suppress;
	game::gpGame->mpcModalMessage[0] = '\0';
	ResetConnectionState();
	std::string serverAddressString(serverAddress);
	mpClient = std::make_unique<Client>(serverAddressString.c_str(), iPort);
	if (mpClient->mpHost == nullptr)
	{
		ShowConnectionMessage("Connection failed");
		Disconnect();
	}
}

void ClientSessionRuntime::ConnectToDiscoveredServer(int64_t iPort)
{
	mStateFlags.Set(ClientSessionStateFlags::kServerDiscovered, false);
	Connect(mpcDiscoveredAddress, iPort);
}

void ClientSessionRuntime::Disconnect()
{
	// Heap: Client/ENet and discovery teardown may allocate during cleanup
	ScopedSuppressAllocationTracking suppress;
	mpClient.reset();
	ResetConnectionState();
	game::gpClientSession->OnRuntimeDisconnected();
}

void ClientSessionRuntime::StartDiscovery()
{
	// Heap: discovery scanner and UDP socket construction
	ScopedSuppressAllocationTracking suppress;
	mpDiscoveryScanner = std::make_unique<NetworkDiscoveryScanner>();
}

void ClientSessionRuntime::PollDiscovery()
{
	if (mpDiscoveryScanner == nullptr)
	{
		return;
	}
	mpDiscoveryScanner->Poll();
	if ((mpDiscoveryScanner->mFlags & NetworkDiscoveryScanner::DiscoveryScannerFlags::kFound))
	{
		std::snprintf(mpcDiscoveredAddress, sizeof(mpcDiscoveredAddress), "%s", mpDiscoveryScanner->mpcFoundAddress);
		mpDiscoveryScanner.reset();
		mStateFlags.Set(ClientSessionStateFlags::kServerDiscovered);
	}
	else if (!mpDiscoveryScanner->IsScanning())
	{
		mpDiscoveryScanner.reset();
		StartDiscovery();
	}
}

void ClientSessionRuntime::ResetForServerLoad()
{
	ResetClock();
	mpClient->mSmoothedJitterMicroseconds = common::Smoothed<int64_t>();
	mpClient->mStateFlags.Set(Client::ClientStateFlags::kHasLastUpdateArrival, false);
	mpClient->mStateFlags.Set(Client::ClientStateFlags::kSkipNextJitterInterval);
	ClearSubscriptionState();
	mpClient->ResetAllSlots();
	mpClient->mReceivedFullStates.clear();
	mpClient->mReceivedStaticData.clear();
	for (std::vector<ReceivedCoordUpdate>& rSlotUpdates : mpClient->mReceivedCoordinateUpdates)
	{
		rSlotUpdates.clear();
	}

	// Coord-channel packets still delayed by the network simulation belong to pre-load subscriptions;
	// the control channel is left alone because it carries the load notification and handshake traffic
	if constexpr (keNetworkSimulation != engine::NetworkSimulationLevel::kDisabled)
	{
		for (int64_t i = 0; i < std::ssize(mpClient->mSubscriptions.mCoordinateSlots); ++i)
		{
			NetworkSimulation::PurgeDelayedForSlot(mpClient->mDelayedPackets, i);
		}
	}
}

void ClientSessionRuntime::PollAndDrain(const NetworkTimeState& rTimeState)
{
	ASSERT(common::gpMultithreading->IsMainThread());
	PollPendingCrashReport(mpClient.get());
	PollDiscovery();
	PollTerrainPreparation();
	PublishPreparedCells();
	if (mpClient == nullptr)
	{
		return;
	}

	mpClient->Poll(rTimeState);
	// Client clears kConnectionAccepted on disconnect; the session bit keeps a lost accepted connection on the accepted
	// branch, whose disconnect check routes it to the lost branch rather than the failed branch.
	if (!(mpClient->mStateFlags & Client::ClientStateFlags::kConnectionAccepted) && !(mStateFlags & ClientSessionStateFlags::kConnectionWasAccepted))
	{
		if (const char* pcRejection = mpClient->mpcRejectionReason[0] != '\0' ? mpClient->mpcRejectionReason : nullptr; pcRejection != nullptr)
		{
			ShowConnectionMessage(pcRejection);
			Disconnect();
		}
		else if (mpClient->mStateFlags & Client::ClientStateFlags::kDisconnectedEvent)
		{
			ShowConnectionMessage("Connection failed");
			Disconnect();
		}
		else
		{
			SendAckAndFlush();
		}
		return;
	}

	if (!(mStateFlags & ClientSessionStateFlags::kConnectionWasAccepted))
	{
		mStateFlags.Set(ClientSessionStateFlags::kConnectionWasAccepted);
		game::gpGame->ChangeFrameToGame();
		// ChangeFrameToGame's ResetSession clears kPaused after the Hello-time timespeed update set it, but not the note a
		// previous connection may have left, and the client keeps its ratio across connections so the Hello may not
		// flag a ratio change. Flagging one here makes this ClientUpdate rewrite the note from the ratio, except on a
		// paused 1:1 server, where that rewrite would clear the PAUSED note SetPaused just wrote.
		bool bServerPaused = mpClient->mStateFlags & Client::ClientStateFlags::kServerPaused;
		game::gpGame->SetPaused(bServerPaused);
		TimeStep& rTimeStep = game::gpGame->mTimeStep;
		rTimeStep.mbTimeScaleChanged = !bServerPaused || rTimeStep.miTimeMultiply != 1 || rTimeStep.miTimeDivide != 1;
	}
	game::gpClientSession->PollDesynchronizationState();
	if (mpClient == nullptr)
	{
		return;
	}
	if (mpClient->mStateFlags & Client::ClientStateFlags::kDisconnectedEvent)
	{
		// Before ChangeFrameToMainMenu, which destroys mpClient.
		if (mpClient->mpcRejectionReason[0] != '\0')
		{
			std::snprintf(game::gpGame->mpcModalMessage, sizeof(game::gpGame->mpcModalMessage), "%s", mpClient->mpcRejectionReason);
		}
		game::gpGame->ChangeFrameToMainMenu();
		if (game::gpGame->mpcModalMessage[0] == '\0')
		{
			std::snprintf(game::gpGame->mpcModalMessage, sizeof(game::gpGame->mpcModalMessage), "Connection lost");
		}
		game::gpGame->meUiState = UiState::kModal;
		return;
	}
	if (std::optional<int64_t> optionalLoadGeneration = mpClient->DrainLoadNotification(); optionalLoadGeneration.has_value())
	{
		mpClient->miCommittedLoadGeneration = *optionalLoadGeneration;
		ResetForServerLoad();
		game::gpClientSession->ResetSessionForServerLoad();
	}
	game::gpClientSession->ApplyOwnedEntityEvents();
	game::gpClientSession->ProcessReceivedGamePackets();
	game::gpClientSession->ApplyReceivedStaticData();
	ApplyReceivedFullStates();
	ApplyReceivedUpdates();
	PublishPreparedCells();

	SendAckAndFlush();
}

void ClientSessionRuntime::ApplyReceivedFullStates()
{
	// Heap: accepted frames remain owned until matching terrain is ready.
	ScopedSuppressAllocationTracking suppress;
	for (ReceivedCoordFullState& rFullState : mpClient->mReceivedFullStates)
	{
		if (!IsCurrentIdentity(rFullState.identity))
		{
			continue;
		}
		PendingCell& rPending = PendingForIdentity(rFullState.identity);
		if (!rPending.optionalFullState.has_value() || rFullState.iTick > rPending.optionalFullState->iTick)
		{
			rPending.optionalFullState = std::move(rFullState);
		}
	}
	mpClient->mReceivedFullStates.clear();
}

void ClientSessionRuntime::AdoptFullState(ReceivedCoordFullState& rFullState)
{
	GridCoord coordinate = rFullState.identity.coordinate;
	int64_t iTick = rFullState.iTick;

	Cell& rCell = game::gpGame->mCells.try_emplace(coordinate).first->second;

	game::gpClientSession->HydrateReceivedFullState(*rFullState.pFrame);

	if (rCell.iConfirmedTick < 0)
	{
		bool bInitialSetup = (GetConfirmedTick() < 0);

		rCell.iSnapshotHead = 0;
		rCell.ppSnapshots[0] = std::move(rFullState.pFrame);
		rCell.ppSnapshots[0]->postRender.uiSharedCrc = rCell.ppSnapshots[0]->Crc();
		rCell.iSnapshotCount = 1;
		rCell.iConfirmedTick = iTick;
		rCell.iLastFullStateTick = iTick;
		rCell.iConfirmedOffset = 0;

		// A full state carries the server's tick when sent and a paused server sends no delta, so without this
		// seed a load reset or connect while paused leaves no clock reference to bound the simulation ceiling.
		if (miLatestServerTick < 0)
		{
			miLatestServerTick = iTick;
			mLatestServerTickArrival = mpClient->ServerRunningNow();
		}

		// Only the first full state sets the game clock. Start behind the server by the jitter-safety floor,
		// matching EvaluateClock, to avoid a ~150 ms ceiling stall and an initial target-behind error.
		// Clamp the offset to iTick so a freshly loaded server cannot produce a negative simulation tick.
		if (bInitialSetup)
		{
			// iTickWallNanoseconds is one tick's wall duration at the current time scale, so dividing the
			// wall-clock nanosecond numerator by it keeps the tick count correct as the time scale changes.
			int64_t iTickWallNanoseconds = game::gpGame->mTimeStep.SimulationToWall(engine::kTickNanoseconds).count();
			int64_t iInitialTargetBehind = (engine::kiJitterSafetyMicroseconds * 1'000 + iTickWallNanoseconds - 1) / iTickWallNanoseconds;
			int64_t iAppliedBehind = std::min<int64_t>(iInitialTargetBehind, iTick);
			int64_t iTickCounter = iTick - iAppliedBehind;
			ASSERT(iTickCounter >= 0);
			game::gpGame->miTickCounter = iTickCounter;
			game::gpGame->mRenderInterpolation.ResetRenderClock();
		}
	}
	else
	{
		if (iTick <= rCell.iConfirmedTick)
		{
			LOG(kNetwork, kVerbose, "ApplyReceivedFullStates Rejected stale full state Coord: ({},{}) FullStateTick: {} ConfirmedTick: {}", coordinate.iQ, coordinate.iR, iTick, rCell.iConfirmedTick);
			return;
		}

		// Coord already has confirmed state: store as pending for reconcile injection
		rCell.optionalPendingFullState = Cell::PendingFullState
		{
			.iTick = iTick,
			.pFrame = std::move(rFullState.pFrame),
		};
	}
}

bool ClientSessionRuntime::ApplyReceivedUpdates()
{
	// Heap: map insertion for per-frame server updates
	ScopedSuppressAllocationTracking suppress;

	bool bHasNewData = false;
	const std::vector<ClientCoordSlot>& rCoordinateSlots = mpClient->mSubscriptions.mCoordinateSlots;
	std::vector<std::vector<ReceivedCoordUpdate>>& rAllUpdates = mpClient->mReceivedCoordinateUpdates;

	for (int64_t i = 0; i < std::ssize(rCoordinateSlots); ++i)
	{
		std::vector<ReceivedCoordUpdate>& rSlotUpdates = rAllUpdates.at(i);
		if (rSlotUpdates.empty())
		{
			continue;
		}

		for (ReceivedCoordUpdate& rUpdate : rSlotUpdates)
		{
			if (!IsCurrentIdentity(rUpdate.identity))
			{
				continue;
			}
			GridCoord coordinate = rUpdate.identity.coordinate;
			PendingCell& rPending = PendingForIdentity(rUpdate.identity);
			auto it = game::gpGame->mCells.find(coordinate);
			Cell* pCell = it != game::gpGame->mCells.end() && it->second.iConfirmedTick >= 0 ? &it->second : nullptr;
			int64_t iConfirmedTick = pCell != nullptr ? pCell->iConfirmedTick : rPending.optionalFullState.has_value() ? rPending.optionalFullState->iTick : -1;
			if (rUpdate.iTick <= iConfirmedTick)
			{
				continue;
			}

			if (rUpdate.iTick > miLatestServerTick)
			{
				// An arrival never steps the estimate down: a newer tick that arrives below it (an out-of-order
				// arrival, or the first arrival after a gap) backdates the stamp by the lead so the estimate keeps its
				// value. Each later newer arrival restarts the tick phase, dropping the fraction of a tick elapsed, so
				// the lead eases back; a newer tick at or above the estimate clears it. Sampling now before the
				// estimate keeps a tick boundary between the two clock reads from lowering it.
				std::chrono::steady_clock::time_point now = mpClient->ServerRunningNow();
				int64_t iLeadTicks = std::max<int64_t>(0, EstimatedLatestServerTick() - rUpdate.iTick);
				miLatestServerTick = rUpdate.iTick;
				mLatestServerTickArrival = now - iLeadTicks * game::gpGame->mTimeStep.SimulationToWall(engine::kTickNanoseconds);
			}

			int64_t iBufferedCount = pCell != nullptr ? std::ssize(pCell->serverUpdates) : std::ssize(rPending.updates);
			bool bDuplicate = pCell != nullptr ? pCell->serverUpdates.contains(rUpdate.iTick) : rPending.updates.contains(rUpdate.iTick);
			if (bDuplicate)
			{
				continue;
			}
			if (iBufferedCount >= game::kiMaximumBufferedFrames)
			{
				LOG(kNetwork, kWarning, "ClientSession::ApplyReceivedUpdates Buffer full, requesting full-state resync Coord: ({},{}) Size: {} Tick: {}", coordinate.iQ, coordinate.iR, iBufferedCount, rUpdate.iTick);

				// The engine already acked these ticks, so a dropped update would never be resent: abandon the
				// whole drain and take authoritative state instead. Returning here sends exactly one request even
				// when several coords are over budget, and the reset plus the discard below empties every
				// serverUpdates map, so this branch cannot arm again for at least kiMaximumBufferedFrames ticks.
				mpClient->SendResynchronizationRequest();
				game::gpClientSession->ResetCoordinateStatesForResynchronization();
				for (std::vector<ReceivedCoordUpdate>& rDrainedUpdates : rAllUpdates)
				{
					rDrainedUpdates.clear();
				}
				return false;
			}

			if (pCell != nullptr)
			{
				pCell->serverUpdates.try_emplace(rUpdate.iTick, Cell::CoordServerUpdate {.uiSharedCrc = rUpdate.uiSharedCrc, .statusChanges = std::move(rUpdate.statusChanges)});
			}
			else
			{
				rPending.updates.try_emplace(rUpdate.iTick, std::move(rUpdate));
			}
			bHasNewData = true;
		}

		rSlotUpdates.clear();
	}

	return bHasNewData;
}

int64_t ClientSessionRuntime::GetConfirmedTick() const
{
	int64_t iMinimumTick = -1;
	for (const auto& [rCoordinate, rCell] : game::gpGame->mCells)
	{
		if (rCell.iConfirmedTick >= 0 && (iMinimumTick < 0 || rCell.iConfirmedTick < iMinimumTick))
		{
			iMinimumTick = rCell.iConfirmedTick;
		}
	}
	return iMinimumTick;
}

int64_t ClientSessionRuntime::GetClientConfirmedTick() const
{
	auto it = game::gpGame->mCells.find(mClientGridCoordinate);
	if (it == game::gpGame->mCells.end())
	{
		return -1;
	}
	if (it->second.iConfirmedTick < 0)
	{
		return -1;
	}
	return it->second.iConfirmedTick;
}

int64_t ClientSessionRuntime::GetServerUpdateBufferSize() const
{
	int64_t iTotal = 0;
	for (const auto& [rCoordinate, rPending] : mPendingCells)
	{
		iTotal += std::ssize(rPending.updates);
	}
	for (const auto& [rCoordinate, rCell] : game::gpGame->mCells)
	{
		if (rCell.iConfirmedTick >= 0)
		{
			iTotal += static_cast<int64_t>(rCell.serverUpdates.size());
		}
	}
	return iTotal;
}

int64_t ClientSessionRuntime::EstimatedLatestServerTick() const
{
	if (miLatestServerTick < 0)
	{
		return -1;
	}
	// Elapsed time is non-negative, so integer division floors to whole scaled ticks.
	int64_t iTickWallNanoseconds = game::gpGame->mTimeStep.SimulationToWall(engine::kTickNanoseconds).count();
	int64_t iElapsedTicks = std::chrono::duration_cast<std::chrono::nanoseconds>(mpClient->ServerRunningNow() - mLatestServerTickArrival).count() / iTickWallNanoseconds;
	return miLatestServerTick + std::min(iElapsedTicks, kiMaximumEstimatedServerTickLead);
}

void ClientSessionRuntime::SendAckAndFlush()
{
	gpProfileManager->CpuStart(kCpuTimerNetworkSend);
	if (mpClient->SendAcknowledgement())
	{
		mpClient->Flush();
	}
	gpProfileManager->CpuStop(kCpuTimerNetworkSend, CpuStopFlags::kSmoothNow);
}

void ClientSessionRuntime::SetDesiredCoordinates(std::span<const GridCoord> desiredCoordinates, std::string_view reason, int64_t iTick)
{
	bool bChanged = std::ssize(desiredCoordinates) != std::ssize(mDesiredCoordinates);
	if (!bChanged)
	{
		bChanged = !std::ranges::equal(desiredCoordinates, mDesiredCoordinates);
	}
	if (!bChanged)
	{
		return;
	}

	// Heap: sticky-coordinate map insertion and desired-coordinate vector assignment
	ScopedSuppressAllocationTracking suppress;
	std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	for (const GridCoord& rCoordinate : mDesiredCoordinates)
	{
		if (!ContainsCoordinate(desiredCoordinates, rCoordinate))
		{
			mUnwantedTimestamps.try_emplace(rCoordinate, now);
		}
	}
	for (const GridCoord& rCoordinate : desiredCoordinates)
	{
		mUnwantedTimestamps.erase(rCoordinate);
	}
	mDesiredCoordinates.assign(desiredCoordinates.begin(), desiredCoordinates.end());
	LOG(kNetwork, kVerbose, "Desired subscriptions changed Reason: {} Count: {} Tick: {}", reason, std::ssize(desiredCoordinates), iTick);
}

void ClientSessionRuntime::UpdateDesiredCoordinates(std::string_view reason)
{
	std::optional<common::LogTickScope> optionalTickScope;
	InitializeLogTickScope(optionalTickScope);

	common::ScopedWorkbufferArena desiredArena = common::gpThreadLocal->mWorkbuffer.Push();
	if (game::gpGame->HasFocusedClientEntity())
	{
		desiredArena.mBuffer.PushBack(mClientGridCoordinate);
		for (const GridCoord& rCoordinate : std::span<const GridCoord>(mpVisibleNeighbors, static_cast<size_t>(miVisibleNeighborCount)))
		{
			desiredArena.mBuffer.PushBack(rCoordinate);
		}
	}
	else
	{
		desiredArena.mBuffer.PushBack(kOriginCoordinate);
	}

	SetDesiredCoordinates(desiredArena.mBuffer.Span<GridCoord>(), reason, game::gpGame->miTickCounter);
}

void ClientSessionRuntime::SynchronizeSubscriptions()
{
	if (mpClient == nullptr)
	{
		return;
	}
	// Same gate as PollAndDrain, so local subscription bookkeeping continues until the disconnect event is handled.
	if (!(mpClient->mStateFlags & Client::ClientStateFlags::kConnectionAccepted) && !(mStateFlags & ClientSessionStateFlags::kConnectionWasAccepted))
	{
		return;
	}
	// Heap: subscription queue growth and ENet subscription sends
	ScopedSuppressAllocationTracking suppress;
	common::ScopedWorkbufferArena desiredArena = common::gpThreadLocal->mWorkbuffer.Push();
	for (const GridCoord& rCoordinate : mDesiredCoordinates)
	{
		desiredArena.mBuffer.PushBack(rCoordinate);
	}
	std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	std::erase_if(mUnwantedTimestamps, [&](const std::pair<const GridCoord, std::chrono::steady_clock::time_point>& rPair)
	{
		if (now - rPair.second >= kStickySubscriptionDuration)
		{
			return true;
		}
		desiredArena.mBuffer.PushBack(rPair.first);
		return false;
	});
	const GridCoord* pDesiredCoordinates = desiredArena.mBuffer.Data<GridCoord>();
	int64_t iDesiredCount = desiredArena.mBuffer.Count<GridCoord>();
	UnsubscribeStaleCoordinates(std::span<const GridCoord>(pDesiredCoordinates, iDesiredCount));
	mpClient->mSubscriptions.RecoverTimedOutSubscriptions();
	BuildSubscriptionQueue(std::span<const GridCoord>(pDesiredCoordinates, iDesiredCount));
	TrySubscribeNext();
}

void ClientSessionRuntime::UnsubscribeStaleCoordinates(std::span<const GridCoord> desiredCoordinates)
{
	const std::vector<ClientCoordSlot>& rSlots = mpClient->mSubscriptions.mCoordinateSlots;
	for (int64_t i = 0; i < std::ssize(rSlots); ++i)
	{
		if (!IsSlotActive(rSlots.at(i)))
		{
			continue;
		}
		if (ContainsCoordinate(desiredCoordinates, rSlots.at(i).coordinate))
		{
			continue;
		}
		GridCoord coordinate = rSlots.at(i).coordinate;
		mpClient->SendUnsubscribe(i);
		if (rSlots.at(i).eState == CoordSubscriptionState::kUnsubscribing)
		{
			game::gpGame->mCells.erase(coordinate);
			mPendingCells.erase(coordinate);
		}
	}

	for (const SubscribeRequest& rRecord : mpClient->mSubscriptions.mSubscribeRequests.mRecords)
	{
		if (!(rRecord.flags & SubscribeRequestFlags::kCancelled) &&!ContainsCoordinate(desiredCoordinates, rRecord.coordinate))
		{
			mpClient->mSubscriptions.mSubscribeRequests.Cancel(rRecord.coordinate);
			game::gpGame->mCells.erase(rRecord.coordinate);
			mPendingCells.erase(rRecord.coordinate);
		}
	}
}

void ClientSessionRuntime::BuildSubscriptionQueue(std::span<const GridCoord> desiredCoordinates)
{
	mSubscriptionQueue.clear();
	for (const GridCoord& rCoordinate : desiredCoordinates)
	{
		if (!HoldsSlotOrRequest(rCoordinate))
		{
			mSubscriptionQueue.push_back(rCoordinate);
		}
	}
}

void ClientSessionRuntime::TrySubscribeNext()
{
	if (!(mpClient->mStateFlags & Client::ClientStateFlags::kConnected))
	{
		return;
	}
	while (!mSubscriptionQueue.empty())
	{
		if (!mpClient->SendSubscribe(mSubscriptionQueue.front()))
		{
			if (!(mStateFlags & ClientSessionStateFlags::kNoFreeSlotLogged))
			{
				mStateFlags.Set(ClientSessionStateFlags::kNoFreeSlotLogged);
				LOG(kNetwork, kWarning, "ClientSessionRuntime no free subscription slot Pending: {}", std::ssize(mSubscriptionQueue));
			}
			return;
		}
		mSubscriptionQueue.erase(mSubscriptionQueue.begin());
	}
	mStateFlags.Set(ClientSessionStateFlags::kNoFreeSlotLogged, false);
}

void ClientSessionRuntime::ClearSubscriptionState()
{
	mPendingCells.clear();
	mDesiredCoordinates.clear();
	mUnwantedTimestamps.clear();
	mSubscriptionQueue.clear();
	miVisibleNeighborCount = 0;
}

void ClientSessionRuntime::ComputeActiveSet()
{
	// Heap: mActiveCoordinates vector clear/push_back may allocate. Persists as Game member across frame updates
	ScopedSuppressAllocationTracking suppress;

	PollTerrainPreparation();
	PublishPreparedCells();

	if (!(game::gpGame->mGameFlags & GameFlags::kMainMenu))
	{
		game::gpGame->mActiveCoordinates.clear();
		for (const auto& [rCoordinate, rCell] : game::gpGame->mCells)
		{
			if (rCell.iConfirmedTick >= 0 || rCoordinate == mClientGridCoordinate)
			{
				game::gpGame->mActiveCoordinates.push_back(rCoordinate);
			}
		}

		if (!game::gpGame->mCells.contains(mClientGridCoordinate))
		{
			StageLocalCell(mClientGridCoordinate);
		}
		if (!std::ranges::contains(game::gpGame->mActiveCoordinates, mClientGridCoordinate))
		{
			if (game::gpGame->mCells.contains(gpCamera->mBasisCoordinate) && !std::ranges::contains(game::gpGame->mActiveCoordinates, gpCamera->mBasisCoordinate))
			{
				game::gpGame->mActiveCoordinates.push_back(gpCamera->mBasisCoordinate);
			}
		}

		miVisibleNeighborCount = 0;
		if (game::gpGame->HasFocusedClientEntity())
		{
			// The cell loaded area, packed (minX, maxY, maxX, minY): the world framing's footprint, so a framing
			// override (the map) loads no extra cells, centered on the camera's subscription center.
			const XMFLOAT4& rf4CellLoadedArea = gpCamera->mf4CellLoadedArea;
			// The cell loaded area is in the camera basis cell's frame, which is not always the client cell: it lags a
			// client-cell change and can be another coord entirely while render-camera selection falls back. Each
			// neighbour hexagon is therefore centered at that neighbour's own offset from the camera basis, so both
			// sides of the test are always in the same frame.
			auto EnsureNeighbor = [&](GridCoord neighbor)
			{
				if (!game::gpGame->mCells.contains(neighbor))
				{
					StageLocalCell(neighbor);
				}
				else if (!std::ranges::contains(game::gpGame->mActiveCoordinates, neighbor))
				{
					game::gpGame->mActiveCoordinates.push_back(neighbor);
				}
			};

			// Edge-neighbour-only clamp: at wide zoom the cell loaded area may extend past the six edge neighbours;
			// only that ring is ever newly subscribed.
			for (const common::HexDirection& rDirection : kCellDirections.pEntries)
			{
				// A cell at the numeric edge of the grid has no neighbour in that direction; skip it rather than wrap
				// to the opposite end.
				GridCoord neighbor {};
				if (!TryAddGridCoordinate(mClientGridCoordinate, rDirection.iDeltaQ, rDirection.iDeltaR, neighbor))
				{
					continue;
				}
				if (common::RectangleOverlapsHex(rf4CellLoadedArea, CellCenterOffset(gpCamera->mBasisCoordinate, neighbor), kCellDirections))
				{
					mpVisibleNeighbors[miVisibleNeighborCount++] = neighbor;
					EnsureNeighbor(neighbor);
				}
			}
		}

	}
	else
	{
		game::gpGame->mActiveCoordinates.clear();
		game::gpGame->mActiveCoordinates.push_back(mClientGridCoordinate);
	}

	std::erase_if(mPendingCells, [&](const std::pair<const GridCoord, PendingCell>& rPair)
	{
		const PendingCell& rPending = rPair.second;
		if (rPending.identity.iSlot >= 0)
		{
			return !IsCurrentIdentity(rPending.identity);
		}
		return rPair.first != mClientGridCoordinate && !ContainsCoordinate(std::span<const GridCoord>(mpVisibleNeighbors, static_cast<size_t>(miVisibleNeighborCount)), rPair.first) && !HoldsSlotOrRequest(rPair.first);
	});
	StartTerrainPreparation();

	// Delete local-only cells outside the active set, preserve network-subscribed cells. A cell whose coordinate holds an
	// active subscription slot or a live subscribe request counts as subscribed even while unconfirmed (such as a local
	// cell awaiting its first authoritative full state), so it and its static data live as long as that slot or request.
	std::erase_if(game::gpGame->mCells, [&](const std::pair<const GridCoord, Cell>& rPair)
	{
		return !std::ranges::contains(game::gpGame->mActiveCoordinates, rPair.first) && !HoldsSlotOrRequest(rPair.first);
	});

	ASSERT(std::ranges::count_if(game::gpGame->mCells, [&](const std::pair<const GridCoord, Cell>& rPair)
	{
		return rPair.second.iConfirmedTick < 0 && !HoldsSlotOrRequest(rPair.first);
	}) <= 2 + common::kiHexDirectionCount);
}

void ClientSessionRuntime::SetClientGridCoordinate(GridCoord coordinate)
{
	if (mStateFlags & ClientSessionStateFlags::kClientGridCoordinatePinned)
	{
		return;
	}
	mClientGridCoordinate = coordinate;
	miVisibleNeighborCount = 0;
}

void ClientSessionRuntime::PinClientGridCoordinate(GridCoord coordinate)
{
	mStateFlags.Set(ClientSessionStateFlags::kClientGridCoordinatePinned, false);
	SetClientGridCoordinate(coordinate);
	mStateFlags.Set(ClientSessionStateFlags::kClientGridCoordinatePinned);
}

StandardMenuState_t ClientSessionRuntime::GetStandardMenuState() const
{
	StandardMenuState_t state;
	state.Set(StandardMenuState::kClientPresent, mpClient != nullptr);
	state.Set(StandardMenuState::kDiscoveryScannerPresent, mpDiscoveryScanner != nullptr);
	state.Set(StandardMenuState::kServerDiscovered, mStateFlags & ClientSessionStateFlags::kServerDiscovered);
	// Set only while a client exists, so the menu can test this bit on its own.
	state.Set(StandardMenuState::kConnectionAccepted, mpClient != nullptr && (mpClient->mStateFlags & Client::ClientStateFlags::kConnectionAccepted));
	// Set in every agent launch, so whether a harness client auto-connects never depends on the build's kbAutoConnect.
	state.Set(StandardMenuState::kAutoConnect, kbAutoConnect || gLaunchOptions.iAgentPort != 0);
	return state;
}

std::chrono::nanoseconds ClientSessionRuntime::EvaluateClock(int64_t iPreReconcileTick)
{
	if (miLatestServerTick < 0 || mpClient == nullptr)
	{
		miLowerTargetBehindStreakStartTick = -1;
		return 0ns;
	}
	bool bHasActiveSlot = std::ranges::any_of(mpClient->mSubscriptions.mCoordinateSlots, [](const ClientCoordSlot& rSlot)
	{
		return rSlot.eState == CoordSubscriptionState::kActive;
	});
	if (!bHasActiveSlot)
	{
		miLatestServerTick = -1;
		miLowerTargetBehindStreakStartTick = -1;
		return 0ns;
	}
	// A streak only means something across continuously observed ticks, so any discontinuity restarts it:
	// a forward clock snap or any backward tick step, and the tick span skipped while an interval had no clock at all.
	bool bTickDiscontinuity = miLastEvaluateClockTick < 0 || iPreReconcileTick < miLastEvaluateClockTick || iPreReconcileTick - miLastEvaluateClockTick >= kiClockSnapThreshold;
	miLastEvaluateClockTick = iPreReconcileTick;
	if (bTickDiscontinuity)
	{
		miLowerTargetBehindStreakStartTick = -1;
	}
	int64_t iJitterMicroseconds = mpClient->mSmoothedJitterMicroseconds.mSmoothedValue;
	// iTickWallNanoseconds is one tick's wall duration at the current time scale, so dividing the
	// wall-clock nanosecond numerator by it keeps the tick count correct as the time scale changes.
	int64_t iTickWallNanoseconds = game::gpGame->mTimeStep.SimulationToWall(engine::kTickNanoseconds).count();
	int64_t iComputedTargetBehind = ((3 * iJitterMicroseconds + kiJitterSafetyMicroseconds) * 1'000 + iTickWallNanoseconds - 1) / iTickWallNanoseconds;
	if (miCurrentTargetBehind == 0)
	{
		miCurrentTargetBehind = iComputedTargetBehind;
		miLowerTargetBehindStreakStartTick = -1;
	}
	else if (iComputedTargetBehind > miCurrentTargetBehind)
	{
		// One tick per call: raising the target lowers the sim ceiling by the same amount, so a multi-tick
		// raise can drop the ceiling below the sim and stall it.
		++miCurrentTargetBehind;
		miLowerTargetBehindStreakStartTick = -1;
	}
	else if (iComputedTargetBehind < miCurrentTargetBehind)
	{
		if (miLowerTargetBehindStreakStartTick < 0)
		{
			miLowerTargetBehindStreakStartTick = iPreReconcileTick;
		}
		else if (iPreReconcileTick - miLowerTargetBehindStreakStartTick >= kiLowerTargetBehindStreakTicks)
		{
			miCurrentTargetBehind = iComputedTargetBehind;
			miLowerTargetBehindStreakStartTick = -1;
		}
	}
	else
	{
		miLowerTargetBehindStreakStartTick = -1;
	}
	miClockTargetBehind = miCurrentTargetBehind;
	int64_t iEstimatedLatestServerTick = EstimatedLatestServerTick();
	miClockOffset = iPreReconcileTick - iEstimatedLatestServerTick;
	miClockError = iPreReconcileTick - (iEstimatedLatestServerTick - miCurrentTargetBehind);
	bool bPeriodic = iPreReconcileTick % (game::kiTickRate * 32) == 0 && iPreReconcileTick != miLastPeriodicClockLogTick;
	bool bError = std::abs(miClockError) >= 4 && iPreReconcileTick != miLastClockErrorLogTick;
	if (miCurrentTargetBehind != miLastLoggedClockTargetBehind || bPeriodic || bError)
	{
		LOG(kNetwork, kVerbose, "ClockSync TargetBehind: {} Error: {} Offset: {} JitterUs: {} LatestServer: {} SimTick: {}", miCurrentTargetBehind, miClockError, miClockOffset, iJitterMicroseconds, iEstimatedLatestServerTick, iPreReconcileTick);
		miLastLoggedClockTargetBehind = miCurrentTargetBehind;
		if (bPeriodic)
		{
			miLastPeriodicClockLogTick = iPreReconcileTick;
		}
		if (bError)
		{
			miLastClockErrorLogTick = iPreReconcileTick;
		}
	}
	if (std::abs(miClockError) < 4)
	{
		miLastClockErrorLogTick = -1;
	}
	int64_t iSteps = std::clamp(miClockError, -4i64, 4i64);
	int64_t iDivisor = std::abs(miClockError) >= 4 ? 8 : 64;
	return std::chrono::nanoseconds(-iSteps * kTickNanoseconds.count() / iDivisor);
}

void ClientSessionRuntime::ApplyClockCorrection(int64_t iPreReconcileTick)
{
	std::chrono::nanoseconds clockCorrectionNanoseconds = EvaluateClock(iPreReconcileTick);
	gpProfileManager->SetClockCorrection(miClockOffset, miClockTargetBehind, miClockError);

	if (miClockError <= -kiClockSnapThreshold)
	{
		// Snap forward only: a sim far behind the servo target jumps to it. A sim ahead is held by the
		// ceiling and the gradual correction instead, because a backward snap would drop the tick below
		// ring frames already simulated and rendered.
		int64_t iEstimatedLatestServerTick = EstimatedLatestServerTick();
		int64_t iSnapTick = iEstimatedLatestServerTick - miCurrentTargetBehind;
		LOG(kNetwork, kWarning, "ClientSessionRuntime::ApplyClockCorrection Clock snap OldTick: {} NewTick: {} LatestServerTick: {} TargetBehind: {}", iPreReconcileTick, iSnapTick, iEstimatedLatestServerTick, miCurrentTargetBehind);
		int64_t iTickCounter = iSnapTick;
		ASSERT(iTickCounter >= 0);
		game::gpGame->miTickCounter = iTickCounter;
		game::gpGame->mTimeStep.mTickRemainderNanoseconds = 0ns;
		game::gpGame->mRenderInterpolation.ResetRenderClock();
		miClockError = 0;
	}
	else
	{
		game::gpGame->mTimeStep.mTickRemainderNanoseconds = std::max(0ns, game::gpGame->mTimeStep.mTickRemainderNanoseconds + clockCorrectionNanoseconds);
	}
}

} // namespace engine

#endif // BT_CLIENT
