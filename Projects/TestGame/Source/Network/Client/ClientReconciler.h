#pragma once

#if defined(BT_CLIENT)

#include "Network/Client/ReconcileReplay.h"

namespace game
{

class ClientReconciler
{
public:

	ClientReconciler() = default;
	~ClientReconciler() = default;

	engine::ReconcileDesyncInfo Run();
	void Reset();

private:

	engine::ReconcileDispatcher mDispatcher;
	float mfLastLoggedVisualErrorDelta = 0.0f;
	int64_t miLastVisualErrorLogTick = -1'000;
};

} // namespace game

#endif // BT_CLIENT
