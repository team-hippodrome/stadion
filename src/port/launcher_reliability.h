#pragma once
#include "launcher_files.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <string>
#include <vector>

namespace Port {
struct LauncherSlot { bool enabled = false; std::string rom, save; };
struct LauncherCheck { std::vector<std::string> errors, warnings; };
LauncherCheck CheckLauncherFiles(const std::filesystem::path& directory, const std::string& save,
                                 const std::array<LauncherSlot, 4>& slots, StadiumSaveKind kind = StadiumSaveKind::Any);
// Preserve the previous on-disk save once per process/session, then replace atomically.
// At most five previous session snapshots are retained beside each save.
bool WriteProtectedSave(const std::filesystem::path& path, const uint8_t* data, size_t size, std::string& error);
// Watches a save file the game holds in memory: has another program changed it since the game read or wrote it?
// A file that is missing, or that holds the same bytes again (a sync tool), has not changed. Once it has, it stays so.
// For the copy of a file elsewhere (linked_save.h) it watches that file too, once per second from another thread, as
// Android may take a while to open it.
class SaveFileWatch {
public:
    // Reads the file and returns what it holds (nothing when there is no file yet).
    const std::vector<uint8_t>& Start(const std::filesystem::path& path);
    // Cheap enough for every frame: looks at the file's time and size a few times per second, and reads it only when they
    // moved. A difference has to last for two looks, so that a file caught half written is read again.
    bool Changed();
    // Compares the contents at once: call it before overwriting the file.
    bool ChangedNow();
    // The game itself wrote the file.
    void Wrote(const uint8_t* data, size_t size);

private:
    bool Look(bool now);
    bool LookAtOriginal();
    bool Stamp(std::filesystem::file_time_type& time, uintmax_t& size) const;
    std::filesystem::path path;
    std::vector<uint8_t> known;
    bool exists = false, suspect = false, changed = false;
    std::filesystem::file_time_type time{};
    uintmax_t size = 0;
    std::chrono::steady_clock::time_point lastLook{}, lastOriginalLook{};
    bool linked = false, originalSuspect = false;
    std::future<bool> originalLook;
};
bool ExportStadiumSave(const std::filesystem::path& source, const std::filesystem::path& directory,
                        std::string& exported, std::string& error);
// Before the config is loaded: an empty or unreadable config is renamed to <config>.broken and replaced by
// <config>.bak when that holds a JSON object (else the game starts with default settings); a good config is copied
// to <config>.bak. Returns what was done for the log, empty when the config was fine or absent.
std::string RecoverConfigFile(const std::filesystem::path& path);
void ReportSaveFailure(const std::string& error);
std::string TakeSaveFailure();
std::string RedactDiagnosticLog(const std::string& text);
bool ExportLauncherDiagnostics(const std::filesystem::path& directory, const std::string& build,
                                const std::string& requested, const std::string& active,
                                std::string& exported, std::string& error);
} // namespace Port
