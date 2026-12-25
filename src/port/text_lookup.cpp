// Translated in-game text (StadionPort.h "Translated text"; hippodrome-utils docs/specs/TRANSLATION.md).
//
// The loaded ROM's language picks translation/<language>.csv (packed into pokestadium.o2r); gPort.TextLanguage picks
// its column. Text_GetString (game/src/text_system.c) asks for table T<table>_<index> and draws the cell instead of
// the ROM's string, or the ROM's own when the cell is empty. The cells are UTF-8: each character the ROM font has
// (ASCII, Latin-1, the female/male signs) becomes its byte, and any other becomes a two-byte wide code whose glyph
// hippodrome-utils' Unifont (or Pop, gPort.TextFont 1) draws in the game font's style (text_font.h).
#include "StadionPort.h"
#include "Engine.h"
#include "language_prompt.h"
#include "rom_version.h"
#include "game_select.h"

#include <hippodrome/text_font.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

constexpr int kWideTrail = 0x80; // trail bytes 0x80-0xFF: 7 bits each
constexpr int kWideCodes = (PORT_TEXT_WIDE_LAST - PORT_TEXT_WIDE_FIRST + 1) * kWideTrail;

struct State {
    std::string source;  // the ROM's language ("" when it has no table here)
    std::vector<std::string> columns; // the table's target languages, in its order
    // language -> (table << 16 | index) -> its cell in the game's encoding (non-empty cells only). A language once
    // loaded stays: the game may hold a string's pointer across a change of language (the options screen).
    std::map<std::string, std::unordered_map<uint32_t, std::string>> cells;
    std::vector<std::vector<std::string>> rows; // the parsed table (all columns), kept to switch languages
    std::vector<std::string> head;
    bool tableRead = false;
} gState;

// wide code -> code point, and back
std::vector<uint32_t> gWide;
std::unordered_map<uint32_t, int> gWideIndex;

hu_unifont* gUnifont = nullptr;
hu_pop* gPop = nullptr;
bool gFontsRead = false;
std::map<uint64_t, std::unique_ptr<hu_glyph, void (*)(hu_glyph*)>> gGlyphs;

uint32_t Key(uint32_t table, uint32_t index) {
    return (table << 16) | index;
}

uint32_t NextCodePoint(const std::string& s, size_t* i) {
    const char* p = s.c_str() + *i;
    const char* start = p;
    const uint32_t cp = hu_utf8_next(&p);
    *i += (size_t)(p - start);
    return cp;
}

int WideCode(uint32_t cp) {
    auto it = gWideIndex.find(cp);
    if (it != gWideIndex.end()) {
        return it->second;
    }
    if ((int)gWide.size() >= kWideCodes) {
        return -1;
    }
    const int code = (int)gWide.size();
    gWide.push_back(cp);
    gWideIndex[cp] = code;
    return code;
}

// Characters of JIS row 1 the Japanese ROM's strings have
const std::unordered_map<uint32_t, int> kPunctuation = {
    { 0x3000, 0x2121 }, { 0x3001, 0x2122 }, { 0x3002, 0x2123 }, { 0x30FB, 0x2126 }, { 0xFF1A, 0x2127 }, { 0xFF1F, 0x2129 },
    { 0xFF01, 0x212A }, { 0x30FC, 0x213C }, { 0xFF0F, 0x213F }, { 0x301C, 0x2141 }, { 0xFF5E, 0x2141 }, { 0xFF08, 0x214A },
    { 0xFF09, 0x214B }, { 0x300C, 0x2156 }, { 0x300D, 0x2157 }, { 0x2642, 0x2169 }, { 0x2640, 0x216A },
};

// The JIS code the Japanese ROM's font draws a character by, or 0: it has kana and some punctuation, no kanji.
int JisCode(uint32_t cp) {
    int jis = 0;
    if (cp >= 0x3041 && cp <= 0x3093) {
        jis = 0x2421 + (int)(cp - 0x3041);
    } else if (cp >= 0x30A1 && cp <= 0x30F4) {
        jis = 0x2521 + (int)(cp - 0x30A1);
    } else if ((cp >= 0xFF10 && cp <= 0xFF19) || (cp >= 0xFF21 && cp <= 0xFF3A) || (cp >= 0xFF41 && cp <= 0xFF5A)) {
        jis = 0x2330 + (int)(cp - 0xFF10);
    } else if (auto it = kPunctuation.find(cp); it != kPunctuation.end()) {
        jis = it->second;
    }
    return jis == 0x2121 || (jis != 0 && gPortGame->FontHasGlyph((uint16_t)jis)) ? jis : 0;
}

// and back ('?' for a character none of the ROM's strings has)
uint32_t JisCodePoint(int jis) {
    if (jis >= 0x2421 && jis <= 0x2473) return 0x3041 + (jis - 0x2421);
    if (jis >= 0x2521 && jis <= 0x2574) return 0x30A1 + (jis - 0x2521);
    if (jis >= 0x2330 && jis <= 0x237A) return 0xFF10 + (jis - 0x2330);
    for (const auto& [cp, code] : kPunctuation) {
        if (code == jis && cp != 0x301C) return cp;
    }
    return '?';
}

// A UTF-8 cell in the game's encoding: \n and \xNN escapes, the ROM font's own bytes, wide codes for the rest.
std::string Encode(const std::string& cell) {
    std::string out;
    size_t i = 0;
    while (i < cell.size()) {
        if (cell[i] == '\\' && i + 1 < cell.size() && cell[i + 1] == 'n') {
            out += '\n';
            i += 2;
            continue;
        }
        if (cell[i] == '\\' && i + 3 < cell.size() && cell[i + 1] == 'x' && isxdigit((unsigned char)cell[i + 2]) &&
            isxdigit((unsigned char)cell[i + 3])) {
            out += (char)strtol(cell.substr(i + 2, 2).c_str(), nullptr, 16);
            i += 4;
            continue;
        }
        const uint32_t cp = NextCodePoint(cell, &i);
        if (cp == 0) {
            break;
        }
        if (cp == '\r') {
            continue;
        }
        if (cp < 0x80) {
            out += (char)cp;
            continue;
        }
        if (Port::LoadedRomVersion() == PORT_ROM_JP) { // its font has none of the bytes below: EUC-JP characters start there
            if (const int jis = JisCode(cp)) { // kanji are the only characters in the port's font
                out += (char)(0x80 | (jis >> 8));
                out += (char)(0x80 | (jis & 0x7F));
                continue;
            }
            const int code = WideCode(cp);
            if (code < 0) {
                out += '?';
                continue;
            }
            out += (char)(PORT_TEXT_WIDE_FIRST + code / kWideTrail);
            out += (char)(0x80 | (code % kWideTrail));
            continue;
        }
        if (cp == 0x2640 || cp == 0x2642) { // the font draws ♀ at 0xBE and ♂ at 0xA9
            out += (char)(cp == 0x2640 ? 0xBE : 0xA9);
            continue;
        }
        if (cp >= 0xA0 && cp <= 0xFF && cp != 0xBE && cp != 0xA9 && gPortGame->FontHasGlyph((uint16_t)cp)) {
            out += (char)cp;
            continue;
        }
        const int code = WideCode(cp);
        if (code < 0) {
            out += '?';
            continue;
        }
        out += (char)(PORT_TEXT_WIDE_FIRST + code / kWideTrail);
        out += (char)(0x80 | (code % kWideTrail));
    }
    return out;
}

void ReadTable() {
    if (gState.tableRead) {
        return;
    }
    gState.tableRead = true;
    if (Port::RomSize() < 0x40) {
        return;
    }
    const std::string src = Port::RomLanguageFromHeader(Port::RomData());
    if (src.empty()) {
        return;
    }
    const std::string text = Port::ArchiveText(("translation/" + src + ".csv").c_str());
    if (text.empty()) {
        SDL_Log("[text] translation/%s.csv is not in pokestadium.o2r: the ROM's own text only", src.c_str());
        return;
    }
    gState.rows = Port::ParseCsv(text);
    if (gState.rows.empty()) {
        return;
    }
    gState.head = gState.rows[0];
    gState.rows.erase(gState.rows.begin());
    gState.source = src;
    // The Japanese ROM's strings are in its code, not in textdata, so its table has no T<table>_<index> rows and there
    // is no language to offer
    if (std::none_of(gState.rows.begin(), gState.rows.end(), [](const auto& row) {
            return !row.empty() && row[0].size() > 4 && row[0][0] == 'T' && row[0][3] == '_';
        })) {
        return;
    }
    // id, md5, address, the targets, note
    for (size_t c = 3; c + 1 < gState.head.size(); c++) {
        gState.columns.push_back(gState.head[c]);
    }
}

// The Japanese ROM's text (gPort.JapaneseText, PORT_JP_TEXT for tests): 1 as the ROM has it, in kana; 2 with kanji from
// translation/kanji.csv in the port's font. 0, not asked yet (the launcher asks), is kana.
bool KanjiText() {
    static const char* forced = getenv("PORT_JP_TEXT");
    return Port::LoadedRomVersion() == PORT_ROM_JP &&
           (forced != nullptr ? atoi(forced) : CVarGetInteger("gPort.JapaneseText", 0)) == 2;
}

// The ROM's strings -> their cells in kanji.csv, in the game's encoding. A row's string is the one at its address: the
// table does not hold the ROM's text.
const std::unordered_map<std::string_view, std::string>& KanjiCells() {
    static std::unordered_map<std::string_view, std::string> cells;
    static bool read = false;
    if (read) {
        return cells;
    }
    read = true;
    const auto rows = Port::ParseCsv(Port::ArchiveText("translation/kanji.csv"));
    const char* rom = (const char*)Port::RomData();
    const size_t size = Port::RomSize();
    for (size_t r = 1; r < rows.size(); r++) { // id, md5, address (the first when several), kanji, note
        if (rows[r].size() < 4 || rows[r][3].empty()) {
            continue;
        }
        const size_t at = strtoul(rows[r][2].c_str(), nullptr, 16);
        const char* end = at != 0 && at < size ? (const char*)memchr(rom + at, 0, size - at) : nullptr;
        if (end == nullptr) {
            continue;
        }
        const std::string_view source(rom + at, (size_t)(end - (rom + at)));
        std::string cell = Encode(rows[r][3]);
        // the game formats these into buffers sized for its own strings
        if (!source.empty() && cell.size() <= source.size() && cell != source) {
            cells.emplace(source, std::move(cell));
        }
    }
    SDL_Log("[text] kanji: %zu strings, %zu characters", cells.size(), gWide.size());
    return cells;
}

// The language of the port's own strings: the kana mode's are in port_kana.csv.
std::string PortStringLanguage() {
    const std::string lang = Port::TextTargetLanguage();
    return lang == "jp" && Port::LoadedRomVersion() == PORT_ROM_JP && !KanjiText() ? "kana" : lang;
}

std::string Chosen() {
    ReadTable();
    std::string lang = CVarGetString("gPort.TextLanguage", "");
    for (const std::string& c : gState.columns) {
        if (c == lang) {
            return lang;
        }
    }
    return "";
}

// `lang`'s cells, read on first use.
const std::unordered_map<uint32_t, std::string>& Load(const std::string& lang) {
    auto found = gState.cells.find(lang);
    if (found != gState.cells.end()) {
        return found->second;
    }
    auto& cells = gState.cells[lang];
    size_t col = 0;
    for (size_t c = 0; c < gState.head.size(); c++) {
        if (gState.head[c] == lang) {
            col = c;
        }
    }
    size_t n = 0;
    for (const auto& row : gState.rows) {
        // T<table hex>_<index decimal>; ROM_ rows are drawn by other code (the GB Tower's menu) and named rows are
        // COM nicknames (<src>_localized.csv), neither through textdata
        if (row.size() <= col || row[0].size() < 6 || row[0][0] != 'T' || row[0][3] != '_' || row[col].empty()) {
            continue;
        }
        const uint32_t table = (uint32_t)strtoul(row[0].substr(1, 2).c_str(), nullptr, 16);
        const uint32_t index = (uint32_t)strtoul(row[0].substr(4).c_str(), nullptr, 10);
        cells[Key(table, index)] = Encode(row[col]);
        n++;
    }
    SDL_Log("[text] %s text from translation/%s.csv: %zu strings, %zu characters outside the ROM font", lang.c_str(),
            gState.source.c_str(), n, gWide.size());
    return cells;
}

// RFC 1321, lowercase hex: the tables' md5 column (the key of names that are drawn from the ROM's data)
std::string Md5Hex(std::string_view in) {
    static const int kShift[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
    std::string msg(in);
    msg += (char)0x80;
    while (msg.size() % 64 != 56) msg += '\0';
    const uint64_t bits = (uint64_t)in.size() * 8;
    for (int i = 0; i < 8; i++) msg += (char)(bits >> (8 * i));
    uint32_t h[4] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 };
    for (size_t at = 0; at < msg.size(); at += 64) {
        uint32_t v[4] = { h[0], h[1], h[2], h[3] };
        for (int i = 0; i < 64; i++) {
            uint32_t f;
            int g;
            switch (i / 16) {
                case 0: f = (v[1] & v[2]) | (~v[1] & v[3]); g = i; break;
                case 1: f = (v[3] & v[1]) | (~v[3] & v[2]); g = (5 * i + 1) % 16; break;
                case 2: f = v[1] ^ v[2] ^ v[3]; g = (3 * i + 5) % 16; break;
                default: f = v[2] ^ (v[1] | ~v[3]); g = (7 * i) % 16; break;
            }
            uint32_t word = 0;
            for (int b = 0; b < 4; b++) word |= (uint32_t)(uint8_t)msg[at + g * 4 + b] << (8 * b);
            f += v[0] + (uint32_t)(std::fabs(std::sin((double)(i + 1))) * 4294967296.0) + word;
            const int s = kShift[i / 16][i % 4];
            v[0] = v[3];
            v[3] = v[2];
            v[2] = v[1];
            v[1] += (f << s) | (f >> (32 - s));
        }
        for (int i = 0; i < 4; i++) h[i] += v[i];
    }
    char out[33];
    for (int i = 0; i < 16; i++) snprintf(out + i * 2, 3, "%02x", (h[i / 4] >> (8 * (i % 4))) & 0xFF);
    return out;
}

// The names in the ROM's trainer data (rental and COM Pokémon, trainers), which are not read through textdata: md5 ->
// `lang`'s cell. Species names come first, then COM nicknames, then trainers.
const std::unordered_map<std::string, std::string>& NameCells(const std::string& lang) {
    static std::map<std::string, std::unordered_map<std::string, std::string>> sCells;
    auto found = sCells.find(lang);
    if (found != sCells.end()) {
        return found->second;
    }
    auto& cells = sCells[lang];
    ReadTable();
    auto add = [&](const std::vector<std::string>& head, const std::vector<std::vector<std::string>>& rows, const char* prefix) {
        const size_t col = (size_t)(std::find(head.begin(), head.end(), lang) - head.begin());
        for (const auto& row : rows) {
            if (row.size() > col && !row[col].empty() && row[0].rfind(prefix, 0) == 0) cells.emplace(row[1], row[col]);
        }
    };
    add(gState.head, gState.rows, "T24_");
    auto localized = Port::ParseCsv(Port::ArchiveText(("translation/" + gState.source + "_localized.csv").c_str()));
    if (!localized.empty()) {
        const std::vector<std::string> head = localized[0];
        localized.erase(localized.begin());
        add(head, localized, "");
    }
    add(gState.head, gState.rows, "ROM_");
    add(gState.head, gState.rows, "T23_");
    return cells;
}

// Korean and Portuguese have no Stadium release of their own, so their names come from the tables; the other languages
// keep the ROM's (Julius, 2026-12-24).
bool TranslatesNames(const std::string& lang) {
    return !lang.empty() && !Port::IsOfficialLanguage(lang) && Port::LoadedRomVersion() != PORT_ROM_JP;
}

void ReadFonts() {
    if (gFontsRead) {
        return;
    }
    gFontsRead = true;
    const std::string hex = Port::ArchiveText("fonts/unifont_subset.hex");
    if (!hex.empty()) {
        gUnifont = hu_unifont_parse(hex.data(), hex.size());
    }
    const std::string ttf = Port::ArchiveText("fonts/pop_subset.ttf");
    if (!ttf.empty()) {
        gPop = hu_pop_load(ttf.data(), ttf.size());
    }
    if (gUnifont == nullptr && gPop == nullptr) {
        SDL_Log("[text] no fonts in pokestadium.o2r: characters outside the ROM font are not drawn");
    }
}

std::string Upper(const std::string& s) {
    // ASCII and Latin-1 letters (the options screen's values are capitals, like the ROM's)
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        const size_t at = i;
        uint32_t cp = NextCodePoint(s, &i);
        if (cp >= 'a' && cp <= 'z') {
            out += (char)(cp - 0x20);
        } else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) {
            cp -= 0x20;
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += s.substr(at, i - at);
        }
    }
    return out;
}

// the languages the options screen offers: "" (the ROM's own) then the table's columns
std::vector<std::string> Choices() {
    ReadTable();
    if (Port::LoadedRomVersion() == PORT_ROM_JP) { // no other languages; its text in kana or with kanji
        return { "OPTIONS_TEXT_KANA", "OPTIONS_TEXT_KANJI" };
    }
    std::vector<std::string> out = { "" };
    for (const std::string& c : gState.columns) {
        out.push_back(c);
    }
    return out;
}

std::string gLabel;
std::vector<std::string> gNames;
std::string gNamesFor = "\x01";

void BuildLabels() {
    const std::string lang = PortStringLanguage();
    if (lang == gNamesFor) {
        return;
    }
    gNamesFor = lang;
    gLabel = Encode(Upper(Port::PortText("OPTIONS_TEXT_LANGUAGE", lang)));
    gNames.clear();
    if (Port::LoadedRomVersion() == PORT_ROM_JP) {
        gLabel = Encode(Port::PortText("OPTIONS_TEXT_WRITING", lang));
        for (const std::string& c : Choices()) {
            gNames.push_back(Encode(Port::PortText(c.c_str(), lang)));
        }
        return;
    }
    for (const std::string& c : Choices()) {
        gNames.push_back(Encode(Upper(Port::NativeLanguageName(c.empty() ? (gState.source.empty() ? "en" : gState.source)
                                                                         : c))));
    }
}

} // namespace

namespace Port {

std::string TextTargetLanguage() {
    std::string lang = Chosen();
    if (lang.empty()) {
        lang = gState.source.empty() ? "en" : gState.source;
    }
    return lang;
}

std::string NameCharacters(const std::string& lang) {
    ReadTable();
    std::string all;
    const auto col = std::find(gState.head.begin(), gState.head.end(), lang);
    if (col == gState.head.end()) { // the ROM's own language
        return all;
    }
    if (TranslatesNames(lang)) {
        for (const auto& [md5, name] : NameCells(lang)) all += name;
    }
    const size_t c = (size_t)(col - gState.head.begin());
    for (const auto& row : gState.rows) {
        if (row.size() > c && (row[0].rfind("T23_", 0) == 0 || row[0].rfind("T24_", 0) == 0 || row[0].rfind("T25_", 0) == 0)) {
            all += row[c];
        }
    }
    return all;
}

std::string PortStringTargetLanguage() {
    return PortStringLanguage();
}

std::string TextEncode(const std::string& utf8) {
    return Encode(utf8);
}

std::string TextUpper(const std::string& utf8) {
    return Upper(utf8);
}

} // namespace Port

extern "C" {

const char* Port_TextLookup(uint32_t table, uint32_t index) {
    const std::string lang = Chosen();
    if (lang.empty()) {
        return nullptr;
    }
    const auto& cells = Load(lang);
    auto it = cells.find(Key(table, index));
    return it == cells.end() ? nullptr : it->second.c_str();
}

uint32_t Port_TextWideCodePoint(uint32_t wide_index) {
    return wide_index < gWide.size() ? gWide[wide_index] : 0;
}

int Port_TextGlyph(uint32_t wide_index, int height, PortTextGlyph* out) {
    if (wide_index >= gWide.size() || height < 1 || height > HU_GLYPH_MAX_HEIGHT || out == nullptr) {
        return 0;
    }
    ReadFonts();
    // beside the Japanese ROM's own bold, round kana Pop's kanji look alike; Unifont's thin strokes do not
    const bool pop =
        CVarGetInteger("gPort.TextFont", Port::LoadedRomVersion() == PORT_ROM_JP ? 1 : 0) == 1 && gPop != nullptr;
    const uint64_t key = ((uint64_t)wide_index << 16) | ((uint64_t)height << 1) | (pop ? 1 : 0);
    auto it = gGlyphs.find(key);
    if (it == gGlyphs.end()) {
        const uint32_t cp = gWide[wide_index];
        // small text edged (a 1 px dark edge, as Diaulos), which keeps dense kanji readable where bold fills them in
        // (beside the Japanese ROM's own small kana, which have no edge, plain as they are)
        const hu_glyph_style style = hu_glyph_style_for(
            height, Port::LoadedRomVersion() == PORT_ROM_JP ? HU_GLYPH_PLAIN : HU_GLYPH_EDGED);
        std::unique_ptr<hu_glyph, void (*)(hu_glyph*)> g(new hu_glyph{}, [](hu_glyph* x) {
            hu_glyph_free(x);
            delete x;
        });
        int ok = 0;
        if (pop && hu_pop_has(gPop, cp)) {
            ok = hu_pop_glyph(gPop, cp, height, style, g.get());
        }
        if (!ok && gUnifont != nullptr) {
            ok = hu_unifont_glyph(gUnifont, cp, height, style, g.get());
        }
        if (!ok && gPop != nullptr && hu_pop_has(gPop, cp)) {
            ok = hu_pop_glyph(gPop, cp, height, style, g.get());
        }
        if (!ok) {
            g.reset();
        }
        it = gGlyphs.emplace(key, std::move(g)).first;
    }
    if (!it->second) {
        return 0;
    }
    const hu_glyph& g = *it->second;
    out->tex = g.tex;
    out->tex_width = g.tex_width;
    out->draw_width = g.draw_width;
    out->advance = g.advance;
    out->height = g.height;
    return 1;
}

const char* Port_TextLanguageLabel(void) {
    BuildLabels();
    return gLabel.c_str();
}

int Port_TextLanguageCount(void) {
    return (int)Choices().size();
}

const char* Port_TextLanguageName(int choice) {
    BuildLabels();
    return choice >= 0 && choice < (int)gNames.size() ? gNames[choice].c_str() : "";
}

int Port_TextLanguageChoice(void) {
    if (Port::LoadedRomVersion() == PORT_ROM_JP) {
        return KanjiText();
    }
    const std::string lang = Chosen();
    const auto choices = Choices();
    for (size_t i = 0; i < choices.size(); i++) {
        if (choices[i] == lang) {
            return (int)i;
        }
    }
    return 0;
}

void Port_TextLanguageSet(int choice) {
    const auto choices = Choices();
    if (choice < 0 || choice >= (int)choices.size()) {
        return;
    }
    if (Port::LoadedRomVersion() == PORT_ROM_JP) {
        CVarSetInteger("gPort.JapaneseText", choice + 1);
        CVarSave();
        return;
    }
    CVarSetString("gPort.TextLanguage", choices[choice].c_str());
    CVarSave();
}

int Port_TextToUtf8(const char* text, char* out, int size) {
    text = Port_NameText(text);
    // the reverse of Encode: ASCII, the ROM font's own Latin-1 bytes, the font's ♀ / ♂ and the port's wide codes
    int n = 0;
    auto put = [&](uint32_t cp) {
        char buf[4];
        int len;
        if (cp < 0x80) {
            buf[0] = (char)cp;
            len = 1;
        } else if (cp < 0x800) {
            buf[0] = (char)(0xC0 | (cp >> 6));
            buf[1] = (char)(0x80 | (cp & 0x3F));
            len = 2;
        } else if (cp < 0x10000) {
            buf[0] = (char)(0xE0 | (cp >> 12));
            buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            buf[2] = (char)(0x80 | (cp & 0x3F));
            len = 3;
        } else {
            buf[0] = (char)(0xF0 | (cp >> 18));
            buf[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            buf[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            buf[3] = (char)(0x80 | (cp & 0x3F));
            len = 4;
        }
        if (n + len >= size) {
            return false;
        }
        memcpy(out + n, buf, (size_t)len);
        n += len;
        return true;
    };
    if (out == nullptr || size <= 0) {
        return 0;
    }
    for (const unsigned char* p = (const unsigned char*)(text != nullptr ? text : ""); *p != 0; p++) {
        uint32_t cp = *p;
        if (cp >= PORT_TEXT_WIDE_FIRST && cp <= PORT_TEXT_WIDE_LAST && (p[1] & 0x80) != 0) {
            const uint32_t code = (cp - PORT_TEXT_WIDE_FIRST) * kWideTrail + (p[1] & 0x7F);
            p++;
            cp = code < gWide.size() ? gWide[code] : '?';
        } else if (cp >= 0xA1 && p[1] >= 0xA1 && Port::LoadedRomVersion() == PORT_ROM_JP) { // EUC-JP
            cp = JisCodePoint(((int)(cp & 0x7F) << 8) | (p[1] & 0x7F));
            p++;
        } else if (cp == 0xBE) {
            cp = 0x2640;
        } else if (cp == 0xA9) {
            cp = 0x2642;
        } else if (cp == '\n') {
            cp = ' ';
        } else if (cp >= 0x80 && cp < 0xA0) {
            cp = '?';
        }
        if (!put(cp)) {
            break;
        }
    }
    out[n] = '\0';
    return n;
}

const char* Port_TextPortString(const char* id) {
    // (language, id) -> the cell in the game's encoding; kept for the whole run, so the pointers stay valid
    static std::map<std::string, std::string> sCache;
    const std::string lang = PortStringLanguage();
    const std::string key = lang + '\n' + id;
    auto it = sCache.find(key);
    if (it == sCache.end()) {
        it = sCache.emplace(key, Encode(Port::PortText(id, lang))).first;
    }
    return it->second.c_str();
}

int Port_TextNeedsSymbols(void) {
    const std::string lang = Port::TextTargetLanguage();
    return lang == "ko" || lang == "pt";
}

const char* Port_JpText(const char* text) {
    if (text == nullptr || !KanjiText()) {
        return text;
    }
    const auto& cells = KanjiCells();
    auto it = cells.find(std::string_view(text));
    return it == cells.end() ? text : it->second.c_str();
}

const char* Port_NameText(const char* text) {
    constexpr size_t kLongest = 40; // a trainer record's full name
    if (text == nullptr || *text == '\0') {
        return text;
    }
    const std::string lang = Chosen();
    if (!TranslatesNames(lang)) {
        return text;
    }
    const size_t length = strnlen(text, kLongest + 1);
    if (length > kLongest) {
        return text;
    }
    // each string is hashed once; the names' cells stay, so the pointers stay valid
    static std::map<std::string, std::unordered_map<std::string, std::string>> sNames;
    static std::map<std::string, std::unordered_set<std::string>> sOthers;
    auto& names = sNames[lang];
    auto& others = sOthers[lang];
    const std::string key(text, length);
    if (auto it = names.find(key); it != names.end()) {
        return it->second.c_str();
    }
    if (others.count(key) != 0) {
        return text;
    }
    const auto& cells = NameCells(lang);
    auto cell = cells.find(Md5Hex(key));
    if (cell == cells.end() && key.back() == '\n') { // (a few full names end in a line break)
        cell = cells.find(Md5Hex(std::string_view(key).substr(0, key.size() - 1)));
    }
    if (cell == cells.end()) {
        if (others.size() >= 4096) others.clear(); // (text with numbers in it keeps changing)
        others.insert(key);
        return text;
    }
    return names.emplace(key, Encode(cell->second)).first->second.c_str();
}

int Port_JpVsnprintf(char* out, size_t size, const char* fmt, va_list args) {
    if (!KanjiText() && !TranslatesNames(Chosen())) {
        return vsnprintf(out, size, fmt, args);
    }
    // conversion by conversion, so that a %s string is looked up too
    std::string text;
    char part[0x200];
    for (const char* p = Port_NameText(Port_JpText(fmt)); *p != '\0';) {
        if (*p != '%') {
            text += *p++;
            continue;
        }
        const char* start = p++;
        while (*p != '\0' && strchr("-+ #0123456789.hl", *p) != nullptr) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        const std::string spec(start, ++p);
        switch (spec.back()) {
            case '%':
                text += '%';
                continue;
            case 's':
                snprintf(part, sizeof part, spec.c_str(), Port_NameText(Port_JpText(va_arg(args, const char*))));
                break;
            case 'f':
            case 'g':
            case 'e':
                snprintf(part, sizeof part, spec.c_str(), va_arg(args, double));
                break;
            case 'p':
                snprintf(part, sizeof part, spec.c_str(), va_arg(args, void*));
                break;
            default:
                if (spec.find("ll") != std::string::npos) {
                    snprintf(part, sizeof part, spec.c_str(), va_arg(args, long long));
                } else if (spec.find('l') != std::string::npos) {
                    snprintf(part, sizeof part, spec.c_str(), va_arg(args, long));
                } else {
                    snprintf(part, sizeof part, spec.c_str(), va_arg(args, int));
                }
                break;
        }
        text += part;
    }
    if (size != 0) {
        const size_t n = std::min(text.size(), size - 1);
        memcpy(out, text.data(), n);
        out[n] = '\0';
    }
    return (int)text.size();
}

int Port_JpSprintf(char* out, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    const int n = Port_JpVsnprintf(out, 0x1000, fmt, args);
    va_end(args);
    return n;
}

} // extern "C"
