#pragma once

namespace common
{

// Zero-allocation hex conversion. Writes "0x" + uppercase hex digits + null terminator.
// Returns buffer data pointer for convenience.
template<std::unsigned_integral T, size_t N>
char* ToHex(std::span<char, N> pcBuffer, T uiValue)
{
	static_assert(N >= 2 + sizeof(T) * 2 + 1, "Buffer too small for ToHex output");
	static constexpr char kpcDigits[] = "0123456789ABCDEF";
	pcBuffer[0] = '0';
	pcBuffer[1] = 'x';
	static constexpr int64_t kiDigits = sizeof(T) * 2;
	for (int64_t i = kiDigits - 1; i >= 0; --i)
	{
		pcBuffer[2 + i] = kpcDigits[uiValue & 0xF];
		uiValue >>= 4;
	}
	pcBuffer[2 + kiDigits] = '\0';
	return pcBuffer.data();
}

// Converts UTF-16 text to UTF-8 with Win32 WideCharToMultiByte.
std::string ToString(std::wstring_view wideChars);

// Returns the system default locale's ANSI code page, which CP_ACP does not name in a process whose manifest sets a UTF-8 active code page.
int64_t GetSystemAnsiCodePage();

// Converts UTF-8 text to UTF-16, decoding the whole text with the system ANSI code page instead when it is not valid UTF-8.
std::wstring Utf8ToWide(std::string_view value);

// Returns the largest byte count up to iMaximumSize that does not end inside a UTF-8 multi-byte sequence.
int64_t Utf8CutSize(std::string_view text, int64_t iMaximumSize);

// Returns rError.message() as UTF-8, decoding non-UTF-8 text with the system ANSI code page.
std::string ErrorMessage(const std::error_code& rError);

// Splits rString at each rDelimiter and appends the remaining suffix.
template<typename T>
std::vector<T> Split(const T& rString, const T& rDelimiter)
{
	int64_t iStart = 0;
	int64_t iEnd = 0;
	int64_t iDelimiterLength = rDelimiter.length();
	T token;

	std::vector<T> splits;
	while ((iEnd = rString.find(rDelimiter, iStart)) != T::npos)
	{
		token = rString.substr(iStart, iEnd - iStart);
		iStart = iEnd + iDelimiterLength;
		splits.push_back(std::move(token));
	}
	splits.push_back(rString.substr(iStart));
	return splits;
}

// Locale-independent: converts ASCII uppercase letters to lowercase and leaves other bytes unchanged.
std::string ToLower(std::string_view chars);

// Keeps ASCII letters, digits, and underscores independently of locale. The mapping is many-to-one;
// callers must check uniqueness and prefix the result to form a C++ identifier.
std::string PathToCppVariable(std::string_view path);

} // namespace common
