#include "FleetSelection.h"

#if defined(BT_CLIENT)

#include "Graphics/Camera.h"
#include "Network/Client/ClientSession.h"
#include "Game.h"

namespace game
{

bool InvalidateFlagshipSubscriptionIfChanged(engine::GlobalId previousFlagshipIdentifier)
{
	if (gpGame->ClientFlagshipIdentifier() != previousFlagshipIdentifier)
	{
		static_cast<Camera&>(*engine::gpCamera).ClearSubscriptionAnchor();
		gpClientSession->mpRuntime->miVisibleNeighborCount = 0;
		return true;
	}
	return false;
}

static void AnchorClientGridCoordinateToFlagship()
{
	engine::GlobalId flagshipGlobalIdentifier = gpGame->ClientFlagshipIdentifier();
	if (flagshipGlobalIdentifier.iValue != 0)
	{
		auto ownedIt = std::ranges::find(gpGame->mClientOwnedEntities, flagshipGlobalIdentifier, &engine::OwnedEntity::globalId);
		gpClientSession->mpRuntime->SetClientGridCoordinate(ownedIt->coord);
	}
	else
	{
		gpClientSession->mpRuntime->SetClientGridCoordinate({});
	}
}

void FleetSelection::AutoSelectFirstAliveMember()
{
	mFocusedMemberGlobalId = {};
	gpClientSession->mpRuntime->SetClientGridCoordinate({});
	const Fleet* pFleet = FocusedFleet();
	for (const FleetMember& rMember : pFleet->members)
	{
		if (!(rMember.flags & FleetMemberFlags::kIsDead))
		{
			SelectOwnedEntityInFleet(rMember.globalId);
			return;
		}
	}
}

void FleetSelection::FocusNextFleet()
{
	if (miFocusedFleetIndex < std::ssize(mClientFleets) - 1)
	{
		engine::GlobalId previousFlagshipIdentifier = gpGame->ClientFlagshipIdentifier();
		++miFocusedFleetIndex;
		AutoSelectFirstAliveMember();
		InvalidateFlagshipSubscriptionIfChanged(previousFlagshipIdentifier);
		gpGame->CaptureClientState();
	}
}

void FleetSelection::FocusPreviousFleet()
{
	if (miFocusedFleetIndex > 0)
	{
		engine::GlobalId previousFlagshipIdentifier = gpGame->ClientFlagshipIdentifier();
		--miFocusedFleetIndex;
		AutoSelectFirstAliveMember();
		InvalidateFlagshipSubscriptionIfChanged(previousFlagshipIdentifier);
		gpGame->CaptureClientState();
	}
}

const Fleet* FleetSelection::FocusedFleet() const
{
	if (miFocusedFleetIndex >= 0 && miFocusedFleetIndex < std::ssize(mClientFleets))
	{
		return &mClientFleets.at(static_cast<size_t>(miFocusedFleetIndex));
	}
	return nullptr;
}

void FleetSelection::SelectOwnedEntityInFleet(engine::GlobalId memberGlobalId)
{
	mFocusedMemberGlobalId = memberGlobalId;

	AnchorClientGridCoordinateToFlagship();

	gpGame->CaptureClientState();
}

void FleetSelection::SynchronizeFleets(std::vector<Fleet>&& rFleets)
{
	++miAppliedFleetSyncCount;

	LOG(kNetwork, kVerbose, "SyncFleets Fleets: {} Members: {} FocusedFleet: {} FocusedMember: {}", std::ssize(rFleets), !rFleets.empty() ? std::ssize(rFleets.at(0).members) : 0, miFocusedFleetIndex, mFocusedMemberGlobalId.iValue);

	int64_t iPreviousFleetCount = std::ssize(mClientFleets);
	engine::GlobalId previousFlagshipIdentifier = gpGame->ClientFlagshipIdentifier();
	mClientFleets = std::move(rFleets);

	// Restore from disk-persisted client state on the first sync after FleetSelection::Clear().
	// The remembered FleetGuid identifies which fleet to focus; a ship missing from that fleet falls back to the fleet's flagship here, and the liveness check below replaces a dead one.
	bool bRestoredRemembered = false;
	if (iPreviousFleetCount == 0)
	{
		auto rememberedFleetIt = std::ranges::find(mClientFleets, gpGame->mRememberedFleetGuid, &Fleet::guid);
		if (rememberedFleetIt != mClientFleets.end())
		{
			const Fleet& rFleet = *rememberedFleetIt;
			miFocusedFleetIndex = rememberedFleetIt - mClientFleets.begin();
			// The server's fleet invariant guarantees the flagship names a member.
			mFocusedMemberGlobalId = std::ranges::contains(rFleet.members, gpGame->mRememberedFocusedShipIdentifier, &FleetMember::globalId) ? gpGame->mRememberedFocusedShipIdentifier : rFleet.flagshipGlobalId;
			bRestoredRemembered = true;
		}
	}

	if (!bRestoredRemembered && iPreviousFleetCount < std::ssize(mClientFleets))
	{
		miFocusedFleetIndex = std::ssize(mClientFleets) - 1;
		mFocusedMemberGlobalId = {};
	}

	const Fleet* pFleet = FocusedFleet();
	if (pFleet != nullptr)
	{
		// Only when no member holds focus does the newest take it, so spawning into a fleet keeps the current focus.
		if (!std::ranges::contains(pFleet->members, mFocusedMemberGlobalId, &FleetMember::globalId))
		{
			mFocusedMemberGlobalId = pFleet->members.back().globalId;
		}

		auto focusedIt = std::ranges::find(pFleet->members, mFocusedMemberGlobalId, &FleetMember::globalId);
		if (focusedIt->flags & FleetMemberFlags::kIsDead)
		{
			mFocusedMemberGlobalId = {};
			for (const FleetMember& rMember : pFleet->members)
			{
				if (!(rMember.flags & FleetMemberFlags::kIsDead))
				{
					mFocusedMemberGlobalId = rMember.globalId;
					break;
				}
			}
		}
	}

	AnchorClientGridCoordinateToFlagship();
	InvalidateFlagshipSubscriptionIfChanged(previousFlagshipIdentifier);

	// Capture the final focus for client-state persistence, including server-driven changes.
	gpGame->CaptureClientState();
}

void FleetSelection::Clear()
{
	mClientFleets.clear();
	miFocusedFleetIndex = -1;
	mFocusedMemberGlobalId = {};
	mCreateFleetToggle.Reset();
	mSpawnIntoFleetToggle.Reset();
	mDestroyMemberToggle.Reset();
	mSquadronOrdersToggle.Reset();
	mFleetNavigationControl.Reset();
	mHoldPickFleetGuid = {};
}

} // namespace game

#endif // BT_CLIENT
