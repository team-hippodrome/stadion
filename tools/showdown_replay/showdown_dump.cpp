// Prints how src/port/showdown_replay.cpp reads Showdown Gen 1 logs, to compare with the log:
//   cmake --build build --target showdown_dump && build/showdown_dump <log or replay page>...
#include <cstdio>
#include <fstream>
#include <sstream>

#include "showdown_replay.h"

int main(int argc, char** argv) {
    int failed = 0;
    for (int i = 1; i < argc; i++) {
        std::ifstream in(argv[i], std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        ShowdownReplay::Result result;
        std::string error, log = ShowdownReplay::ExtractLog(text.str());
        if (log.empty() || !ShowdownReplay::Convert(log, result, error)) {
            printf("%s: %s\n", argv[i], log.empty() ? "no battle log" : error.c_str());
            failed++;
            continue;
        }
        printf("%s: %s", argv[i], ShowdownReplay::Describe(result).c_str());
        for (auto& w : result.warnings) printf("  warning: %s\n", w.c_str());
    }
    return failed != 0;
}
