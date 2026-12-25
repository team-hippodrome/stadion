// The launcher's text in the player's language: translation/launcher.csv (packed into stadion.o2r), one row per string
// and a column per supported language. The language is the one picked in the launcher (gLauncher.Language), else the
// system's (launcher_language.h). It is separate from the game's text language (language_prompt.h).
#pragma once

#include <initializer_list>
#include <string>
#include <vector>

namespace Port {

// "" follows the system; else a code of hu_language_codes (en, es, jp, pt, de, ko, fr, it)
std::string LauncherLanguageSetting();
void SetLauncherLanguage(const std::string& code);
// the system's language as the launcher resolves it (PORT_LOCALE, a comma separated list, overrides it: a test aid)
std::string LauncherSystemLanguage();
// the language in use
std::string LauncherLanguage();

// launcher.csv's cell for `id` in the language in use, with {0}, {1} ... replaced by args. The English cell when that
// language's is empty; `id` itself when there is no such row.
std::string Tr(const char* id, std::initializer_list<std::string> args = {});
// A message that code without the table wrote in English (launcher_files.cpp, launcher_reliability.cpp, CheckRom ...):
// the MSG_ row whose English cell it matches, translated ({0} stands for any text, itself a message or a path). The
// message unchanged when no row matches.
std::string TrMessage(const std::string& english);

// A text of the battle rules (rules/rules.json) in the language in use: translation/rules.csv has a row for each,
// found by its English text. The English when there is none.
std::string TrRule(const char* english);

// Every character the launcher needs beyond Latin-1 for `code`, as UTF-8 (the fonts' glyphs)
std::string LauncherTextCharacters(const std::string& code);

} // namespace Port
