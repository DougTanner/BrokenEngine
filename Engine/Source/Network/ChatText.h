#pragma once

namespace engine
{

// True when text is 1 to ClientChatMessage::kiMaxTextBytes bytes of well-formed UTF-8 (Unicode Table 3-7) holding no
// C0, DEL, or C1 control code point.
bool IsValidChatText(std::string_view text);

// Strips leading and trailing ASCII space (' ', 0x20).
std::string_view TrimPlayerName(std::string_view name);

// True when name is 1 to ClientSetPlayerNameMessage::kiMaxNameBytes printable ASCII bytes (0x20..0x7E)
// with no leading or trailing space and no consecutive spaces.
bool IsValidPlayerName(std::string_view name);

} // namespace engine
