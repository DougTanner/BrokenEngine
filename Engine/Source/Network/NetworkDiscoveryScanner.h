#pragma once

#if defined(BT_CLIENT)

namespace engine
{

class NetworkDiscoveryScanner
{
public:

	NetworkDiscoveryScanner();
	~NetworkDiscoveryScanner();

	void Poll();

	bool IsScanning();
	enum class DiscoveryScannerFlags : uint8_t
	{
		kFound        = 1 << 1,
		kLastPingSent = 1 << 2,
	};

private:

	void SendPing(int64_t iAddress);

	SOCKET muiSocket = INVALID_SOCKET;
	common::Timer mTimer;

public:

	common::Flags<DiscoveryScannerFlags> mFlags;
	char mpcFoundAddress[16] {};
};

} // namespace engine

#endif // BT_CLIENT
