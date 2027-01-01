#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// A save file the game cannot open by its path: Android's file picker hands out content:// links. The game works on a
// copy in its own files, and these functions keep the copy and the file the player chose (the original) the same:
//   <copy>            the working copy, which the launcher, the save editor and the game use as any other save
//   <copy>.original   the link to the original
//   <copy>.base       what both held when they were last the same, which tells which of them changed since
// A link that is not content:// is a path, which the tests use.
namespace Port {
enum class LinkedSaveState {
    NotLinked,   // an ordinary save file
    Same,        // both hold the same now
    Conflict,    // both had changed: the copy now holds the original, and its own state is in the copy's .backups
    Unreadable,  // the original cannot be read, or has another size: the copy stays as it is
    Unwritable,  // the copy has changes that could not be written to the original
};
// Links a fresh copy to its original.
bool LinkSave(const std::filesystem::path& copy, const std::string& original, std::string& error);
// The link of a copy, empty for an ordinary save file.
std::string LinkedSaveOriginal(const std::filesystem::path& copy);
// Brings both up to date: before the copy is read, and after it was written. Does nothing for an ordinary save.
LinkedSaveState SyncLinkedSave(const std::filesystem::path& copy);
// Whether the copy has changes of Stadion's own that no other file has.
bool CopyHasOwnChanges(const std::filesystem::path& copy);
// Whether another program changed the original since the last sync. False when it cannot be opened.
bool LinkedSaveChanged(const std::filesystem::path& copy);

#if defined(__ANDROID__)
// Keeps the access to a picked file for the next starts. Whether Android allows to read and write it from now on.
bool KeepAccess(const std::string& uri);
#endif
} // namespace Port
