// The first-boot language prompt's logic and strings (language_prompt.h); the launcher draws it (launcher.cpp).
#include "language_prompt.h"
#include "rom_check.h"
#include "file_io.h"

#include <hippodrome/language_prompt.h>

#include <libultraship/libultraship.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <libultraship/bridge/resourcebridge.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace Port {

namespace {

// a code above for a locale (hippodrome/language_prompt.h), "" for any other language
std::string FromIso(const std::string& lang) {
    return hu_language_from_locale(lang.c_str());
}

// translation/port.csv: id -> language -> cell (RFC 4180)
using Table = std::map<std::string, std::map<std::string, std::string>>;

std::vector<std::vector<std::string>> ParseCsvRows(const std::string& text) {
    std::vector<std::vector<std::string>> rows(1);
    std::string cell;
    bool quoted = false;
    for (size_t i = 0; i < text.size(); i++) {
        const char c = text[i];
        if (quoted) {
            if (c == '"' && i + 1 < text.size() && text[i + 1] == '"') {
                cell += '"';
                i++;
            } else if (c == '"') {
                quoted = false;
            } else {
                cell += c;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            rows.back().push_back(cell);
            cell.clear();
        } else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
                i++;
            }
            rows.back().push_back(cell);
            cell.clear();
            rows.emplace_back();
        } else {
            cell += c;
        }
    }
    if (!cell.empty() || !rows.back().empty()) {
        rows.back().push_back(cell);
    }
    if (rows.back().empty()) {
        rows.pop_back();
    }
    return rows;
}

const Table& Strings() {
    static Table table;
    static bool loaded = false;
    if (loaded) {
        return table;
    }
    loaded = true;
    std::string text = ArchiveText("translation/port.csv");
    if (text.empty()) {
        SDL_Log("[language] translation/port.csv is not in pokestadium.o2r: the language prompt is off");
        return table;
    }
    auto rows = ParseCsvRows(text);
    if (rows.empty()) {
        return table;
    }
    const auto& head = rows[0];
    for (size_t r = 1; r < rows.size(); r++) {
        if (rows[r].empty()) continue;
        auto& entry = table[rows[r][0]];
        for (size_t c = 1; c < head.size() && c < rows[r].size(); c++) {
            entry[head[c]] = rows[r][c];
        }
    }
    // the Japanese ROM's kana mode: the in-game strings in its own font's characters (id, kana, note)
    rows = ParseCsvRows(ArchiveText("translation/port_kana.csv"));
    for (size_t r = 1; r < rows.size(); r++) {
        if (rows[r].size() > 1) {
            table[rows[r][0]]["kana"] = rows[r][1];
        }
    }
    return table;
}

std::string Cell(const char* id, const std::string& lang) {
    const Table& t = Strings();
    auto it = t.find(id);
    if (it == t.end()) {
        return id;
    }
    auto cell = it->second.find(lang);
    if (cell != it->second.end() && !cell->second.empty()) {
        return cell->second;
    }
    if (lang == "kana") {
        return Cell(id, "jp");
    }
    cell = it->second.find("en");
    return cell != it->second.end() ? cell->second : std::string(id);
}

std::string LanguageName(const std::string& code, const std::string& in) {
    std::string upper = code;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    return Cell(("LANGUAGE_NAME_" + upper).c_str(), in);
}

} // namespace

std::vector<std::vector<std::string>> ParseCsv(const std::string& text) {
    return ParseCsvRows(text);
}

std::string ArchiveText(const char* path) {
    std::string text;
    auto rm = ResourceGetResourceManager();
    if (rm != nullptr && rm->GetArchiveManager() != nullptr) {
        if (auto file = rm->GetArchiveManager()->LoadFile(path); file && file->Buffer) {
            text.assign(file->Buffer->begin(), file->Buffer->end());
        }
    }
    return text;
}

std::string NativeLanguageName(const std::string& code) {
    std::string upper = code;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return (char)std::toupper(c); });
    return Cell(("LANGUAGE_NATIVE_" + upper).c_str(), code);
}

bool IsOfficialLanguage(const std::string& code) {
    return hu_language_is_official(code.c_str());
}

std::string SystemLanguage() {
    if (const char* forced = getenv("PORT_LOCALE")) {
        return FromIso(std::string(forced, strcspn(forced, ","))); // (a list: launcher_text.cpp)
    }
    int count = 0;
    SDL_Locale** locales = SDL_GetPreferredLocales(&count);
    std::string lang;
    if (locales != nullptr && count > 0 && locales[0] != nullptr && locales[0]->language != nullptr) {
        lang = FromIso(locales[0]->language);
    }
    SDL_free(locales);
    return lang;
}

std::string RomLanguage(const std::string& path) {
    FILE* f = OpenFileUtf8(path.c_str(), "rb");
    if (f == nullptr) {
        return "";
    }
    unsigned char h[0x40] = {};
    const size_t n = fread(h, 1, sizeof h, f);
    fclose(f);
    return n < sizeof h ? std::string() : RomLanguageFromHeader(h);
}

std::string RomLanguageFromHeader(const unsigned char* h) {
    if (h == nullptr || h[0] != 0x80 || h[1] != 0x37) {
        return "";
    }
    // the game code: NPO + region for the Western releases, CP2J for Japan's ポケモンスタジアム２
    if (memcmp(h + 0x3B, "CP2J", 4) == 0) {
        return "jp";
    }
    if (memcmp(h + 0x3B, "NPO", 3) != 0) {
        return "";
    }
    switch (h[0x3E]) {
        case 'E': // USA
        case 'P': // Europe (English)
            return "en";
        case 'F': return "fr";
        case 'D': return "de";
        case 'S': return "es";
        case 'I': return "it";
        default: return "";
    }
}

std::string PortText(const char* id, const std::string& lang, const std::string& rom, const std::string& locale) {
    const std::string text = Cell(id, lang);
    const std::string romName = rom.empty() ? std::string() : LanguageName(rom, lang);
    const std::string localeName = locale.empty() ? std::string() : LanguageName(locale, lang);
    const char* romArg = rom.empty() ? nullptr : romName.c_str();
    const char* localeArg = locale.empty() ? nullptr : localeName.c_str();
    std::string out(hu_language_prompt_format(text.c_str(), romArg, localeArg, nullptr, 0) + 1, '\0');
    out.resize(hu_language_prompt_format(text.c_str(), romArg, localeArg, out.data(), out.size()));
    return out;
}

std::string PortTextCharacters(const std::vector<std::string>& langs, const char* prefix) {
    std::string all;
    for (const auto& [id, cells] : Strings()) {
        if (id.rfind(prefix, 0) != 0) {
            continue;
        }
        for (const std::string& lang : langs) {
            auto cell = cells.find(lang);
            if (cell != cells.end()) all += cell->second;
        }
    }
    return all;
}

bool LanguagePromptPossible() {
    return CVarGetInteger("gPort.LanguagePrompted", 0) == 0 && !SystemLanguage().empty() && !Strings().empty();
}

bool LanguagePromptDue(const std::string& path, LanguagePrompt* out) {
    if (!LanguagePromptPossible()) {
        return false;
    }
    LanguagePrompt p;
    p.rom = RomLanguage(path);
    p.locale = SystemLanguage();
    // a build that cannot run the Japanese ROM does not tell a Japanese system to dump one; the Japanese ROM's text
    // has no translations to offer (text_lookup.cpp)
    p.kind = p.rom.empty() || p.rom == "jp"
                 ? HU_LANGUAGE_PROMPT_NONE
                 : hu_language_prompt_kind_for(p.locale.c_str(), p.rom.c_str(),
                                               p.locale != "jp" || RomIsPlayable(PORT_ROM_JP));
    if (p.kind == HU_LANGUAGE_PROMPT_NONE) {
        return false;
    }
    if (out != nullptr) {
        *out = p;
    }
    return true;
}

bool JapaneseTextPromptPossible() {
    return CVarGetInteger("gPort.JapaneseText", 0) == 0 && RomIsPlayable(PORT_ROM_JP) && !Strings().empty();
}

bool JapaneseTextPromptDue(const std::string& path) {
    return JapaneseTextPromptPossible() && RomLanguage(path) == "jp";
}

void JapaneseTextPromptAnswered(bool kanji) {
    CVarSetInteger("gPort.JapaneseText", kanji ? 2 : 1); // (text_lookup.cpp; the options screen changes it)
    CVarSave();
}

void LanguagePromptAnswered(const std::string& language) {
    CVarSetString("gPort.TextLanguage", language.c_str());
    CVarSetInteger("gPort.LanguagePrompted", 1);
    CVarSave();
}

} // namespace Port
