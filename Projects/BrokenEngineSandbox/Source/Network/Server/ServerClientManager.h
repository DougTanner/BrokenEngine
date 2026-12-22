#pragma once

#if defined(BT_SERVER)

namespace game
{

class ServerClientManager
{
public:

	void NewClients();
	void OnClientDisconnected(int64_t iClientId, const engine::ClientGuid& rClientGuid);
	void ResetState();

	std::unordered_set<int64_t> mProcessedClientIds;
};

} // namespace game

#endif // BT_SERVER
