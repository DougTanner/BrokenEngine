#include "Pch.h"

#if defined(BT_SERVER)

#include "Network/Server/ServerClientManager.h"

#include "Network/Server/ServerFleetManager.h"
#include "Network/Server/ServerSession.h"

namespace game
{

// NewClients, OnClientDisconnected, and ResetState track handled clients in mProcessedClientIds, which is game-agnostic
// apart from the mpFleetManager calls.
void ServerClientManager::NewClients()
{
	// Heap: processed-client-ID set insert
	ScopedSuppressAllocationTracking suppress;

	std::vector<engine::ClientConnection>& rClients = engine::gpServer->mClients;
	for (const engine::ClientConnection& rClient : rClients)
	{
		if (!rClient.bHandshakeComplete)
		{
			continue;
		}

		if (mProcessedClientIds.contains(rClient.iClientId))
		{
			continue;
		}

		gpServerSession->mpFleetManager->OnClientConnected(rClient.iClientId, rClient.clientGuid);
		mProcessedClientIds.insert(rClient.iClientId);

		if (rClient.ownedEntities.empty())
		{
			LOG(kNetwork, kVerbose, "ServerClientManager::NewClients Client: {} connected with no owned entities", rClient.iClientId);
		}
	}
}

void ServerClientManager::OnClientDisconnected(int64_t iClientId, const engine::ClientGuid& rClientGuid)
{
	LOG(kNetwork, kVerbose, "ServerClientManager::OnClientDisconnected Client: {} OwnedEntities: {}", iClientId, std::ssize(engine::gpServer->FindClient(iClientId)->ownedEntities));
	mProcessedClientIds.erase(iClientId);

	gpServerSession->mpFleetManager->OnClientDisconnected(iClientId, rClientGuid);
}

void ServerClientManager::ResetState()
{
	// Runs after the load rebuilt the owned-entity lists: a client left with no owned entity is handled again by
	// NewClients.
	std::erase_if(mProcessedClientIds, [](int64_t iClientId)
	{
		return engine::gpServer->FindClient(iClientId)->ownedEntities.empty();
	});
}

} // namespace game

#endif // BT_SERVER
