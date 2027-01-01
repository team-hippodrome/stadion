#include "linked_save.h"
#include "launcher_reliability.h"
#include "file_io.h"
#include <cstdio>
#include <mutex>
#if defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <jni.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace Port {
namespace {
constexpr size_t kLimit = 1u << 20; // (the largest Game Boy battery RAM is 128 KiB)
std::mutex linkMutex;               // the game's watch looks at the original from another thread

fs::path Beside(const fs::path& copy, const char* extension) { return fs::u8path(PathUtf8(copy) + extension); }

#if defined(__ANDROID__)
// Calls an int method of StadionActivity with one or two strings; `failed` when there is none or it throws.
int CallActivity(const char* name, const std::string& first, const char* second, int failed) {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr) return failed;
    int result = failed;
    jclass cls = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(cls, name, second != nullptr ? "(Ljava/lang/String;Ljava/lang/String;)I"
                                                                    : "(Ljava/lang/String;)I");
    if (method != nullptr) {
        jstring a = env->NewStringUTF(first.c_str());
        jstring b = second != nullptr ? env->NewStringUTF(second) : nullptr;
        result = second != nullptr ? env->CallIntMethod(activity, method, a, b) : env->CallIntMethod(activity, method, a);
        env->DeleteLocalRef(a);
        if (b != nullptr) env->DeleteLocalRef(b);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result = failed;
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return result;
}
#endif

// write: for changing bytes in place (the file is not emptied first)
FILE* Open(const std::string& file, bool write) {
#if defined(__ANDROID__)
    if (file.rfind("content://", 0) == 0) {
        const int fd = CallActivity("openPicked", file, write ? "rw" : "r", -1);
        if (fd < 0) return nullptr;
        FILE* f = fdopen(fd, write ? "r+b" : "rb");
        if (f == nullptr) close(fd);
        return f;
    }
#endif
    return OpenFileUtf8(file.c_str(), write ? "r+b" : "rb");
}

bool Read(const std::string& file, std::vector<uint8_t>& data) {
    FILE* in = Open(file, false);
    if (in == nullptr) return false;
    data.resize(kLimit + 1);
    data.resize(fread(data.data(), 1, data.size(), in));
    const bool ok = ferror(in) == 0 && data.size() <= kLimit;
    fclose(in);
    return ok;
}

// The same size only: a stop in the middle leaves each byte old or new (Interrupted).
bool WriteInPlace(const std::string& file, const std::vector<uint8_t>& data) {
    FILE* out = Open(file, true);
    if (out == nullptr) return false;
    bool ok = fwrite(data.data(), 1, data.size(), out) == data.size() && fflush(out) == 0;
#if defined(__ANDROID__)
    if (ok) fsync(fileno(out)); // (not every provider's files have it)
#endif
    if (fclose(out) != 0) ok = false;
    std::vector<uint8_t> check;
    return ok && Read(file, check) && check == data;
}

// Whether the original is what this program left when it was stopped while writing the copy over it.
bool Interrupted(const std::vector<uint8_t>& original, const std::vector<uint8_t>& copy, const std::vector<uint8_t>& base) {
    if (original.size() != copy.size() || original.size() != base.size()) return false;
    for (size_t i = 0; i < original.size(); i++) {
        if (original[i] != copy[i] && original[i] != base[i]) return false;
    }
    return true;
}

std::string Original(const fs::path& copy) {
    std::vector<uint8_t> link;
    std::error_code ec;
    const fs::path file = Beside(copy, ".original");
    if (!fs::exists(file, ec) || !Read(PathUtf8(file), link)) return "";
    return std::string(link.begin(), link.end());
}

bool WriteBase(const fs::path& copy, const std::vector<uint8_t>& data) {
    const fs::path base = Beside(copy, ".base"), temporary = Beside(copy, ".base.new");
    FILE* out = OpenFileUtf8(PathUtf8(temporary).c_str(), "wb");
    if (out == nullptr) return false;
    bool ok = fwrite(data.data(), 1, data.size(), out) == data.size();
    if (fclose(out) != 0) ok = false;
    std::error_code ec;
    if (ok) fs::rename(temporary, base, ec);
    if (!ok || ec) { fs::remove(temporary, ec); return false; }
    return true;
}
} // namespace

bool LinkSave(const fs::path& copy, const std::string& original, std::string& error) {
    std::lock_guard<std::mutex> guard(linkMutex);
    std::vector<uint8_t> data;
    bool ok = Read(PathUtf8(copy), data) && WriteBase(copy, data);
    if (ok) {
        const fs::path file = Beside(copy, ".original");
        FILE* out = OpenFileUtf8(PathUtf8(file).c_str(), "wb");
        ok = out != nullptr && fwrite(original.data(), 1, original.size(), out) == original.size();
        if (out != nullptr && fclose(out) != 0) ok = false;
        std::error_code ec;
        if (!ok) fs::remove(file, ec);
    }
    if (!ok) error = "Cannot create file: " + PathUtf8(Beside(copy, ".original"));
    return ok;
}

std::string LinkedSaveOriginal(const fs::path& copy) {
    std::lock_guard<std::mutex> guard(linkMutex);
    return Original(copy);
}

LinkedSaveState SyncLinkedSave(const fs::path& copy) {
    std::lock_guard<std::mutex> guard(linkMutex);
    const std::string link = Original(copy);
    if (link.empty()) return LinkedSaveState::NotLinked;
    std::vector<uint8_t> original, own, base;
    std::error_code ec;
    const bool missing = !fs::exists(copy, ec);
    if ((!missing && !Read(PathUtf8(copy), own)) || !Read(PathUtf8(Beside(copy, ".base")), base)) base.clear();
    if (!Read(link, original) || original.empty() || (!missing && original.size() != own.size())) {
        return LinkedSaveState::Unreadable;
    }
    if (original == own) {
        if (base != own) WriteBase(copy, own);
        return LinkedSaveState::Same;
    }
    const bool copyChanged = !missing && own != base;
    if (copyChanged && (original == base || Interrupted(original, own, base))) {
        if (!WriteInPlace(link, own)) return LinkedSaveState::Unwritable;
        fprintf(stderr, "[linked save] wrote the changes to the chosen file\n");
        WriteBase(copy, own);
        return LinkedSaveState::Same;
    }
    std::string error;
    if (!WriteProtectedSave(copy, original.data(), original.size(), error)) {
        fprintf(stderr, "[linked save] %s\n", error.c_str());
        return LinkedSaveState::Unreadable;
    }
    fprintf(stderr, "[linked save] read the chosen file's newer state%s\n",
            copyChanged ? "; the copy had changed too and is kept in its .backups folder" : "");
    WriteBase(copy, original);
    return copyChanged ? LinkedSaveState::Conflict : LinkedSaveState::Same;
}

bool CopyHasOwnChanges(const fs::path& copy) {
    std::lock_guard<std::mutex> guard(linkMutex);
    std::error_code ec;
    if (Original(copy).empty()) return fs::exists(Beside(copy, ".backups"), ec); // (WriteProtectedSave makes it)
    std::vector<uint8_t> own, base;
    return Read(PathUtf8(copy), own) && Read(PathUtf8(Beside(copy, ".base")), base) && own != base;
}

bool LinkedSaveChanged(const fs::path& copy) {
    std::lock_guard<std::mutex> guard(linkMutex);
    const std::string link = Original(copy);
    std::vector<uint8_t> original, own, base;
    if (link.empty() || !Read(link, original) || !Read(PathUtf8(Beside(copy, ".base")), base) ||
        !Read(PathUtf8(copy), own)) {
        return false;
    }
    return original != base && original != own && !Interrupted(original, own, base);
}

#if defined(__ANDROID__)
bool KeepAccess(const std::string& uri) { return CallActivity("keepAccess", uri, nullptr, 0) != 0; }
#endif
} // namespace Port
