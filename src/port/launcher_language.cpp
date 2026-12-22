#include "launcher_language.h"

#include <cctype>

namespace {

struct Pair {
    const char* from;
    const char* to;
};

// BCP 47 language -> the tables' code
const Pair kSupported[] = {
    { "en", "en" }, { "es", "es" }, { "ja", "jp" }, { "pt", "pt" },
    { "de", "de" }, { "ko", "ko" }, { "fr", "fr" }, { "it", "it" },
};

// Every language that CLDR's <languageMatching type="written_new"> (common/supplemental/languageInfo.xml, read
// 2026-12-22; UTS #35 part 1, "Enhanced Language Matching") pairs with a supported language other than English: speakers
// of the first usually read the second. Their distances are 4 to 35 (0: the same language, 80: unrelated). The ones it
// pairs with English are left out: English is the last resort anyway.
const Pair kCldrMatches[] = {
    { "gsw", "de" }, { "lb", "de" }, { "rm", "de" },
    { "ay", "es" }, { "ca", "es" }, { "eu", "es" }, { "gl", "es" }, { "gn", "es" }, { "qu", "es" },
    { "br", "fr" }, { "co", "fr" }, { "crs", "fr" }, { "ht", "fr" }, { "kg", "fr" }, { "ln", "fr" }, { "lua", "fr" },
    { "mg", "fr" }, { "oc", "fr" }, { "rn", "fr" }, { "rw", "fr" }, { "wo", "fr" },
    { "la", "it" }, { "scn", "it" },
};

template <size_t N> const char* Find(const Pair (&table)[N], const std::string& tag) {
    for (const Pair& p : table) {
        if (tag == p.from) return p.to;
    }
    return nullptr;
}

// "pt_BR.UTF-8" -> "pt-br"
std::string Normalize(const std::string& locale) {
    std::string tag;
    for (char c : locale) {
        if (c == '.' || c == '@') break; // a POSIX locale's encoding and modifier
        tag += c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    }
    return tag;
}

// the table's entry for the tag, or for the tag without its last subtags; nullptr when there is none
template <size_t N> const char* Match(const Pair (&table)[N], std::string tag) {
    for (;;) {
        if (const char* found = Find(table, tag)) return found;
        const size_t cut = tag.rfind('-');
        if (cut == std::string::npos) return nullptr;
        tag.resize(cut);
    }
}

} // namespace

namespace Port {

std::string ResolveLauncherLanguage(const std::vector<std::string>& preferred) {
    for (const std::string& locale : preferred) {
        if (const char* code = Match(kSupported, Normalize(locale))) return code;
    }
    for (const std::string& locale : preferred) {
        if (const char* code = Match(kCldrMatches, Normalize(locale))) return code;
    }
    return "en";
}

} // namespace Port
