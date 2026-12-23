#pragma once

namespace common
{

using crc_t = uint64_t;

template<int64_t N>
struct FixedString
{
	char pcData[N] {};

	constexpr FixedString(const char (&str)[N])
	{
		std::copy(std::begin(str), std::end(str), std::begin(pcData));
	}

	constexpr operator const char*() const
	{
		return pcData;
	}
};

// kCrcSeed and kCrcMultiplier are defined here and shared by the runtime constexpr Crc and the
// consteval CrcConsteval wrapper, so the two evaluation paths can never diverge.
inline constexpr crc_t kCrcSeed = 0xabcdef123456789a;
inline constexpr crc_t kCrcMultiplier = 0x123456789abcdef1;
// Changing these constants or the mixing fold below alters every persisted/replicated CRC — bump the
// save/replay version gate game::Frame::kiVersion in the same change. That gate is the only signal
// separating "data desynced" from "checksum algorithm changed" (skip it and straddling replays false-desync).

// Custom 64-bit hash used for asset identification and lookup; it is not standard CRC32/64.
constexpr crc_t Crc(std::string_view data)
{
	crc_t crc = kCrcSeed;
	// Unsigned-byte conversion keeps high-bit input stable across char signedness; static_cast keeps the fold constexpr-evaluable. The 8-byte unroll preserves per-byte fold order.
	const char* pBytes = data.data();
	int64_t iSize = static_cast<int64_t>(data.size());
	int64_t i = 0;
	for (; i + 8 <= iSize; i += 8)
	{
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 0])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 1])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 2])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 3])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 4])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 5])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 6])) * kCrcMultiplier;
		crc = (crc ^ static_cast<unsigned char>(pBytes[i + 7])) * kCrcMultiplier;
	}
	for (; i < iSize; ++i)
	{
		crc = (crc ^ static_cast<unsigned char>(pBytes[i])) * kCrcMultiplier;
	}
	return crc;
}

consteval crc_t CrcConsteval(std::string_view data)
{
	return Crc(data);
}
static_assert(Crc("test") == CrcConsteval("test"), "CRC functions must produce identical results");

// Hashes native object representations, including padding and float bit patterns; use layout-stable,
// padding-free or deterministically-zeroed data.
template<typename T>
inline crc_t Crc(std::span<const T> values)
{
	static_assert(std::is_trivially_copyable_v<T>, "Type must be trivially copyable");
	return Crc(std::string_view(reinterpret_cast<const char*>(values.data()), values.size_bytes()));
}

// NotStringLike keeps this overload from competing with the string_view overload's implicit conversions.
template<typename T>
concept NotStringLike = !std::is_convertible_v<T, std::string_view>;

// String-like types use the string_view overload, and XMVECTOR requires its dedicated overload with no
// generic fallback. Hashing includes native padding and float bit patterns; pass value-initialized,
// padding-free or deterministically-zeroed objects.
template <typename T> requires NotStringLike<T>
	&& (!std::is_pointer_v<std::remove_cvref_t<T>>)
	&& (!std::is_same_v<std::remove_cvref_t<T>, XMVECTOR>)
inline crc_t XM_CALLCONV Crc(const T& rIn)
{
	static_assert(std::is_trivially_copyable_v<T>, "Type must be trivially copyable to hash by byte reinterpretation");
	return Crc(std::string_view(reinterpret_cast<const char*>(&rIn), sizeof(rIn)));
}

// XMVECTOR overload - stores to XMFLOAT4 for consistent hashing
inline crc_t XM_CALLCONV Crc(FXMVECTOR vecIn)
{
	XMFLOAT4 f4Temp;
	XMStoreFloat4(&f4Temp, vecIn);
	return Crc(f4Temp);
}

} // namespace common
