#include "Smoothed.h"

namespace common
{

void InTheLastSecond::Set(int64_t iCount)
{
	std::chrono::steady_clock::time_point timePointCurrent = std::chrono::steady_clock::now();
	if (miCount == kiCapacity)
	{
		miHead = (miHead + 1) % kiCapacity;
		--miCount;
	}
	mpFramesInTheLastSecond[(miHead + miCount) % kiCapacity] = {timePointCurrent, iCount};
	++miCount;
	while (miCount > 0 && std::chrono::duration_cast<std::chrono::nanoseconds>(timePointCurrent - mpFramesInTheLastSecond[miHead].first) > 1'000'000'000ns)
	{
		miHead = (miHead + 1) % kiCapacity;
		--miCount;
	}
}

int64_t InTheLastSecond::Get()
{
	if (miCount == 0)
	{
		return 0;
	}

	// Set expires samples only as it adds one, so a counter whose writer has stopped is judged by its newest sample
	if (std::chrono::steady_clock::now() - mpFramesInTheLastSecond[(miHead + miCount - 1) % kiCapacity].first > 1'000'000'000ns)
	{
		return 0;
	}

	int64_t iTotal = 0;
	for (int64_t i = 0; i < miCount; ++i)
	{
		iTotal += mpFramesInTheLastSecond[(miHead + i) % kiCapacity].second;
	}
	return iTotal;
}

} // namespace common
