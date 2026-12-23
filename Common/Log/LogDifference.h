#pragma once

namespace common
{

inline constinit thread_local const char* gpLogDifferenceContext = "";

struct [[nodiscard]] ScopedLogDifferenceContext
{
	const char* pcPrevious = gpLogDifferenceContext;

	ScopedLogDifferenceContext(const char* pcContext)
	{
		gpLogDifferenceContext = pcContext;
	}

	~ScopedLogDifferenceContext()
	{
		gpLogDifferenceContext = pcPrevious;
	}

	ScopedLogDifferenceContext(const ScopedLogDifferenceContext&) = delete;
	ScopedLogDifferenceContext& operator=(const ScopedLogDifferenceContext&) = delete;
};

// Frame checksums hash bytes, so this compares bytes: -0.0f and 0.0f are equal by value but differ in bytes.
template <typename T>
inline bool BytesEqual(const T& rOne, const T& rTwo)
{
	static_assert(std::is_trivially_copyable_v<T>, "Type must be trivially copyable");
	return std::memcmp(&rOne, &rTwo, sizeof(T)) == 0;
}

// A std::chrono::duration<float> logs its count because std::format rounds a chrono duration and heap-allocates for it.
template <typename T>
inline std::conditional_t<std::is_same_v<T, std::chrono::duration<float>>, float, T> WrapLogDifferenceValue(const T& rValue)
{
	if constexpr (std::is_same_v<T, std::chrono::duration<float>>)
	{
		return rValue.count();
	}
	else
	{
		return rValue;
	}
}

// Non-indexed version for scalar frame fields
template <FixedString NAME, typename T>
inline bool LogDifference(const T& rOne, const T& rTwo)
{
	bool bEqual = BytesEqual(rOne, rTwo);
	if (!bEqual) [[unlikely]]
	{
		LOG(kNetwork, kError, "LogDifferences {} {} Client: {} Server: {}", gpLogDifferenceContext, static_cast<const char*>(NAME), WrapLogDifferenceValue(rOne), WrapLogDifferenceValue(rTwo));
	}

	return bEqual;
}

// Indexed version for collection element fields (pVecPositions[i], etc.)
template <FixedString NAME, typename T>
inline bool LogDifference(int64_t iIndex, const T& rOne, const T& rTwo)
{
	bool bEqual = BytesEqual(rOne, rTwo);
	if (!bEqual) [[unlikely]]
	{
		LOG(kNetwork, kError, "LogDifferences {} {}[{}] Client: {} Server: {}", gpLogDifferenceContext, static_cast<const char*>(NAME), iIndex, WrapLogDifferenceValue(rOne), WrapLogDifferenceValue(rTwo));
	}

	return bEqual;
}

} // namespace common
