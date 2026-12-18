#include "StringUtils.h"

namespace common
{

std::string ToString(std::wstring_view wideChars)
{
	if (wideChars.empty())
	{
		return {};
	}

	int64_t iSize = WideCharToMultiByte(CP_UTF8, 0, wideChars.data(), static_cast<int>(wideChars.size()), nullptr, 0, nullptr, nullptr);
	std::string result(static_cast<std::string::size_type>(iSize), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wideChars.data(), static_cast<int>(wideChars.size()), result.data(), static_cast<int>(iSize), nullptr, nullptr);
	return result;
}

int64_t GetSystemAnsiCodePage()
{
	static int64_t siCodePage = []()
	{
		DWORD uiCodePage = 0;
		VERIFY_SUCCESS(GetLocaleInfoEx(LOCALE_NAME_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER, reinterpret_cast<LPWSTR>(&uiCodePage), sizeof(uiCodePage) / sizeof(wchar_t)) != 0);
		return static_cast<int64_t>(uiCodePage);
	}();
	return siCodePage;
}

std::wstring Utf8ToWide(std::string_view value)
{
	if (value.empty())
	{
		return {};
	}
	int64_t iCharacters = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
	if (iCharacters == 0)
	{
		int64_t iCodePage = GetSystemAnsiCodePage();
		iCharacters = MultiByteToWideChar(static_cast<UINT>(iCodePage), 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
		std::wstring wideValue(static_cast<size_t>(iCharacters), L'\0');
		MultiByteToWideChar(static_cast<UINT>(iCodePage), 0, value.data(), static_cast<int>(value.size()), wideValue.data(), static_cast<int>(iCharacters));
		return wideValue;
	}
	std::wstring wideValue(static_cast<size_t>(iCharacters), L'\0');
	MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), wideValue.data(), static_cast<int>(iCharacters));
	return wideValue;
}

int64_t Utf8CutSize(std::string_view text, int64_t iMaximumSize)
{
	if (std::ssize(text) <= iMaximumSize)
	{
		return std::ssize(text);
	}

	int64_t iSize = iMaximumSize;
	// A continuation byte (10xxxxxx) at the cut belongs to the code point before it.
	while (iSize > 0 && (static_cast<uint8_t>(text[static_cast<size_t>(iSize)]) & 0xC0) == 0x80)
	{
		--iSize;
	}
	return iSize;
}

std::string ErrorMessage(const std::error_code& rError)
{
	return ToString(Utf8ToWide(rError.message()));
}

std::string ToLower(std::string_view chars)
{
	std::string output(chars);
	std::transform(output.begin(), output.end(), output.begin(), [](unsigned char uiChar)
	{
		return static_cast<char>((uiChar >= 'A' && uiChar <= 'Z') ? uiChar + ('a' - 'A') : uiChar);
	});
	return output;
}

std::string PathToCppVariable(std::string_view path)
{
	std::string output(path);
	std::erase_if(output, [](char cCharacter)
	{
		unsigned char uiChar = static_cast<unsigned char>(cCharacter);
		return !((uiChar >= 'A' && uiChar <= 'Z') || (uiChar >= 'a' && uiChar <= 'z') || (uiChar >= '0' && uiChar <= '9') || uiChar == '_');
	});
	return output;
}

} // namespace common
