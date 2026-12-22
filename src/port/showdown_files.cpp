// The Showdown replays the game lists: a `replays` folder beside its other data. A replay (the page's .html as the
// replay site's Download button saves it, its .json, or a plain log) can be dropped onto the window, which copies its log
// there, or put into the folder by hand. Replays are read when listed (showdown_replay.cpp).
#include "showdown_replay.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>

#include <spdlog/spdlog.h>
#include <fast/Fast3dWindow.h>
#include <ship/core/Context.h>
#include <ship/window/FileDrop.h>
#include <ship/window/gui/Gui.h>

#include "Engine.h"
#include "StadionPort.h"
#include "launcher_files.h"

namespace fs = std::filesystem;

namespace {

struct Entry {
    fs::path path;
    fs::file_time_type time;
    bool ok = false;
    ShowdownReplay::Result result;
};

std::mutex sMutex;
std::map<std::string, std::shared_ptr<Entry>> sByPath; // every file read so far
std::vector<std::shared_ptr<Entry>> sListed;           // newest first
std::shared_ptr<Entry> sPlaying;                       // kept while the game plays it
bool sChanged = false;                                 // a replay was dropped since the last list

fs::path Folder() {
    return fs::u8path(Ship::Context::GetPathRelativeToAppDirectory("replays"));
}

bool ReadText(const fs::path& path, std::string& out) {
    std::error_code ec;
    if (fs::file_size(path, ec) > 8 * 1024 * 1024 || ec) return false; // no battle log is that long
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream text;
    text << in.rdbuf();
    out = text.str();
    return true;
}

void Notify(const std::string& text) {
    SPDLOG_INFO("{}", text);
    auto window = Port::GetWindow();
    if (window != nullptr && window->GetGui() != nullptr && window->GetGui()->GetGameOverlay() != nullptr) {
        window->GetGui()->GetGameOverlay()->TextDrawNotification(10.0f, true, "%s", text.c_str());
    }
}

// (sMutex held) reads the file unless it was read before and has not changed
std::shared_ptr<Entry> Read(const fs::path& path) {
    std::error_code ec;
    auto time = fs::last_write_time(path, ec);
    auto& entry = sByPath[Port::PathUtf8(path)];
    if (entry && entry->time == time) return entry;
    entry = std::make_shared<Entry>();
    entry->path = path;
    entry->time = time;
    std::string text, error;
    if (!ReadText(path, text)) return entry;
    std::string log = ShowdownReplay::ExtractLog(text);
    if (log.empty()) return entry;
    entry->ok = ShowdownReplay::Convert(log, entry->result, error);
    if (!entry->ok) SPDLOG_WARN("Showdown replay {}: {}", Port::PathUtf8(path), error);
    return entry;
}

bool OnDrop(char* path) {
    std::string text, error;
    if (path == nullptr || !ReadText(fs::u8path(path), text)) return false;
    std::string log = ShowdownReplay::ExtractLog(text);
    if (log.empty()) return false; // not a replay: the other handlers' turn
    ShowdownReplay::Result result;
    if (!ShowdownReplay::Convert(log, result, error)) {
        Notify("Cannot play this replay: " + error);
        return true;
    }
    std::error_code ec;
    fs::create_directories(Folder(), ec);
    char name[32];
    snprintf(name, sizeof name, "%08X.log", ShowdownReplay::IdOf(log));
    std::ofstream out(Folder() / name, std::ios::binary);
    out << log;
    out.close();
    if (!out) {
        Notify("Could not copy the replay into " + Port::PathUtf8(Folder()));
        return true;
    }
    std::lock_guard<std::mutex> lock(sMutex);
    sChanged = true;
    Notify("Added " + result.p1 + " vs " + result.p2 + ": Showdown Replays on the main menu");
    return true;
}

} // namespace

extern "C" {

void Port_ShowdownReplays_Init(void) {
    auto window = Port::GetWindow();
    auto drop = window != nullptr ? window->GetContext()->GetChildren().GetFirst<Ship::FileDrop>() : nullptr;
    if (drop != nullptr) drop->RegisterDropHandler(OnDrop);
}

int Port_ShowdownReplays_List(void) {
    std::lock_guard<std::mutex> lock(sMutex);
    std::error_code ec;
    // made on the first visit, so replays can be put there by hand
    if (!fs::is_directory(Folder(), ec)) fs::create_directories(Folder(), ec);
    sListed.clear();
    sChanged = false;
    for (fs::directory_iterator it(Folder(), ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fileError;
        if (!it->is_regular_file(fileError)) continue;
        auto entry = Read(it->path());
        if (entry->ok) sListed.push_back(entry);
    }
    std::sort(sListed.begin(), sListed.end(), [](const auto& a, const auto& b) { return a->time > b->time; });
    return (int)sListed.size();
}

int Port_ShowdownReplays_Changed(void) {
    std::lock_guard<std::mutex> lock(sMutex);
    return sChanged;
}

const SdBattle* Port_ShowdownReplays_Get(int index) {
    std::lock_guard<std::mutex> lock(sMutex);
    if (index < 0 || index >= (int)sListed.size()) return nullptr;
    return &sListed[index]->result.battle;
}

const char* Port_ShowdownReplays_Format(int index) {
    std::lock_guard<std::mutex> lock(sMutex);
    if (index < 0 || index >= (int)sListed.size()) return "";
    const std::string& format = sListed[index]->result.format;
    size_t skip = format.find("] "); // "[Gen 1] OU": every replay here is Gen 1
    return format.c_str() + (skip == std::string::npos ? 0 : skip + 2);
}

const SdBattle* Port_ShowdownReplays_Open(int index) {
    std::lock_guard<std::mutex> lock(sMutex);
    if (index < 0 || index >= (int)sListed.size()) return nullptr;
    sPlaying = sListed[index];
    return &sPlaying->result.battle;
}

const SdBattle* Port_ShowdownReplays_BootFile(void) {
    const char* path = getenv("PORT_SHOWDOWN_REPLAY");
    if (path == nullptr || *path == '\0') return nullptr;
    std::lock_guard<std::mutex> lock(sMutex);
    sPlaying = Read(fs::u8path(path));
    if (sPlaying->ok) return &sPlaying->result.battle;
    fprintf(stderr, "[showdown] cannot play %s\n", path);
    return nullptr;
}

} // extern "C"
