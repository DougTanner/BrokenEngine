#include "Ui/LocalizationBase.h"

namespace engine
{

// The deduced outer extent lets the row-count assertion detect missing or extra string rows.
static char32_t sppTranslatedStrings[][kiLanguageCount][256]
{
	// kStringDefaults
	{
		U"RESET TO DEFAULT", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringGameSettings (machine translations — needs localization pass)
	{
		U"GAME SETTINGS", // English
		U"游戏设置", // Chinese
		U"AJUSTES DEL JUEGO", // Spanish
		U"AJUSTES DO JOGO", // Portuguese
		U"PARAMÈTRES DU JEU", // French
		U"SPIELEINSTELLUNGEN", // German
	},
	// kStringMainMenu
	{
		U"MAIN MENU", // English
		U"主菜单", // Chinese
		U"MENÚ PRINCIPAL", // Spanish
		U"MENU PRINCIPAL", // Portuguese
		U"MENU PRINCIPAL", // French
		U"HAUPTMENÜ", // German
	},
	// kStringGraphics
	{
		U"GRAPHICS", // English
		U"图形", // Chinese
		U"GRÁFICOS", // Spanish
		U"GRÁFICOS", // Portuguese
		U"GRAPHIQUE", // French
		U"GRAFIK", // German
	},
	// kStringLocalServer
	{
		U"LOCAL SERVER", // English
		U"本地服务器", // Chinese
		U"SERVIDOR LOCAL", // Spanish
		U"SERVIDOR LOCAL", // Portuguese
		U"SERVEUR LOCAL", // French
		U"LOKALER SERVER", // German
	},
	// kStringRemoteServer
	{
		U"REMOTE SERVER", // English
		U"远程服务器", // Chinese
		U"SERVIDOR REMOTO", // Spanish
		U"SERVIDOR REMOTO", // Portuguese
		U"SERVEUR DISTANT", // French
		U"REMOTE-SERVER", // German
	},
	// kStringResume
	{
		U"Resume", // English
		U"重新开始", // Chinese
		U"Reanudar", // Spanish
		U"Retomar", // Portuguese
		U"Recommencer", // French
		U"Wieder aufnehmen", // German
	},
	// kStringAudio
	{
		U"AUDIO", // English
		U"音频", // Chinese
		U"AUDIO", // Spanish
		U"ÁUDIO", // Portuguese
		U"AUDIO", // French
		U"AUDIO", // German
	},
	// kStringQuit
	{
		U"QUIT", // English
		U"辞职", // Chinese
		U"RENUNCIAR", // Spanish
		U"SAIR", // Portuguese
		U"QUITTER", // French
		U"VERLASSEN", // German
	},
	// kStringPaused (machine translations — needs localization pass)
	{
		U"PAUSED", // English
		U"已暂停", // Chinese
		U"PAUSADO", // Spanish
		U"PAUSADO", // Portuguese
		U"EN PAUSE", // French
		U"PAUSIERT", // German
	},
	// kStringKeybinds
	{
		U"KEYBINDS", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringFullscreen
	{
		U"TOGGLE FULLSCREEN", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringOpenChat
	{
		U"OPEN CHAT", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringScreenshot
	{
		U"SCREENSHOT", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringToggleObserver
	{
		U"TOGGLE OBSERVER", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringCameraForward
	{
		U"CAMERA FORWARD", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringCameraBack
	{
		U"CAMERA BACK", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringCameraLeft
	{
		U"CAMERA LEFT", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringCameraRight
	{
		U"CAMERA RIGHT", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringUnbound
	{
		U"UNBOUND", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringPressKey
	{
		U"PRESS A KEY...", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringPressButton
	{
		U"PRESS BUTTON", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringPrimary
	{
		U"PRIMARY", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringSecondary
	{
		U"SECONDARY", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringGamepad
	{
		U"GAMEPAD", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringPlayerName
	{
		U"PLAYER NAME", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringSave
	{
		U"SAVE", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
	// kStringCancel
	{
		U"CANCEL", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},

	// kCount
	{
		U"", // English
		U"", // Chinese
		U"", // Spanish
		U"", // Portuguese
		U"", // French
		U"", // German
	},
};
// One outer row per StandardString enumerator plus the trailing all-empty sentinel row; static_assert catches a dropped
// row, which would otherwise silently shift every later string's translations. (Inner [kiLanguageCount][256] extents are
// fixed by the array type, so per-language drift within a row stays a positional authoring contract.)
static_assert(std::size(sppTranslatedStrings) == static_cast<size_t>(StandardString::kCount) + 1);

std::u32string_view TranslatedString(StandardString eString)
{
	if (sppTranslatedStrings[static_cast<size_t>(eString)][static_cast<size_t>(geLanguage)][0] == 0) [[unlikely]]
	{
		return sppTranslatedStrings[static_cast<size_t>(eString)][static_cast<size_t>(Language::kEnglish)];
	}

	return sppTranslatedStrings[static_cast<size_t>(eString)][static_cast<size_t>(geLanguage)];
}

void InitializeLocalization()
{
	std::setlocale(LC_ALL, "en_US.utf8");
	for (int64_t i = 0; i < static_cast<int64_t>(StandardString::kCount); ++i)
	{
		for (int64_t j = 0; j < kiLanguageCount; ++j)
		{
			int64_t k = 0;
			while (sppTranslatedStrings[i][j][k] != 0)
			{
				sppTranslatedStrings[i][j][k] = std::towupper(static_cast<wint_t>(sppTranslatedStrings[i][j][k]));
				++k;
			}
		}
	}
}

} // namespace engine
