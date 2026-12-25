#include "launcher_text.h"
#include "launcher_language.h"
#include "language_prompt.h"

#include <hippodrome/language_prompt.h>

#include <libultraship/libultraship.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <SDL3/SDL.h>

#include <cctype>
#include <cstdlib>
#include <map>

namespace Port {

namespace {

using Table = std::map<std::string, std::map<std::string, std::string>, std::less<>>; // first cell -> language -> cell

// a cell's \n is a line break, like one typed into the cell
std::string Unescape(std::string cell) {
    for (size_t at = 0; (at = cell.find("\\n", at)) != std::string::npos; at++) cell.replace(at, 2, "\n");
    return cell;
}

Table ReadTable(const char* path) {
    Table t;
    const auto rows = ParseCsv(ArchiveText(path));
    if (rows.empty()) {
        SDL_Log("[launcher] %s is not in stadion.o2r", path);
        return t;
    }
    for (size_t r = 1; r < rows.size(); r++) {
        auto& entry = t[rows[r][0]];
        for (size_t c = 0; c < rows[0].size() && c < rows[r].size(); c++) entry[rows[0][c]] = Unescape(rows[r][c]);
    }
    return t;
}

const Table& Strings() { // by id
    static const Table table = ReadTable("translation/launcher.csv");
    return table;
}

const Table& RuleTexts() { // by the English text
    static const Table table = ReadTable("translation/rules.csv");
    return table;
}

const std::string& Cell(const std::map<std::string, std::string>& row, const std::string& language) {
    static const std::string none;
    auto cell = row.find(language);
    if (cell == row.end() || cell->second.empty()) cell = row.find("en");
    return cell == row.end() ? none : cell->second;
}

// the number in the placeholder at text[at] ("{0}"), or -1
int Placeholder(const std::string& text, size_t at) {
    return at + 2 < text.size() && text[at] == '{' && std::isdigit((unsigned char)text[at + 1]) && text[at + 2] == '}'
               ? text[at + 1] - '0'
               : -1;
}

std::string Fill(const std::string& text, const std::vector<std::string>& args) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        const int n = Placeholder(text, i);
        if (n >= 0 && n < (int)args.size()) {
            out += args[n];
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

// whether `text` is `pattern` with its placeholders filled; args: what they stand for. A placeholder ends at the first
// place the text after it comes up (the last one takes the rest).
bool MatchPattern(const std::string& pattern, const std::string& text, std::vector<std::string>& args) {
    args.clear();
    size_t at = 0;
    for (size_t i = 0; i < pattern.size();) {
        const int n = Placeholder(pattern, i);
        if (n < 0) {
            if (at >= text.size() || text[at] != pattern[i]) return false;
            at++, i++;
            continue;
        }
        i += 3;
        std::string literal;
        for (size_t k = i; k < pattern.size() && Placeholder(pattern, k) < 0; k++) literal += pattern[k];
        const size_t end = literal.empty() ? text.size() : text.find(literal, at);
        if (end == std::string::npos) return false;
        if ((int)args.size() <= n) args.resize(n + 1);
        args[n] = text.substr(at, end - at);
        at = end;
    }
    return at == text.size();
}

} // namespace

std::string LauncherLanguageSetting() {
    const std::string code = CVarGetString("gLauncher.Language", "");
    for (const char* known : hu_language_codes) {
        if (code == known) return code;
    }
    return "";
}

void SetLauncherLanguage(const std::string& code) {
    if (code.empty()) CVarClear("gLauncher.Language");
    else CVarSetString("gLauncher.Language", code.c_str());
    CVarSave();
}

std::string LauncherSystemLanguage() {
    static const std::string resolved = [] { // (asked once: the list does not change while the launcher is up)
        std::vector<std::string> preferred;
        if (const char* forced = getenv("PORT_LOCALE")) {
            std::string entry;
            for (const char* c = forced;; c++) {
                if (*c != ',' && *c != '\0') {
                    entry += *c;
                    continue;
                }
                preferred.push_back(entry);
                entry.clear();
                if (*c == '\0') break;
            }
        } else {
            int count = 0;
            SDL_Locale** locales = SDL_GetPreferredLocales(&count);
            for (int i = 0; locales != nullptr && i < count; i++) {
                std::string tag = locales[i]->language;
                if (locales[i]->country != nullptr) tag += std::string("-") + locales[i]->country;
                preferred.push_back(tag);
            }
            SDL_free(locales);
        }
        return ResolveLauncherLanguage(preferred);
    }();
    return resolved;
}

std::string LauncherLanguage() {
    const std::string set = LauncherLanguageSetting();
    return set.empty() ? LauncherSystemLanguage() : set;
}

std::string Tr(const char* id, std::initializer_list<std::string> args) {
    const Table& table = Strings();
    const auto row = table.find(id);
    if (row == table.end()) return id;
    const std::string& text = Cell(row->second, LauncherLanguage());
    return args.size() == 0 ? text : Fill(text, args);
}

std::string TrMessage(const std::string& english) {
    const std::string language = LauncherLanguage();
    if (language == "en" || english.empty()) return english;
    const Table& table = Strings();
    std::vector<std::string> args;
    for (auto row = table.lower_bound("MSG_"); row != table.end() && row->first.rfind("MSG_", 0) == 0; ++row) {
        if (!MatchPattern(Cell(row->second, "en"), english, args)) continue;
        for (std::string& arg : args) arg = TrMessage(arg);
        return Fill(Cell(row->second, language), args);
    }
    return english;
}

std::string TrRule(const char* english) {
    const auto row = RuleTexts().find(english);
    return row == RuleTexts().end() ? english : Cell(row->second, LauncherLanguage());
}

std::string LauncherTextCharacters(const std::string& code) {
    std::string all;
    for (const auto& [english, row] : RuleTexts()) all += Cell(row, code);
    for (const auto& [id, row] : Strings()) all += Cell(row, code);
    for (const char* language : hu_language_codes) all += NativeLanguageName(language); // the language page
    return all;
}

} // namespace Port
