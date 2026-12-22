// Which language the launcher shows (launcher_text.h draws it). No dependencies: tools/test_launcher_language.py
// compiles this file alone.
#pragma once

#include <string>
#include <vector>

namespace Port {

// The launcher language for the system's preferred languages, best first ("es-MX", "pt_BR", "ca"):
//  1. the first entry that is a supported language, each tried as written and then without its region and script
//     subtags (es-MX -> es, pt-BR -> pt);
//  2. when no entry is one, the first entry that Unicode CLDR's language matching data (UTS #35, "Language Matching")
//     pairs with a supported language: ca, gl, eu -> es, lb -> de, oc -> fr ...;
//  3. English.
// The answer is a translation table code: en, es, jp, pt, de, ko, fr or it (Japanese is jp there, ja in locales).
std::string ResolveLauncherLanguage(const std::vector<std::string>& preferred);

} // namespace Port
