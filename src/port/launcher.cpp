// Launcher shown inside the game window when the port is started without a ROM argument (macOS, Linux, Windows). Same
// design as the macOS app's launcher (tools/launcher/Launcher.swift): four player cards with the Game Boy cartridge
// of each Transfer Pak (picture, game, trainer from the save, save file) and a bar with the Stadium ROM, its save and
// PLAY. The choices are remembered in stadion.cfg.json and passed to the game the way the command line does
// (PORT_FLASH_FILE, PORT_GB_ROM*, PORT_GB_SAVE*). Auto-play skips it next time (hold Shift while starting to see it
// again); Debug adds a button that opens the save editor (save_editor/save_editor_ui.cpp, built in: it takes the
// launcher's place until it is closed; on the handheld layout it is under Files & help). Controls
// swaps the player cards for the key and controller bindings of each player (libultraship's ControlDeck mappings).
// Renderer picks libultraship's window backend (Window.Backend.Id); it applies the next time the game starts.
// Graphics swaps the player cards for the drawing settings (resolution scale, anti-aliasing, VSync, Smooth motion,
// frame skipping when the graphics chip falls behind), with a preset for slow ones such as an Intel HD 520; they apply
// at once and are kept in stadion.cfg.json.
// Android (or PORT_LAUNCHER_HANDHELD=1) shows a handheld layout instead: the Stadium cartridge and a big PLAY, the
// Transfer Pak cards and the controls on pages of their own, everything reachable with the gamepad (D-pad or stick
// moves the focus, A presses, B goes back) as well as by touch.
#include "launcher.h"
#include "launcher_files.h"
#include "texture_pack.h"
#include "gb_cart_art.h"
#include "launcher_reliability.h"
#include "linked_save.h"
#include "gb_jp_save.h"
#include "language_prompt.h"
#include "launcher_text.h"
#include "graphics_advisor.h"
#include "port_platform.h"
#include "Engine.h"
#include "rom_check.h"
#include "rom_version.h"
#include "StadionPort.h" // BTN_LZ
#include "save_editor/save_editor_ui.h"
#include "pad_assign.h"
#include "enhancements/enhancements.h"
#include "rules/rules.h"
#include "restored_content.h"
#include "cheats.h"

#include <chrono>
#include <libultraship/libultraship.h>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // BringWindowToDisplayFront
#include <libultraship/bridge/consolevariablebridge.h>
#include <libultraship/bridge/controllerbridge.h>
#include <libultraship/bridge/resourcebridge.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/Controller.h>
#include <ship/controller/controldevice/controller/mapping/factories/AxisDirectionMappingFactory.h>
#include <ship/controller/controldevice/controller/mapping/factories/ButtonMappingFactory.h>
#include <ship/controller/controldevice/controller/mapping/keyboard/KeyboardKeyToAxisDirectionMapping.h>
#include <ship/controller/controldevice/controller/mapping/keyboard/KeyboardKeyToButtonMapping.h>
#include <ship/window/gui/IconsFontAwesome4.h>
#include <ship/core/Context.h>
#include <ship/config/Config.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <ship/window/gui/GuiWindow.h>
#include <fast/Fast3dGui.h>
#include <fast/Fast3dWindow.h>

#include <algorithm>
#include <array>
#include <map>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#if defined(__ANDROID__)
#include <jni.h>
#endif
#include <fstream>
#include <list>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <utility>

#include <imgui_impl_opengl3.h>
#ifdef _WIN32
#include <imgui_impl_dx11.h>
#endif
#ifdef ENABLE_VULKAN
#include <imgui_impl_vulkan.h>
#endif
#ifdef __APPLE__
#include <objc/message.h>
namespace MTL {
class Device;
}
bool ImGui_ImplMetal_CreateFontsTexture(MTL::Device* device); // (imgui_impl_metal.h, without all of metal-cpp)
#endif

namespace {

namespace fs = std::filesystem;
using Port::Tr;
using Port::TrMessage;
using Port::TrRule;

// ---- choices, stored as CVars (gLauncher.*) -------------------------------------------------------------------------

struct GbSlot {
    bool enabled = false;
    std::string rom, save;
};

struct State {
    std::string rom;
    std::string westernSave, japaneseSave; // the Stadium save of each game; see Save()
    std::array<GbSlot, 4> gb;
    std::array<std::string, 3> extraRoms; // other Stadium releases beside the ROM, in any order (restored content)
    bool autoPlay = false, debug = false;
    bool smooth = false; // frame interpolation (interp.cpp)
    int aspect = 0;      // the game picture: 0 = 4:3, 1 = 16:9 (Engine.cpp, AspectSetting)
    int renderer = 0;    // the requested window backend (Fast::WindowBackend), used from the next start

    // the save of the game the chosen ROM starts
    std::string& Save();
    const std::string& Save() const { return const_cast<State*>(this)->Save(); }
};

std::string Key(const char* name) {
    return std::string("gLauncher.") + name;
}
std::string GbKey(int i, const char* name) {
    return "gLauncher.Gb" + std::to_string(i + 1) + "." + name;
}

// The Japanese game keeps its own save: its records differ from the western ones, and each game clears what it does not
// know as its own.
std::string DefaultSave(bool japanese) {
    return Ship::Context::GetPathRelativeToAppDirectory(japanese ? "saves/stadium-jp.flash" : "saves/stadium.flash");
}

// the Game Boy save next to the cartridge unless one was chosen
std::string GbSave(const GbSlot& g) {
    if (!g.save.empty() || g.rom.empty()) {
        return g.save;
    }
    return fs::path(g.rom).replace_extension(".sav").string();
}

std::array<Port::LauncherSlot, 4> PreflightSlots(const State& s) {
    std::array<Port::LauncherSlot, 4> slots;
    for (size_t i = 0; i < slots.size(); i++) slots[i] = {s.gb[i].enabled, s.gb[i].rom, GbSave(s.gb[i])};
    return slots;
}
Port::StadiumSaveKind SaveKind(const State& s) {
    return &s.Save() == &s.japaneseSave ? Port::StadiumSaveKind::Japanese : Port::StadiumSaveKind::Western;
}
std::string CheckText(const Port::LauncherCheck& check) {
    std::string text;
    for (const auto& e : check.errors) text += Tr("CHECK_ERROR", { TrMessage(e) }) + "\n\n";
    for (const auto& w : check.warnings) text += Tr("CHECK_NOTICE", { TrMessage(w) }) + "\n\n";
    return text.empty() ? Tr("CHECK_ALL_READY") : text;
}
bool ReadyToPlay(const State& s) {
    const auto check = Port::CheckLauncherFiles(fs::u8path(Ship::Context::GetAppDirectoryPath()), s.Save(), PreflightSlots(s), SaveKind(s));
    if (check.errors.empty() && check.warnings.empty()) return true;
    const auto text = CheckText(check);
    if (!check.errors.empty()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Tr("CHECK_SETTINGS_TITLE").c_str(), text.c_str(), nullptr);
        return false;
    }
    const std::string back = Tr("BACK"), playAnyway = Tr("PLAY_ANYWAY"), title = Tr("CHECK_SAVES_TITLE");
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, back.c_str()},
                                               {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, playAnyway.c_str()}};
    SDL_MessageBoxData box{}; box.flags = SDL_MESSAGEBOX_WARNING; box.title = title.c_str();
    box.message = text.c_str(); box.numbuttons = 2; box.buttons = buttons;
    int selected = 0;
    return SDL_ShowMessageBox(&box, &selected) && selected == 1;
}
void OpenFolder(const fs::path& path) {
    std::error_code ec; fs::create_directories(path, ec);
#if !defined(__ANDROID__)
    if (!ec) {
        std::string url = "file://";
        const auto value = Port::PathUtf8(fs::absolute(path));
#ifdef _WIN32
        url += "/";
#endif
        const char hex[] = "0123456789ABCDEF";
        for (unsigned char c : value) {
            if (c == '\\') url += '/';
            else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~') url += c;
            else { url += '%'; url += hex[c >> 4]; url += hex[c & 15]; }
        }
        if (SDL_OpenURL(url.c_str())) return;
    }
#endif
    const auto text = Tr("FOLDER_TEXT", { Port::PathUtf8(path) });
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, Tr("FOLDER_TITLE").c_str(), text.c_str(), nullptr);
}

// ---- the renderer: libultraship's window backends ------------------------------------------------------------------

// short (the launcher's button); config: libultraship's own name, as Fast3dWindow::GetWindowBackendName writes it
const char* RendererName(int id, bool config = false) {
    switch (id) {
        case Fast::FAST3D_DXGI_DX11:
            return config ? "DirectX 11" : "DX11";
        case Fast::FAST3D_SDL_OPENGL:
            return "OpenGL";
        case Fast::FAST3D_SDL_METAL:
            return "Metal";
        case Fast::FAST3D_SDL_VULKAN:
            return "Vulkan";
    }
    return "?";
}

// the backends this build has; Vulkan is listed when built in (whether a driver is installed is only checked when the
// game starts with it: without one the game starts with the default renderer)
std::vector<int> Renderers() {
    std::vector<int> ids;
    if (auto list = Port::GetWindow()->GetAvailableWindowBackends()) {
        ids = *list;
    }
#ifdef ENABLE_VULKAN
    if (std::find(ids.begin(), ids.end(), (int)Fast::FAST3D_SDL_VULKAN) == ids.end()) {
        ids.push_back(Fast::FAST3D_SDL_VULKAN);
    }
#endif
    return ids;
}

int ActiveRenderer() {
    return Port::GetWindow()->GetWindowBackend();
}

State Load() {
    State s;
    const auto directory = fs::u8path(Ship::Context::GetAppDirectoryPath());
    s.rom = Port::ResolveLauncherPath(CVarGetString(Key("Rom").c_str(), ""), directory);
    s.westernSave = Port::ResolveLauncherPath(CVarGetString(Key("Save").c_str(), DefaultSave(false).c_str()), directory);
    s.japaneseSave = Port::ResolveLauncherPath(CVarGetString(Key("SaveJapan").c_str(), DefaultSave(true).c_str()), directory);
    for (int i = 0; i < 4; i++) {
        s.gb[i].enabled = CVarGetInteger(GbKey(i, "Enabled").c_str(), 0) != 0;
        s.gb[i].rom = Port::ResolveLauncherPath(CVarGetString(GbKey(i, "Rom").c_str(), ""), directory);
        s.gb[i].save = Port::ResolveLauncherPath(CVarGetString(GbKey(i, "Save").c_str(), ""), directory);
    }
    for (int i = 0; i < 3; i++) {
        const std::string key = "ExtraRom" + std::to_string(i + 1);
        s.extraRoms[i] = Port::ResolveLauncherPath(CVarGetString(Key(key.c_str()).c_str(), ""), directory);
    }
    s.autoPlay = CVarGetInteger(Key("AutoPlay").c_str(), 0) != 0;
    s.debug = CVarGetInteger(Key("Debug").c_str(), 0) != 0;
    s.smooth = CVarGetInteger("gPort.Interpolate", 0) != 0;
    s.aspect = Port::AspectSetting();
    s.renderer = CVarGetInteger(Key("Renderer").c_str(), ActiveRenderer());
    const std::vector<int> renderers = Renderers();
    if (std::find(renderers.begin(), renderers.end(), s.renderer) == renderers.end()) {
        s.renderer = ActiveRenderer();
    }
    return s;
}

void Store(const State& s) {
    const auto directory = fs::u8path(Ship::Context::GetAppDirectoryPath());
    CVarSetString(Key("Rom").c_str(), Port::StoreLauncherPath(s.rom, directory).c_str());
    CVarSetString(Key("Save").c_str(), Port::StoreLauncherPath(s.westernSave, directory).c_str());
    CVarSetString(Key("SaveJapan").c_str(), Port::StoreLauncherPath(s.japaneseSave, directory).c_str());
    for (int i = 0; i < 4; i++) {
        CVarSetInteger(GbKey(i, "Enabled").c_str(), s.gb[i].enabled ? 1 : 0);
        CVarSetString(GbKey(i, "Rom").c_str(), Port::StoreLauncherPath(s.gb[i].rom, directory).c_str());
        CVarSetString(GbKey(i, "Save").c_str(), Port::StoreLauncherPath(s.gb[i].save, directory).c_str());
    }
    for (int i = 0; i < 3; i++) {
        const std::string key = "ExtraRom" + std::to_string(i + 1);
        CVarSetString(Key(key.c_str()).c_str(), Port::StoreLauncherPath(s.extraRoms[i], directory).c_str());
    }
    CVarSetInteger(Key("AutoPlay").c_str(), s.autoPlay ? 1 : 0);
    CVarSetInteger(Key("Debug").c_str(), s.debug ? 1 : 0);
    CVarSetInteger("gPort.Interpolate", s.smooth ? 1 : 0);
    CVarSetInteger("gPort.Aspect", s.aspect);
    Port::ApplyAspect();
    // the window reads Window.Backend.Id when it starts (and writes the backend it got: the request is kept apart)
    CVarSetInteger(Key("Renderer").c_str(), s.renderer);
    auto config = Port::GetWindow()->GetContext()->GetChildren().GetFirst<Ship::Config>();
    if (config != nullptr && config->GetInt("Window.Backend.Id", -1) != s.renderer) {
        config->SetInt("Window.Backend.Id", s.renderer);
        config->SetString("Window.Backend.Name", RendererName(s.renderer, true));
        config->Save();
    }
    CVarSave();
}

void SetEnv(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

std::vector<uint8_t> ReadFile(const std::string& path, size_t maxBytes = SIZE_MAX) {
    std::vector<uint8_t> d;
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) {
        return d;
    }
    f.seekg(0, std::ios::end);
    size_t n = std::min((size_t)f.tellg(), maxBytes);
    f.seekg(0);
    d.resize(n);
    f.read((char*)d.data(), (std::streamsize)n);
    return d;
}

// ---- checks and cartridge information --------------------------------------------------------------------------------

static PortRomVersion sCheckedRomVersion = PORT_ROM_VERSION_COUNT; // of the file CheckRom last hashed

// "" when the file is an accepted Pokémon Stadium ROM (rom_check.h: USA, Europe or Japan) in .z64 byte order, else what is
// wrong with it, in the launcher's language
std::string CheckRom(const std::string& path) {
    if (path.empty()) {
        return Tr("MSG_ROM_NONE");
    }
    std::vector<uint8_t> h = ReadFile(path, 0x40);
    if (h.empty()) {
        return Tr("MSG_ROM_CANNOT_OPEN");
    }
    if (h.size() < 0x40) {
        return Tr("MSG_ROM_NOT_N64");
    }
    if (h[0] == 0x37 && h[1] == 0x80) {
        return Tr("MSG_ROM_V64");
    }
    if (h[0] == 0x40 && h[1] == 0x12) {
        return Tr("MSG_ROM_N64");
    }
    if (h[0] != 0x80 || h[1] != 0x37) {
        return Tr("MSG_ROM_NOT_N64");
    }
    if (Port::OtherStadiumOf(h.data(), h.size()) != Port::OtherStadium::None) {
        return Tr("MSG_ROM_WRONG_STADIUM");
    }
    if (memcmp(h.data() + 0x20, "POKEMON STADIUM", 15) != 0) {
        return Tr("MSG_ROM_NOT_STADIUM");
    }
    // the whole file: the original dump's SHA-1 (rom_check.h). Hashed once per file version (this runs every frame).
    static std::string sPath, sResult;
    static uintmax_t sSize = 0;
    static fs::file_time_type sTime;
    std::error_code ec;
    const fs::path p = fs::u8path(path);
    const uintmax_t size = fs::file_size(p, ec);
    const fs::file_time_type time = ec ? fs::file_time_type() : fs::last_write_time(p, ec);
    if (path != sPath || size != sSize || time != sTime) {
        sPath = path;
        sSize = size;
        sTime = time;
        sResult = Port::CheckRomDumpFile(path, &sCheckedRomVersion);
    }
    return TrMessage(sResult);
}

Port::OtherStadium OtherStadiumFile(const std::string& path) {
    const std::vector<uint8_t> h = ReadFile(path, 0x40);
    return Port::OtherStadiumOf(h.data(), h.size());
}

std::string& State::Save() {
    CheckRom(rom); // hashes the file only when it changed
    return sCheckedRomVersion == PORT_ROM_JP ? japaneseSave : westernSave;
}

// the release of an extra ROM file (restored content), or PORT_ROM_VERSION_COUNT; hashed once per file version
PortRomVersion ExtraRomVersionOf(const std::string& path) {
    struct Entry {
        uintmax_t size = 0;
        fs::file_time_type time;
        PortRomVersion version = PORT_ROM_VERSION_COUNT;
    };
    static std::map<std::string, Entry> sCache;
    std::error_code ec;
    const fs::path p = fs::u8path(path);
    const uintmax_t size = fs::file_size(p, ec);
    const fs::file_time_type time = ec ? fs::file_time_type() : fs::last_write_time(p, ec);
    auto it = sCache.find(path);
    if (it == sCache.end() || it->second.size != size || it->second.time != time) {
        Entry e;
        e.size = size;
        e.time = time;
        e.version = size == Port::kRomSize ? Port::ExtraRomVersionOfSha1(Port::Sha1HexFile(path)) : PORT_ROM_VERSION_COUNT;
        it = sCache.insert_or_assign(path, e).first;
    }
    return it->second.version;
}

// "Pokémon Stadium (USA 1.0)" etc., in the launcher's language
std::string ReleaseLabel(PortRomVersion version) {
    static const std::map<PortRomVersion, const char*> kNames = {
        { PORT_ROM_US, "RELEASE_USA_1_0" },         { PORT_ROM_US_REV1, "RELEASE_USA_REV1" },
        { PORT_ROM_US_REV2, "RELEASE_USA_REV2" },   { PORT_ROM_EU, "RELEASE_EUROPE_1_0" },
        { PORT_ROM_EU_REV1, "RELEASE_EUROPE_REV1" }, { PORT_ROM_FR, "RELEASE_FRANCE" },
        { PORT_ROM_DE, "RELEASE_GERMANY" },         { PORT_ROM_ES, "RELEASE_SPAIN" },
        { PORT_ROM_IT, "RELEASE_ITALY" },           { PORT_ROM_JP, "RELEASE_JAPAN" },
    };
    const auto name = kNames.find(version);
    return name == kNames.end() ? std::string("Pokémon Stadium") : Tr("RELEASE", { Tr(name->second) });
}

// the same for the ROM CheckRom accepted (PORT_ANY_ROM: one of no known release)
std::string RomLabel() {
    return ReleaseLabel(sCheckedRomVersion);
}

struct CartInfo {
    std::string kind;  // "yellow" | "red" | "blue" | "green" | "" : picks the cartridge colour
    std::string label; // e.g. "Pokémon Gelb"
    std::string trainer, trainerId; // from the save, when its main-data checksum is right
};

const char* Gen1Char(uint8_t b, char* buf) {
    if (b >= 0x80 && b <= 0x99) { buf[0] = (char)('A' + (b - 0x80)); buf[1] = 0; return buf; }
    if (b >= 0xA0 && b <= 0xB9) { buf[0] = (char)('a' + (b - 0xA0)); buf[1] = 0; return buf; }
    if (b >= 0xF6) { buf[0] = (char)('0' + (b - 0xF6)); buf[1] = 0; return buf; }
    switch (b) { // German charmap extras
        case 0x7F: return " ";
        case 0xC0: return "Ä";
        case 0xC1: return "Ö";
        case 0xC2: return "Ü";
        case 0xC3: return "ä";
        case 0xC4: return "ö";
        case 0xC5: return "ü";
        default: return "";
    }
}

// as Launcher.swift's inspectCart
CartInfo InspectCart(const std::string& rom, const std::string& save) {
    CartInfo info;
    std::vector<uint8_t> r = ReadFile(rom, 0x150);
    if (r.size() < 0x150) {
        info.label = rom.empty() ? "" : Tr("NOT_GB_ROM");
        return info;
    }
    std::string title;
    for (int i = 0x134; i < 0x144; i++) {
        title += (r[i] < 0x20 || r[i] > 0x7E) ? ' ' : (char)r[i];
    }
    bool german = rom.find("Germany") != std::string::npos || rom.find("(G)") != std::string::npos;
    if (title.find("YEL") != std::string::npos || title.find("GELB") != std::string::npos) {
        info.kind = "yellow";
        info.label = german ? "Pokémon Gelb" : "Pokémon Yellow";
    } else if (title.find("RED") != std::string::npos || title.find("ROT") != std::string::npos) {
        info.kind = "red";
        info.label = german ? "Pokémon Rot" : "Pokémon Red";
    } else if (title.find("BLUE") != std::string::npos || title.find("BLAU") != std::string::npos) {
        info.kind = "blue";
        info.label = german ? "Pokémon Blau" : "Pokémon Blue";
    } else if (title.find("GREEN") != std::string::npos) {
        info.kind = "green";
        info.label = "Pokémon Green";
    } else {
        size_t end = title.find_last_not_of(' ');
        info.label = end == std::string::npos ? Tr("UNKNOWN_CARTRIDGE") : title.substr(0, end + 1);
    }
    std::vector<uint8_t> s = ReadFile(save);
    if (Port::IsJapaneseGen1Rom(r.data(), r.size())) { // Japanese layout, names in kana: shown in romaji
        info.label += " (Japan)";
        std::string name;
        unsigned id = 0;
        if (Port::JapaneseSaveTrainer(s.data(), s.size(), name, id)) {
            char text[8];
            snprintf(text, sizeof text, "%05u", id);
            info.trainer = name;
            info.trainerId = text;
        }
    } else if (s.size() >= 0x3524) {
        uint32_t sum = 0;
        for (int i = 0x2598; i <= 0x3522; i++) {
            sum += s[i];
        }
        if ((uint8_t)~sum == s[0x3523]) {
            char buf[2];
            for (int i = 0x2598; i <= 0x25A2 && s[i] != 0x50 && s[i] != 0; i++) {
                info.trainer += Gen1Char(s[i], buf);
            }
            char id[8];
            snprintf(id, sizeof id, "%05d", (s[0x2605] << 8) | s[0x2606]);
            info.trainerId = id;
        }
    }
    return info;
}

// the cartridge's title Pokémon, decoded from the ROM (gb_cart_art.h); read again only when the file changes
const Port::GbCartArt& CartArt(const std::string& rom) {
    struct Entry {
        uintmax_t size = 0;
        fs::file_time_type time;
        Port::GbCartArt art;
    };
    static std::vector<std::pair<std::string, Entry>> sCache; // one per player slot in practice
    std::error_code ec;
    const fs::path p = fs::u8path(rom);
    const uintmax_t size = rom.empty() ? 0 : fs::file_size(p, ec);
    const fs::file_time_type time = ec || rom.empty() ? fs::file_time_type() : fs::last_write_time(p, ec);
    for (auto& [path, e] : sCache) {
        if (path == rom) {
            if (e.size != size || e.time != time) {
                e = Entry{ size, time, {} };
                if (size > 0 && size <= 8u << 20) Port::DecodeGbCartArt(ReadFile(rom), e.art);
            }
            return e.art;
        }
    }
    if (sCache.size() >= 8) sCache.erase(sCache.begin());
    Entry e{ size, time, {} };
    if (size > 0 && size <= 8u << 20) Port::DecodeGbCartArt(ReadFile(rom), e.art);
    sCache.emplace_back(rom, std::move(e));
    return sCache.back().second.art;
}

std::string FileName(const std::string& path) {
    return path.empty() ? std::string("-") : fs::u8path(path).filename().string();
}

// ---- native file dialogs (SDL); they report back through a callback, possibly on another thread ----------------------

std::mutex gPickLock;
std::string* gPickTarget = nullptr;
std::string gPickResult, gPickError;
bool gPickDone = false;
bool gPickStadiumSave = false;
std::string* gPickedFile = nullptr; // where ApplyPick just stored a file, until the launcher has looked at it
Port::StadiumSaveKind gPickSaveKind = Port::StadiumSaveKind::Any; // the save's game, when it is a Stadium save
std::string gPickExportSource;
bool gPickGbSave = false;   // the file is a Game Boy save, for the cartridge gPickGbRom
std::string gPickGbRom;
bool gPickNoAccess = false; // (Android) the save stays a copy

#if defined(__ANDROID__)
// Android's file picker returns content:// URIs, which the game's file functions cannot open: copy the picked file into
// the app's files (a separate imported/pick-N/<name> for each selection) and use that. The name comes from the URI's last part, e.g.
// ".../document/primary%3ADownload%2FPokemon%20Stadium.z64" -> "Pokemon Stadium.z64".
// the picked file's name as the file picker shows it (StadionActivity.displayName); "" if Android does not say
std::string ContentDisplayName(const std::string& uri) {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr) return "";
    std::string name;
    jclass cls = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(cls, "displayName", "(Ljava/lang/String;)Ljava/lang/String;");
    if (method != nullptr) {
        jstring juri = env->NewStringUTF(uri.c_str());
        auto result = static_cast<jstring>(env->CallObjectMethod(activity, method, juri));
        if (result != nullptr) {
            if (const char* chars = env->GetStringUTFChars(result, nullptr)) {
                name = chars;
                env->ReleaseStringUTFChars(result, chars);
            }
            env->DeleteLocalRef(result);
        }
        env->DeleteLocalRef(juri);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return name.find('/') == std::string::npos ? name : "";
}

std::string ImportPicked(const std::string& uri, std::string& error) {
    if (uri.rfind("content://", 0) != 0) {
        return uri;
    }
    std::string decoded;
    for (size_t i = 0; i < uri.size(); i++) {
        if (uri[i] == '%' && i + 2 < uri.size()) {
            decoded += (char)strtol(uri.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else {
            decoded += uri[i];
        }
    }
    // the link's last part, unless Android knows the name (the Downloads folder's links end in a number)
    std::string name = ContentDisplayName(uri);
    if (name.empty()) name = decoded.substr(decoded.find_last_of("/:") + 1);
    if (name.empty() || name == "." || name == "..") name = "picked";
    std::error_code ec;
    const auto root = fs::u8path(Ship::Context::GetPathRelativeToAppDirectory("imported"));
    fs::create_directories(root, ec);
    if (ec) { error = Tr("IMPORT_NO_FOLDER"); return ""; }
    fs::path dir;
    for (int n = 1; n <= 10000; n++) {
        const auto candidate = root / ("pick-" + std::to_string(n));
        if (fs::create_directory(candidate, ec)) { dir = candidate; break; }
        if (ec) break;
    }
    if (dir.empty()) { error = Tr("IMPORT_NO_COPY"); return ""; }
    const auto destination = dir / fs::u8path(name);
    const std::string dst = Port::PathUtf8(destination);
    SDL_IOStream* in = SDL_IOFromFile(uri.c_str(), "rb");
    SDL_IOStream* out = in != nullptr ? SDL_IOFromFile(dst.c_str(), "wb") : nullptr;
    bool copied = in != nullptr && out != nullptr;
    if (copied) {
        char chunk[65536];
        size_t n;
        while ((n = SDL_ReadIO(in, chunk, sizeof chunk)) > 0) {
            if (SDL_WriteIO(out, chunk, n) != n) { copied = false; break; }
        }
        copied = copied && SDL_GetIOStatus(in) == SDL_IO_STATUS_EOF;
    }
    if (out != nullptr && !SDL_CloseIO(out)) copied = false;
    if (in != nullptr) SDL_CloseIO(in);
    if (!copied) {
        fs::remove(destination, ec);
        fs::remove(dir, ec);
        error = Tr("IMPORT_INCOMPLETE");
        return "";
    }
    if (gPickGbSave) { // the copy follows the picked file from now on
        std::string unused;
        gPickNoAccess = !Port::KeepAccess(uri) || !Port::LinkSave(destination, uri, unused);
    }
    return dst;
}
#endif

void PickCallback(void*, const char* const* files, int) {
    std::string picked = files != nullptr && files[0] != nullptr ? files[0] : "";
    std::string error;
#if defined(__ANDROID__)
    picked = ImportPicked(picked, error);
#endif
    std::lock_guard<std::mutex> g(gPickLock);
    gPickResult = picked;
    gPickError = error;
    gPickDone = true;
}

SDL_Window* MainWindow() {
    int count = 0;
    SDL_Window* w = nullptr;
    if (SDL_Window** ws = SDL_GetWindows(&count)) {
        if (count > 0) {
            w = ws[0];
        }
        SDL_free(ws);
    }
    return w;
}

// The file dialogs' filters (two each: the kind of file, then all files). SDL reads them while a dialog is open, which
// may be after the call that opened it: they are only written when the next one opens (one dialog at a time, Pick).
enum class FileKind { Rom, Save, GbRom, GbSave, TexturePack };
const SDL_DialogFileFilter* FileFilter(FileKind kind) {
    static std::string sNames[5][2];
    static SDL_DialogFileFilter sFilters[5][2];
    static const struct {
        const char *name, *pattern;
    } kKinds[5] = { { "FILTER_N64_ROM", "z64" },
                    { "FILTER_N64_SAVE", "flash;fla;sra;sav;bin" },
                    { "FILTER_GB_ROM", "gb;gbc" },
                    { "FILTER_GB_SAVE", "sav" },
                    { "FILTER_TEXTURE_PACK", "sds4" } };
    const int k = (int)kind;
    sNames[k][0] = Tr(kKinds[k].name);
    sNames[k][1] = Tr("FILTER_ALL");
    sFilters[k][0] = { sNames[k][0].c_str(), kKinds[k].pattern };
    sFilters[k][1] = { sNames[k][1].c_str(), "*" };
    return sFilters[k];
}

void Pick(std::string* target, bool save, FileKind kind, const std::string& suggested = "", bool stadiumSave = false,
          Port::StadiumSaveKind saveKind = Port::StadiumSaveKind::Any) {
    {
        std::lock_guard<std::mutex> g(gPickLock);
        if (gPickTarget != nullptr || !gPickExportSource.empty()) {
            return; // one dialog at a time
        }
        gPickTarget = target;
        gPickDone = false;
        gPickError.clear();
        gPickStadiumSave = stadiumSave;
        gPickSaveKind = saveKind;
        gPickGbSave = kind == FileKind::GbSave;
        gPickNoAccess = false;
    }
    const SDL_DialogFileFilter* filters = FileFilter(kind);
    const int nfilters = 2;
    std::string start = !target->empty() ? *target : suggested;
#if defined(__ANDROID__)
    save = false; // saves stay in the app's files: "Change" imports an existing one (ImportPicked)
#endif
    if (save) {
        SDL_ShowSaveFileDialog(PickCallback, nullptr, MainWindow(), filters, nfilters, start.empty() ? nullptr : start.c_str());
    } else {
        std::string dir = start.empty() ? "" : fs::u8path(start).parent_path().string();
        SDL_ShowOpenFileDialog(PickCallback, nullptr, MainWindow(), filters, nfilters, dir.empty() ? nullptr : dir.c_str(),
                               false);
    }
}

// A Game Boy save was picked where a copy of the same game was linked that Stadion had changed, and which those changes
// never left (Android, before copies were kept the same as the picked file): which one does the player want?
void AskForOwnChanges(const std::string& before, const std::string& picked) {
    if (before.empty() || before == picked || Port::LinkedSaveOriginal(fs::u8path(picked)).empty() ||
        !Port::CopyHasOwnChanges(fs::u8path(before))) {
        return;
    }
    const std::vector<uint8_t> own = ReadFile(before), file = ReadFile(picked);
    const CartInfo a = InspectCart(gPickGbRom, before), b = InspectCart(gPickGbRom, picked);
    if (own == file || own.size() != file.size() || a.trainer.empty() || a.trainer != b.trainer || a.trainerId != b.trainerId) {
        return;
    }
    const std::string title = Tr("LINK_TITLE"), text = Tr("LINK_OWN_CHANGES"), useFile = Tr("LINK_USE_FILE"),
                      useCopy = Tr("LINK_USE_COPY");
    const SDL_MessageBoxButtonData buttons[] = { { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, useFile.c_str() },
                                                 { 0, 1, useCopy.c_str() } };
    SDL_MessageBoxData box{};
    box.flags = SDL_MESSAGEBOX_WARNING;
    box.window = MainWindow();
    box.title = title.c_str();
    box.message = text.c_str();
    box.numbuttons = 2;
    box.buttons = buttons;
    int selected = 0;
    if (SDL_ShowMessageBox(&box, &selected) && selected == 1) {
        std::string error; // the picked state goes to the new copy's .backups
        if (Port::WriteProtectedSave(fs::u8path(picked), own.data(), own.size(), error)) {
            Port::SyncLinkedSave(fs::u8path(picked));
        } else {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), TrMessage(error).c_str(), MainWindow());
        }
    }
}

// a dialog that finished since the last frame: store its file
bool ApplyPick() {
    std::lock_guard<std::mutex> g(gPickLock);
    if (!gPickExportSource.empty() && gPickDone) {
        if (!gPickError.empty())
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Tr("EXPORT_FAILED").c_str(), gPickError.c_str(), MainWindow());
        else if (!gPickResult.empty())
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, Tr("EXPORT_COMPLETE").c_str(), Tr("EXPORT_COMPLETE_TEXT").c_str(), MainWindow());
        gPickExportSource.clear();
        return false;
    }
    if (gPickTarget == nullptr || !gPickDone) {
        return false;
    }
    if (!gPickError.empty()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Tr("IMPORT_FILE_FAILED").c_str(), gPickError.c_str(), MainWindow());
    } else if (!gPickResult.empty()) {
        if (gPickStadiumSave) {
            std::string imported, error;
            if (Port::ImportStadiumSave(fs::u8path(gPickResult), fs::u8path(Ship::Context::GetAppDirectoryPath()),
                                       imported, error, gPickSaveKind)) {
                *gPickTarget = imported;
            } else {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Tr("IMPORT_SAVE_FAILED").c_str(), TrMessage(error).c_str(), MainWindow());
            }
        } else {
            if (gPickGbSave) AskForOwnChanges(*gPickTarget, gPickResult);
            if (gPickNoAccess) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, Tr("LINK_TITLE").c_str(), Tr("LINK_NO_ACCESS").c_str(), MainWindow());
            }
            *gPickTarget = gPickResult;
            gPickedFile = gPickTarget;
        }
    }
    gPickTarget = nullptr;
    return true;
}

// Android's app-files directory is restricted in system file browsers. Export through the
// Storage Access Framework rather than requiring broad storage permissions or a share provider.
#if defined(__ANDROID__)
void ExportPicked(void*, const char* const* files, int) {
    std::string source;
    { std::lock_guard<std::mutex> guard(gPickLock); source = gPickExportSource; }
    std::string result, error;
    if (files == nullptr) {
        error = Tr("EXPORT_PICKER_FAILED");
    } else if (files[0] != nullptr) {
        std::ifstream input(fs::u8path(source), std::ios::binary | std::ios::ate);
        const auto length = input ? input.tellg() : std::streampos(-1);
        std::vector<uint8_t> data;
        bool readable = length > 0 && length <= 1024 * 1024;
        if (readable) {
            data.resize(static_cast<size_t>(length)); input.seekg(0);
            readable = bool(input.read(reinterpret_cast<char*>(data.data()), data.size()));
        }
        SDL_IOStream* output = readable ? SDL_IOFromFile(files[0], "wb") : nullptr;
        bool ok = output != nullptr && SDL_WriteIO(output, data.data(), data.size()) == data.size();
        if (output != nullptr && !SDL_CloseIO(output)) ok = false;
        if (ok) result = files[0];
        else error = Tr("EXPORT_INCOMPLETE");
    }
    std::lock_guard<std::mutex> guard(gPickLock);
    gPickError = error; gPickResult = result; gPickDone = true;
}
#endif
void OfferExport(const std::string& path) {
#if defined(__ANDROID__)
    bool busy;
    {
        std::lock_guard<std::mutex> guard(gPickLock);
        busy = gPickTarget != nullptr || !gPickExportSource.empty();
        if (!busy) { gPickExportSource = path; gPickResult.clear(); gPickError.clear(); gPickDone = false; }
    }
    if (busy) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, Tr("EXPORT_LOCAL").c_str(), Tr("EXPORT_LOCAL_TEXT").c_str(), MainWindow());
        return;
    }
    const bool report = fs::u8path(path).extension() == ".txt";
    static std::string sName; // (SDL reads the filter while the dialog is open)
    static SDL_DialogFileFilter sFilter;
    sName = Tr(report ? "FILTER_REPORT" : "FILTER_N64_SAVE_FLA");
    sFilter = { sName.c_str(), report ? "txt" : "fla" };
    SDL_ShowSaveFileDialog(ExportPicked, nullptr, MainWindow(), &sFilter, 1, path.c_str());
#else
    (void)path;
#endif
}

// ---- save editor (debug option) --------------------------------------------------------------------------------------

std::string gEditorStatus;
Port::SaveEditor gSaveEditor; // the editor, drawn in place of the launcher's panels while it is open

// Opens the save editor on the Stadium save, with the Game Boy saves of the Transfer Paks that are on; gbSlot: the
// player card whose cartridge to show first (-1: the overview).
void OpenSaveEditor(const State& s, int gbSlot = -1) {
    std::error_code ec;
    if (SaveKind(s) == Port::StadiumSaveKind::Japanese) { // the editor knows the western save's records only
        gEditorStatus = Tr("EDITOR_NOT_JAPANESE");
        return;
    }
    if (s.Save().empty() || !fs::exists(fs::u8path(s.Save()), ec)) { // a new install: the game writes the save when it starts
        gEditorStatus = Tr("EDITOR_NO_SAVE");
        return;
    }
    std::vector<Port::SaveEditorGb> gbs;
    for (int i = 0; i < 4; i++) {
        const GbSlot& g = s.gb[i];
        const bool shown = (g.enabled && !g.rom.empty()) || i == gbSlot;
        if (shown) Port::SyncLinkedSave(fs::u8path(GbSave(g)));
        gbs.push_back({ "Player " + std::to_string(i + 1), shown ? GbSave(g) : "", g.rom });
    }
    std::string error;
    if (gSaveEditor.Open(s.Save(), gbs, gbSlot, &error)) {
        gEditorStatus.clear();
    } else {
        gEditorStatus = Tr("EDITOR_FAILED", { error });
        SDL_Log("save editor: %s", error.c_str());
    }
}

// ---- look: Launcher.swift's Theme and fonts --------------------------------------------------------------------------

ImU32 Hex(uint32_t rgb, float a = 1.0f) {
    return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, (int)(a * 255));
}
ImVec4 HexV(uint32_t rgb) {
    return ImGui::ColorConvertU32ToFloat4(Hex(rgb));
}
namespace Theme {
constexpr uint32_t window = 0x12161D, card = 0x1A1F27, cardBorder = 0x2A313C, text = 0xE6E9EE, dim = 0x8B95A3,
                   green = 0x2EA043, red = 0xE5484D, button = 0x2A313C, buttonHover = 0x353D4A;
constexpr uint32_t players[4] = { 0xF0B429, 0xE5484D, 0x3B82F6, 0x8E7FD3 };
} // namespace Theme

// ImGui's built-in font in the sizes the design uses; no external font files needed
struct Fonts {
    ImFont* body = nullptr;  // 13
    ImFont* small = nullptr; // 11
    ImFont* game = nullptr;  // 16
    ImFont* title = nullptr; // 20
    ImFont* play = nullptr;  // 32
} gFonts;
// ImGui 1.91 rasterizes its atlas once. Keep a small bank of native pixel
// sizes so a resized window can switch fonts without rebuilding GPU textures.
struct FontSet {
    float rasterScale;
    Fonts fonts;
};
std::vector<FontSet> gFontSets;
// CardFont's fonts, one per set, while the text language is drawn in the port's font throughout (Port::TextInPortFont)
std::vector<ImFont*> gPortFontSets;
size_t gFontSet = 0; // the one the launcher draws with

// The fonts for text beyond ImGui's built-in Latin-1 (the language prompt, language_prompt.h): hippodrome-utils'
// Unifont, then Pop for anything Unifont lacks (assets/font there, packed into pokestadium.o2r as fonts/). Only while
// the prompt can still be due, only port.csv's characters in the system's and the ROM's languages, and only into the
// body size the prompt uses: that keeps the atlas at its usual 2048x2048 (all languages in two sizes doubled it). The
// launcher's own language comes on top of that (AddLanguageGlyphs).
struct ExtraFont {
    std::vector<char> data;
};
ExtraFont gPopFont, gUnifont;
ImVector<ImWchar> gExtraRanges;

bool LoadExtraFont(ExtraFont& font, const char* path) {
    auto rm = ResourceGetResourceManager();
    if (rm == nullptr || rm->GetArchiveManager() == nullptr) {
        return false;
    }
    auto file = rm->GetArchiveManager()->LoadFile(path);
    if (!file || !file->Buffer || file->Buffer->empty()) {
        SDL_Log("[launcher] %s is not in pokestadium.o2r", path);
        return false;
    }
    font.data.assign(file->Buffer->begin(), file->Buffer->end());
    return true;
}

bool gJapaneseRom = false; // a Japanese ROM is chosen: the game font needs its text's characters too

// The game's text in the launcher's overlays (summary bars ...) in Pop rather than Unifont: gPort.TextFont, whose
// default is Pop beside the Japanese ROM's font (as text_lookup.cpp).
bool GameTextInPop(bool japaneseRom) {
    return CVarGetInteger("gPort.TextFont", japaneseRom ? 1 : 0) == 1;
}

void LoadFonts(const State& s) {
    ImGuiIO& io = ImGui::GetIO();
    bool extra = false;
    if (Port::LanguagePromptPossible() || Port::JapaneseTextPromptPossible()) {
        const bool pop = LoadExtraFont(gPopFont, "fonts/pop_subset.ttf");
        const bool uni = LoadExtraFont(gUnifont, "fonts/unifont_subset.otf");
        std::vector<std::string> langs = { Port::SystemLanguage(), Port::RomLanguage(s.rom) };
        if (!Port::LanguagePromptPossible()) {
            langs.clear();
        } else if (langs[1].empty()) { // no ROM chosen yet: any official one
            for (const char* code : hu_language_codes) {
                if (Port::IsOfficialLanguage(code)) langs.push_back(code);
            }
        }
        ImFontGlyphRangesBuilder builder;
        builder.AddText(Port::PortTextCharacters(langs).c_str());
        if (Port::JapaneseTextPromptPossible()) {
            builder.AddText(Port::PortTextCharacters({ Port::LauncherLanguage(), "jp" }, "JAPANESE_TEXT_").c_str());
        }
        builder.BuildRanges(&gExtraRanges);
        extra = (pop || uni) && !gExtraRanges.empty();
    }
    auto merge = [&](ExtraFont& font, float pixels) {
        if (font.data.empty()) return;
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.FontDataOwnedByAtlas = false; // (gPopFont / gUnifont keep the bytes)
        cfg.PixelSnapH = true;
        io.Fonts->AddFontFromMemoryTTF(font.data.data(), (int)font.data.size(), pixels, &cfg, gExtraRanges.Data);
    };
    auto add = [&](float size, float rasterScale, bool withExtra = false) {
        ImFontConfig cfg;
        cfg.SizePixels = size * rasterScale;
        ImFont* font = io.Fonts->AddFontDefault(&cfg);
        if (withExtra && extra) {
            // the built-in font's glyphs win (merged fonts only add what it lacks): Latin keeps its look
            merge(gUnifont, size * rasterScale);
            merge(gPopFont, size * rasterScale);
        }
        font->Scale = 1.0f / rasterScale;
        return font;
    };
    // The game size also draws the summary bars' cards and the trainer memory screen (Port::CardFont). The built-in
    // font draws Latin-1 except '-', which its 16 px raster leaves blank (a one-pixel stroke lost when rasterized:
    // the cards' unknown moves and Speed ranges lost their dashes). The game text's own font, Unifont or Pop
    // (gPort.TextFont 1, as text_lookup.cpp), draws '-' and every other character the built-in one lacks: ♀ / ♂ and
    // the port.csv text of the system's and the ROM's languages. (UpdateGameFonts adds the chosen text language's.)
    static const ImWchar kGameLatin[] = { 0x0020, 0x002C, 0x002E, 0x00FF, 0 };
    ExtraFont& gameFallback = GameTextInPop(gJapaneseRom || Port::RomLanguage(s.rom) == "jp") ? gPopFont : gUnifont;
    if (gameFallback.data.empty()) {
        LoadExtraFont(gameFallback, &gameFallback == &gPopFont ? "fonts/pop_subset.ttf" : "fonts/unifont_subset.otf");
    }
    static ImVector<ImWchar> gameRanges;
    if (gameRanges.empty()) {
        ImFontGlyphRangesBuilder builder;
        builder.AddChar(0x2D);
        builder.AddChar(0x2640);
        builder.AddChar(0x2642);
        builder.AddText(Port::PortTextCharacters({ Port::SystemLanguage(), Port::RomLanguage(s.rom) }).c_str());
        builder.BuildRanges(&gameRanges);
    }
    auto addGame = [&](float rasterScale) {
        ImFontConfig cfg;
        cfg.SizePixels = 16 * rasterScale;
        cfg.GlyphRanges = kGameLatin;
        ImFont* font = io.Fonts->AddFontDefault(&cfg);
        if (!gameFallback.data.empty()) {
            ImFontConfig merge;
            merge.MergeMode = true;
            merge.FontDataOwnedByAtlas = false;
            merge.PixelSnapH = true;
            io.Fonts->AddFontFromMemoryTTF(gameFallback.data.data(), (int)gameFallback.data.size(), 16 * rasterScale,
                                           &merge, gameRanges.Data);
        }
        font->Scale = 1.0f / rasterScale;
        return font;
    };
    for (float scale : {0.625f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f}) {
        gFontSets.push_back({scale, {add(13, scale, true), add(11, scale), addGame(scale),
                                    add(20, scale), add(32, scale)}});
    }
}

// ---- the launcher's language ----
// The characters a language needs beyond the built-in font are added for the font set in use only, when the launcher
// starts, and again when another language is picked or the window grows into another set: all of them in every set
// would need a font texture several times the usual size.

std::set<std::pair<std::string, size_t>> gLanguageGlyphs; // language and font set, added so far
std::optional<std::string> gNextLanguage;                 // picked on the language page; taken over between two frames

size_t NearestFontSet(float scale) {
    size_t best = 0;
    for (size_t i = 1; i < gFontSets.size(); i++) {
        if (std::abs(std::log(gFontSets[i].rasterScale / scale)) < std::abs(std::log(gFontSets[best].rasterScale / scale))) best = i;
    }
    return best;
}

bool HasLanguageGlyphs() {
    return gFontSets.empty() || (gLanguageGlyphs.count({ Port::LauncherLanguage(), gFontSet }) != 0 &&
                                 (!gJapaneseRom || gLanguageGlyphs.count({ "japanese-rom", 0 }) != 0));
}

// Adds the characters of `text` that `into` lacks, from Unifont and Pop (`popFirst`: Pop's where both have one)
void MergeGlyphs(ImFont* into, float pixels, const std::string& text, bool popFirst) {
    if (gPopFont.data.empty()) LoadExtraFont(gPopFont, "fonts/pop_subset.ttf");
    if (gUnifont.data.empty()) LoadExtraFont(gUnifont, "fonts/unifont_subset.otf");
    static std::list<ImVector<ImWchar>> sRanges; // (the atlas keeps pointers to them)
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    ImFontGlyphRangesBuilder builder;
    builder.AddText(text.c_str());
    sRanges.emplace_back();
    builder.BuildRanges(&sRanges.back());
    for (ExtraFont* font : { popFirst ? &gPopFont : &gUnifont, popFirst ? &gUnifont : &gPopFont }) {
        if (font->data.empty()) continue;
        ImFontConfig cfg;
        cfg.MergeMode = true; // (what the font already has stays as it is)
        cfg.DstFont = into;
        cfg.PixelSnapH = true;
        // the atlas would copy the file for every font; it is told to keep this one, and then that it is not its own
        cfg.FontDataOwnedByAtlas = true;
        atlas->AddFontFromMemoryTTF(font->data.data(), (int)font->data.size(), pixels, &cfg, sRanges.back().Data);
        atlas->Sources.back().FontDataOwnedByAtlas = false;
    }
}

// Not between NewFrame and Render: the atlas is locked then.
void AddLanguageGlyphs() {
    const std::string language = Port::LauncherLanguage();
    if (gFontSets.empty()) return;
    const bool newLanguage = gLanguageGlyphs.insert({ language, gFontSet }).second;
    const bool newRom = gJapaneseRom && gLanguageGlyphs.insert({ "japanese-rom", 0 }).second;
    if (!newLanguage && !newRom) return;
    if (newRom) { // in every set: the game picks one by the size it draws at (CardFont)
        const std::string text = Port::PortTextCharacters({ "jp", "kana" });
        for (const FontSet& set : gFontSets) {
            MergeGlyphs(set.fonts.game, 16 * set.rasterScale, text, GameTextInPop(true));
        }
    }
    if (!newLanguage) return;
    const FontSet& set = gFontSets[gFontSet];
    const std::string all = Port::LauncherTextCharacters(language);
    // Unifont's thin strokes go with the built-in font's; the smallest text reads better in the bolder Pop, and PLAY
    // looks better in it. (The game size keeps the font LoadFonts gave it for port.csv's characters.)
    MergeGlyphs(set.fonts.body, 13 * set.rasterScale, all, false);
    MergeGlyphs(set.fonts.small, 11 * set.rasterScale, all, true);
    MergeGlyphs(set.fonts.game, 16 * set.rasterScale, all, GameTextInPop(gJapaneseRom));
    std::string title = Tr("NO_STADIUM_ROM"); // and the loaded ROM's name
    for (int v = 0; v < PORT_ROM_VERSION_COUNT; v++) title += ReleaseLabel((PortRomVersion)v);
    MergeGlyphs(set.fonts.title, 20 * set.rasterScale, title, false);
    MergeGlyphs(set.fonts.play, 32 * set.rasterScale, Tr("PLAY"), true);
}

// Has the renderer take the font atlas again after AddLanguageGlyphs changed it (ImGui 1.91 uploads it only once)
void ReloadFontTexture() {
    switch (ActiveRenderer()) {
        case Fast::FAST3D_SDL_OPENGL:
            ImGui_ImplOpenGL3_DestroyFontsTexture(); // (NewFrame makes it again)
            break;
#ifdef _WIN32
        case Fast::FAST3D_DXGI_DX11:
            ImGui_ImplDX11_InvalidateDeviceObjects(); // (NewFrame makes them again)
            break;
#endif
#ifdef ENABLE_VULKAN
        case Fast::FAST3D_SDL_VULKAN:
            ImGui_ImplVulkan_CreateFontsTexture(); // (waits for the queue and replaces it)
            break;
#endif
#ifdef __APPLE__
        case Fast::FAST3D_SDL_METAL: {
            // the backend keeps its device to itself: the texture in use knows it
            id texture = (id)ImGui::GetIO().Fonts->TexID;
            using GetDevice = MTL::Device* (*)(id, SEL);
            ImGui_ImplMetal_CreateFontsTexture(((GetDevice)objc_msgSend)(texture, sel_registerName("device")));
            break;
        }
#endif
        default:
            break;
    }
}

// Between two frames: takes over a language picked on the language page and adds what the fonts lack for the language
// and the font set in use. True when the language changed.
bool UpdateLauncherLanguage() {
    const std::string before = Port::LauncherLanguage();
    if (gNextLanguage) {
        Port::SetLauncherLanguage(*gNextLanguage);
        gNextLanguage.reset();
    }
    if (!HasLanguageGlyphs()) {
        AddLanguageGlyphs();
        ReloadFontTexture();
    }
    return Port::LauncherLanguage() != before;
}


// the N64 and app pictures (tools/launcher/assets, packed into stadion.o2r); Game Boy cartridges are drawn by
// Cartridge() from the ROM
ImTextureID Picture(Fast::Fast3dGui* gui, const char* name) {
    if (gui == nullptr) {
        return nullptr;
    }
    std::string key = std::string("launcher_") + name;
    if (!gui->HasTextureByName(key)) {
        try {
            gui->LoadTextureFromRawImage(key, std::string("textures/launcher/") + name + ".png");
        } catch (...) {
            return nullptr;
        }
    }
    return gui->GetTextureByName(key);
}

// ---- controls: libultraship's ControlDeck mappings (gControllers.* in stadion.cfg.json) --------------------------

// one N64 input: a button, or a direction of the stick (button == 0)
struct Input {
    const char* name; // a letter, or launcher.csv's id (INPUT_...)
    CONTROLLERBUTTONS_T button;
    Ship::Direction dir;
    std::string Label() const {
        return strncmp(name, "INPUT_", 6) == 0 ? Tr(name) : name;
    }
};
const Input kInputs[] = {
    { "A", BTN_A, Ship::UP },           { "B", BTN_B, Ship::UP },
    { "Z", BTN_Z, Ship::UP },           { "LZ", BTN_LZ, Ship::UP }, // LZ: the port's extra button (LZ_BUTTON.md)
    { "INPUT_START", BTN_START, Ship::UP },   { "L", BTN_L, Ship::UP },
    { "R", BTN_R, Ship::UP },
    { "INPUT_DPAD_UP", BTN_DUP, Ship::UP },  { "INPUT_DPAD_DOWN", BTN_DDOWN, Ship::UP },
    { "INPUT_DPAD_LEFT", BTN_DLEFT, Ship::UP }, { "INPUT_DPAD_RIGHT", BTN_DRIGHT, Ship::UP },
    { "INPUT_C_UP", BTN_CUP, Ship::UP },      { "INPUT_C_DOWN", BTN_CDOWN, Ship::UP },
    { "INPUT_C_LEFT", BTN_CLEFT, Ship::UP },  { "INPUT_C_RIGHT", BTN_CRIGHT, Ship::UP },
    { "INPUT_STICK_UP", 0, Ship::UP },        { "INPUT_STICK_DOWN", 0, Ship::DOWN },
    { "INPUT_STICK_LEFT", 0, Ship::LEFT },    { "INPUT_STICK_RIGHT", 0, Ship::RIGHT },
};
constexpr int kInputCount = sizeof(kInputs) / sizeof(kInputs[0]);

struct Binding {
    std::string id, name;
    bool pad; // a controller binding (else keyboard or mouse)
};

std::shared_ptr<Ship::Controller> PortController(int port) {
    auto deck = ControllerGetControlDeck();
    return deck ? deck->GetControllerByPort((uint8_t)port) : nullptr;
}

// libultraship's names use Font Awesome arrows, which the launcher's font does not have
std::string InputName(std::string s) {
    const std::pair<const char*, std::string> words[] = {
        { ICON_FA_ARROW_UP, Tr("DIRECTION_UP") }, { ICON_FA_ARROW_DOWN, Tr("DIRECTION_DOWN") }, { ICON_FA_ARROW_LEFT, Tr("DIRECTION_LEFT") },
        { ICON_FA_ARROW_RIGHT, Tr("DIRECTION_RIGHT") }, { ICON_FA_BARS, Tr("INPUT_START") }, { ICON_FA_PLUS, "+" },
        { ICON_FA_MINUS, "-" }, { "Left Stick", "LS" }, { "Right Stick", "RS" },
    };
    for (const auto& [from, to] : words) {
        for (size_t at; (at = s.find(from)) != std::string::npos;) {
            s.replace(at, strlen(from), to);
        }
    }
    return s;
}

std::vector<Binding> Bindings(int port, const Input& in) {
    std::vector<Binding> list;
    auto c = PortController(port);
    if (c == nullptr) {
        return list;
    }
    auto add = [&](const std::string& id, const auto& m) {
        const bool pad = m->GetPhysicalDeviceType() == Ship::PhysicalDeviceType::SDLGamepad;
        std::string name = InputName(m->GetPhysicalInputName());
        if (pad) { // as the player's controller labels it ("Cross", "L1"; "D-Pad Up" and sticks stay)
            const size_t sp = name.find(' ');
            const std::string head = name.substr(0, sp), label = Port::PadInputLabel(port, head);
            if (label != head) name = label + (sp == std::string::npos ? "" : name.substr(sp));
        }
        list.push_back({ id, name, pad });
    };
    if (in.button != 0) {
        for (auto& [id, m] : c->GetButton(in.button)->GetAllButtonMappings()) add(id, m);
    } else {
        for (auto& [id, m] : c->GetLeftStick()->GetAllAxisDirectionMappingByDirection(in.dir)) add(id, m);
    }
    // keyboard first, then the controller; stable order (the mappings live in unordered maps)
    std::sort(list.begin(), list.end(),
              [](const Binding& a, const Binding& b) { return a.pad != b.pad ? b.pad : a.id < b.id; });
    return list;
}

void RemoveBinding(int port, const Input& in, const std::string& id) {
    auto c = PortController(port);
    if (c == nullptr) {
        return;
    }
    if (in.button != 0) {
        c->GetButton(in.button)->ClearButtonMapping(id);
    } else {
        c->GetLeftStick()->ClearAxisDirectionMapping(in.dir, id);
    }
    CVarSave();
}

// Binds the key or controller input held right now to `in` (replacing binding `replaceId`, when set) and returns true
// when one is held; with save false it only reports that, for waiting until the inputs are released. Keyboard keys
// come from the window's last key-down scancode, controller buttons and axes from libultraship's factories (they poll
// SDL).
bool CaptureBinding(int port, const Input& in, const std::string& replaceId,
                    const std::shared_ptr<Ship::Window>& window, bool save) {
    auto deck = ControllerGetControlDeck();
    auto c = PortController(port);
    auto cvars = CVarGetConsoleVariable();
    if (deck == nullptr || c == nullptr || cvars == nullptr) {
        return false;
    }
    int32_t scancode = window->GetLastScancode();
    if (scancode == Ship::KbScancode::LUS_KB_ESCAPE) {
        return true; // Esc cancels (the launcher window handles it)
    }
    auto key = (Ship::KbScancode)scancode;
    bool isKey = scancode > 0;
    if (in.button != 0) {
        std::shared_ptr<Ship::ControllerButtonMapping> m =
            isKey ? std::make_shared<Ship::KeyboardKeyToButtonMapping>(port, in.button, key, deck, window, cvars)
                  : Ship::ButtonMappingFactory::CreateButtonMappingFromSDLInput(port, in.button, cvars, deck);
        if (m == nullptr || !save) {
            return m != nullptr;
        }
        auto button = c->GetButton(in.button);
        if (!replaceId.empty() && replaceId != m->GetButtonMappingId()) {
            button->ClearButtonMapping(replaceId);
        }
        button->AddButtonMapping(m);
        m->SaveToConfig();
        button->SaveButtonMappingIdsToConfig();
    } else {
        std::shared_ptr<Ship::ControllerAxisDirectionMapping> m =
            isKey ? std::make_shared<Ship::KeyboardKeyToAxisDirectionMapping>(port, Ship::LEFT_STICK, in.dir, key,
                                                                              deck, window, cvars)
                  : Ship::AxisDirectionMappingFactory::CreateAxisDirectionMappingFromSDLInput(port, Ship::LEFT_STICK,
                                                                                              in.dir, cvars, deck);
        if (m == nullptr || !save) {
            return m != nullptr;
        }
        auto stick = c->GetLeftStick();
        if (!replaceId.empty() && replaceId != m->GetAxisDirectionMappingId()) {
            stick->ClearAxisDirectionMapping(in.dir, replaceId);
        }
        stick->AddAxisDirectionMapping(in.dir, m);
        m->SaveToConfig();
        stick->SaveAxisDirectionMappingIdsToConfig();
    }
    CVarSetInteger(("gControllers.Port" + std::to_string(port + 1) + ".HasConfig").c_str(), 1);
    CVarSave();
    return true;
}

// the defaults (Engine.cpp, the same as pokemonStadiumRecomp's): keyboard and controller for player 1, the controller
// only for the others
void ResetBindings(int port) {
    auto c = PortController(port);
    if (c == nullptr) {
        return;
    }
    c->ClearAllMappings();
    if (port == 0) {
        c->AddDefaultMappings(Ship::PhysicalDeviceType::Keyboard);
    }
    c->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
    CVarSave();
}

// ---- the launcher window ---------------------------------------------------------------------------------------------

constexpr float kDesktopW = 1060, kH = 556; // the design size (the simpler macOS Launcher.swift stays 960 wide)
constexpr float kHandheldW = 960;           // the handheld layout's design width
constexpr float kHandheldH = 540;   // the handheld layout's design height (16:9, the Thor's and most phones' shape)

bool Handheld() {
#if defined(__ANDROID__)
    return true;
#else
    static const bool on = getenv("PORT_LAUNCHER_HANDHELD") != nullptr;
    return on;
#endif
}

float DesignW() {
    return Handheld() ? kHandheldW : kDesktopW;
}

// The gamepads' navigation inputs (all connected pads; the left stick counts as the D-pad), plus the keyboard's.
struct NavInput {
    bool up = false, down = false, left = false, right = false, accept = false, back = false;
};

NavInput ReadNavInput() {
    NavInput in;
    int n = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) {
        for (int i = 0; i < n; i++) {
            SDL_Gamepad* g = SDL_GetGamepadFromID(ids[i]);
            if (g == nullptr) {
                g = SDL_OpenGamepad(ids[i]); // stays open (libultraship's deck opens them too)
            }
            if (g == nullptr) {
                continue;
            }
            const int x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
            in.up |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -20000;
            in.down |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 20000;
            in.left |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -20000;
            in.right |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 20000;
            in.accept |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_SOUTH) || SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_START);
            in.back |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_EAST);
        }
        SDL_free(ids);
    }
    in.up |= ImGui::IsKeyDown(ImGuiKey_UpArrow);
    in.down |= ImGui::IsKeyDown(ImGuiKey_DownArrow);
    in.left |= ImGui::IsKeyDown(ImGuiKey_LeftArrow);
    in.right |= ImGui::IsKeyDown(ImGuiKey_RightArrow);
    in.accept |= ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_Space);
    in.back |= ImGui::IsKeyDown(ImGuiKey_Escape) || ImGui::IsKeyDown(ImGuiKey_AppBack); // (Android's back button)
    return in;
}

class LauncherWindow : public Ship::GuiWindow {
  public:
    LauncherWindow(State* state, bool* play, bool* quit, bool* restart, Fast::Fast3dGui* gui, std::shared_ptr<Ship::Window> window)
        : GuiWindow("gLauncherWindowOpen", "stadion Launcher", ImVec2(DesignW(), kH)), mState(state), mPlay(play),
          mQuit(quit), mRestart(restart), mGui(gui), mWindow(std::move(window)) {
        // requested before, but the game started with another one: that renderer could not start here
        mRendererFailed = state->renderer != ActiveRenderer() ? state->renderer : 0;
    }

    void Draw() override {
        // The launcher does its own scaling (mScale, the font sets). libultraship doubles ImGui's sizes and fonts on
        // Android for its own menus (Gui.cpp: ScaleAllSizes(2), FontGlobalScale = 2); on top of mScale that drew every
        // label twice too large for its button. Undo it for the launcher's frame and put it back after.
        ImGuiIO& io = ImGui::GetIO();
        ImGuiStyle& style = ImGui::GetStyle();
        const float globalScale = io.FontGlobalScale;
        const ImGuiStyle savedStyle = style;
        if (globalScale != 1.0f) {
            style.ScaleAllSizes(1.0f / globalScale);
            io.FontGlobalScale = 1.0f;
        }
        DrawLauncher();
        if (globalScale != 1.0f) {
            io.FontGlobalScale = globalScale;
            style = savedStyle;
        }
    }

    void DrawLauncher() {
        Port::UpdatePadAssignment(); // (a controller connected or disconnected: each its own player)
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, HexV(Theme::window));
        ImGui::Begin("##launcher", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
        // above libultraship's game view window ("Main Game"), which would otherwise cover it (and take the mouse)
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        // the 1060x556 design (960x540 handheld), scaled to the window and centred
        const float designH = Handheld() ? kHandheldH : kH;
        mScale = std::min(vp->Size.x / DesignW(), vp->Size.y / designH);
        mOrigin = ImVec2(vp->Pos.x + (vp->Size.x - DesignW() * mScale) / 2, vp->Pos.y + (vp->Size.y - designH * mScale) / 2);
        mPixelDensity = 1.0f;
        if (SDL_Window* sdl = MainWindow()) {
            mPixelDensity = std::max(1.0f, SDL_GetWindowPixelDensity(sdl));
        }
        const float target = std::max(0.01f, mScale * mPixelDensity);
        if (!gFontSets.empty()) {
            gFontSet = NearestFontSet(target);
            gFonts = gFontSets[gFontSet].fonts;
        }
        if (gFonts.body) ImGui::PushFont(gFonts.body);
        ImGui::PushStyleColor(ImGuiCol_Text, HexV(Theme::text));
        ImGui::PushStyleColor(ImGuiCol_Button, HexV(Theme::button));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, HexV(Theme::buttonHover));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, HexV(Theme::cardBorder));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, HexV(Theme::button));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, HexV(Theme::buttonHover));
        ImGui::PushStyleColor(ImGuiCol_CheckMark, HexV(Theme::text));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5 * mScale);
        if (HasLanguageGlyphs()) DrawElement(); // (else after this frame: UpdateLauncherLanguage)
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(7);
        if (gFonts.body) ImGui::PopFont();
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }

  protected:
    void UpdateElement() override {
    }

    // the Recommended settings for this machine, worked out again when the game window's size or shape changes
    const Port::GraphicsPick& Recommended() {
        if (!mGpuKnown) {
            mGpu = Port::QueryGpuFacts();
            mGpuKnown = true;
        }
        mPick = Port::RecommendedGraphics();
        return mPick;
    }
    // A new configuration starts with the Recommended settings of this machine (Engine.cpp marks it): set them the
    // first time the launcher is up, when the renderer can say which graphics chip it has.
#if defined(__ANDROID__)
    // Once: saves picked before the launcher kept the access to the picked file are copies that nothing updates, and only
    // picking the file again can change that.
    void OldCopiesNotice() {
        if (CVarGetInteger("gLauncher.OldCopiesNotice", 0) != 0) return;
        CVarSetInteger("gLauncher.OldCopiesNotice", 1);
        CVarSave();
        const auto imported = fs::u8path(Ship::Context::GetPathRelativeToAppDirectory("imported"));
        for (const GbSlot& g : mState->gb) {
            const auto save = fs::u8path(g.save);
            std::error_code ec;
            if (!g.rom.empty() && !g.save.empty() && save.parent_path().parent_path() == imported && fs::exists(save, ec) &&
                Port::LinkedSaveOriginal(save).empty()) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, Tr("LINK_TITLE").c_str(),
                                         Tr("LINK_OLD_COPIES").c_str(), MainWindow());
                return;
            }
        }
    }
#endif

    void ApplyFirstRunGraphics() {
        if (CVarGetInteger("gPort.Graphics.TunePending", 0) == 0) return;
        CVarClear("gPort.Graphics.TunePending");
        const Port::GraphicsPick& pick = Recommended();
        SetResolution({ pick.resMode, pick.resValue });
        SetUpscale(Port::kUpscaleSmooth);
        SetMsaa(pick.msaa);
        mState->smooth = pick.smooth;
        mChanged = true;
        SPDLOG_INFO("Graphics for this computer: {}", Port::DescribePick(mGpu, pick));
        fprintf(stderr, "[graphics] for this computer: %s (graphics memory %.1f GB, system %.1f GB)\n",
                Port::DescribePick(mGpu, pick).c_str(), mGpu.memoryBytes / 1073741824.0, mGpu.systemRamBytes / 1073741824.0);
        CVarSave();
    }

    void DrawElement() override {
        State& s = *mState;
        if (mPromptStep != kPromptNone) {
            if (mPromptStep == kPromptJapanese) {
                JapaneseTextPromptPanel();
            } else if (mPromptStep == kPromptWrongStadium) {
                WrongStadiumPanel();
            } else {
                LanguagePromptPanel();
            }
            return;
        }
        mChanged = ApplyPick();
#if defined(__ANDROID__)
        OldCopiesNotice();
#endif
        TexturePackPicked();
        ApplyFirstRunGraphics();
        WrongStadiumPicked();
        // the language prompt opens as soon as a valid Stadium ROM is loaded (as in Diaulos), once per ROM path
        if (s.rom != mPromptCheckedRom) {
            mPromptCheckedRom = s.rom;
            gJapaneseRom = !s.rom.empty() && Port::RomLanguage(s.rom) == "jp"; // (its glyphs: UpdateLauncherLanguage)
            if (!s.rom.empty() && CheckRom(s.rom).empty() && Port::LanguagePromptDue(s.rom, &mPrompt)) {
                mPromptStep = kPromptAsk;
                mPromptFromPlay = false;
                mFocusReset = true;
            } else if (!s.rom.empty() && CheckRom(s.rom).empty() && Port::JapaneseTextPromptDue(s.rom)) {
                mPromptStep = kPromptJapanese;
                mPromptFromPlay = false;
                mFocusReset = true;
            }
        }
        if (Handheld()) {
            DrawHandheld();
            if (mChanged) {
                Store(s);
            }
            return;
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // header: title | subtitle, line
        Text(16, 10, "stadion", gFonts.title);
        Text(190, 11, "|", gFonts.title, Theme::cardBorder);
        Text(206, 14, Tr("SUBTITLE"), gFonts.body, Theme::dim);
        dl->AddRectFilled(P(0, 44), P(DesignW(), 45), Hex(Theme::cardBorder));
        Tools();
        LanguageButton();
        if (getenv("PORT_LAUNCHER_OPEN_GRAPHICS") != nullptr && !mGraphicsTestOpened) { // test hook (as OPEN_TOOLS)
            mGraphicsTestOpened = mGraphics = true;
        }
        if (getenv("PORT_LAUNCHER_OPEN_ENHANCEMENTS") != nullptr && !mGraphicsTestOpened) { // test hook (as OPEN_TOOLS)
            mGraphicsTestOpened = mEnhancements = true;
        }
        if (getenv("PORT_LAUNCHER_OPEN_ENHANCEMENTS2") != nullptr && !mGraphicsTestOpened) { // test hook (as OPEN_TOOLS)
            mGraphicsTestOpened = mEnhancements = true, mEnhancementsPage = 1;
        }
        if (getenv("PORT_LAUNCHER_OPEN_STATEXP") != nullptr && !mGraphicsTestOpened) { // test hook (as OPEN_TOOLS)
            mGraphicsTestOpened = mEnhancements = true, mEnhancementsPage = 2;
        }
        if (getenv("PORT_LAUNCHER_OPEN_RESTORED") != nullptr && !mGraphicsTestOpened) { // test hook (as OPEN_TOOLS)
            mGraphicsTestOpened = mEnhancements = true, mEnhancementsPage = 4;
        }
        if (getenv("PORT_LAUNCHER_OPEN_PROMPT") != nullptr && !mPromptTestOpened) { // test hook: the language prompt
            mPromptTestOpened = true;
            if (Port::LanguagePromptDue(s.rom, &mPrompt)) {
                mPromptStep = kPromptAsk;
            }
        }
        if (getenv("PORT_LAUNCHER_OPEN_SOUND") != nullptr && !mSoundTestOpened) { // test hook (as OPEN_TOOLS)
            mSoundTestOpened = mSound = true;
        }
        if (getenv("PORT_LAUNCHER_OPEN_CHEATS") != nullptr && !mCheatsTestOpened) { // test hook (as OPEN_TOOLS)
            mCheatsTestOpened = mCheats = true;
        }

        if (gSaveEditor.IsOpen()) {
            EditorPanel(16, 58, DesignW() - 32, kH - 58 - 16);
            if (mChanged) {
                Store(s);
            }
            return;
        }
        if (mLanguage) {
            LanguagePanel(16, 58, DesignW() - 32, 366);
        } else if (mTools) {
            ToolsPanel(16, 58, DesignW() - 32, 366);
        } else if (mControls) {
            ControlsPanel(16, 58, DesignW() - 32, 366);
        } else if (mEnhancements) {
            EnhancementsPanel(16, 58, DesignW() - 32, 366);
        } else if (mGraphics) {
            GraphicsPanel(16, 58, DesignW() - 32, 366);
        } else if (mSound) {
            SoundPanel(16, 58, DesignW() - 32, 366);
        } else if (mCheats) {
            CheatsPanel(16, 58, DesignW() - 32, 366);
        } else {
            for (int i = 0; i < 4; i++) {
                const float cardW = (DesignW() - 32 - 3 * 14) / 4;
                PlayerCard(i, 16 + i * (cardW + 14), 58, cardW, 366);
            }
        }
        ImGui::BeginDisabled(mCapture >= 0);
        BottomBar(0, 440, DesignW(), 116);
        ImGui::EndDisabled();
        if (mChanged) {
            Store(s);
        }
    }

  private:
    // ---- the first-boot language prompt (language_prompt.h) ----
    static constexpr int kPromptNone = 0, kPromptAsk = 1, kPromptAfter = 2, kPromptJapanese = 3, kPromptWrongStadium = 4;
    int mPromptStep = kPromptNone;
    bool mPromptTestOpened = false;
    Port::LanguagePrompt mPrompt;
    std::string mPromptChoice;
    std::string mPromptCheckedRom; // the ROM path the prompt was last checked for
    bool mPromptFromPlay = false;  // opened by PLAY: the game starts once it is answered

    // PLAY: the language prompt first if it is still due (it normally opened when the ROM was loaded), else start
    void RequestPlay(State& s) {
        if (!ReadyToPlay(s)) {
            return;
        }
        if (Port::LanguagePromptDue(s.rom, &mPrompt)) {
            mPromptStep = kPromptAsk;
            mPromptFromPlay = true;
            mFocusReset = true;
            return;
        }
        if (Port::JapaneseTextPromptDue(s.rom)) {
            mPromptStep = kPromptJapanese;
            mPromptFromPlay = true;
            mFocusReset = true;
            return;
        }
        *mPlay = true;
    }

    // ---- another Japanese Stadium game picked where ポケモンスタジアム２ goes: what it is, and which one is needed ----
    Port::OtherStadium mWrongStadium = Port::OtherStadium::None;
    std::string* mWrongStadiumTarget = nullptr; // the ROM it was picked for

    void WrongStadiumPicked() {
        std::string* target = std::exchange(gPickedFile, nullptr);
        if (target == nullptr || (target != &mState->rom && target != &mExtraPicks[(int)Port::ExtraRomKind::Japanese] &&
                                  target != &mExtraPicks[(int)Port::ExtraRomKind::OriginalOrJapanese])) {
            return;
        }
        mWrongStadium = OtherStadiumFile(*target);
        if (mWrongStadium != Port::OtherStadium::None) {
            mWrongStadiumTarget = target;
            mPromptStep = kPromptWrongStadium;
            mFocusReset = true;
        }
    }

    void WrongStadiumPanel() {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float designH = Handheld() ? kHandheldH : kH;
        const float x = 40, w = DesignW() - 80, top = 24;
        dl->AddRectFilled(P(x - 16, top), P(x + w + 16, designH - 24), Hex(Theme::card), 10 * mScale);
        dl->AddRect(P(x - 16, top), P(x + w + 16, designH - 24), Hex(Theme::cardBorder), 10 * mScale);
        const bool first = mWrongStadium == Port::OtherStadium::Japanese0;
        float y = top + 20;
        Text(x, y, Tr("WRONG_STADIUM_TITLE"), gFonts.game, Theme::text, w); // (the title font has only Latin)
        y += 36;
        y += Paragraph(x, y, w, Tr(first ? "WRONG_STADIUM_0" : "WRONG_STADIUM_2"), gFonts.body) + 10;
        y += Paragraph(x, y, w, Tr("WRONG_STADIUM_WHY"), gFonts.body) + 18;

        // the three games, by their Japanese and their western names
        const float jx = x + 14, wx = x + w * 0.36f, mx = x + w * 0.68f, rowH = 38;
        Text(jx, y, Tr("WRONG_STADIUM_IN_JAPAN"), gFonts.small, Theme::dim, wx - jx - 10);
        Text(wx, y, Tr("WRONG_STADIUM_ELSEWHERE"), gFonts.small, Theme::dim, mx - wx - 10);
        y += 20;
        const struct {
            const char *japanese, *western;
        } kGames[3] = { { "WRONG_STADIUM_NAME_0", "WRONG_STADIUM_UNRELEASED" },
                        { "WRONG_STADIUM_NAME_1", "WRONG_STADIUM_WEST_1" },
                        { "WRONG_STADIUM_NAME_2", "WRONG_STADIUM_WEST_2" } };
        for (int i = 0; i < 3; i++) {
            const bool needed = i == 1, picked = i == (first ? 0 : 2);
            const uint32_t color = needed ? Theme::green : picked ? Theme::red : Theme::cardBorder;
            dl->AddRect(P(x, y), P(x + w, y + rowH - 6), Hex(color), 6 * mScale);
            Text(jx, y + 9, Tr(kGames[i].japanese), gFonts.body, Theme::text, wx - jx - 10);
            Text(wx, y + 9, Tr(kGames[i].western), gFonts.body, i == 0 ? Theme::dim : Theme::text, mx - wx - 10);
            if (needed || picked) {
                Text(mx, y + 9, Tr(needed ? "WRONG_STADIUM_THIS_ONE" : "WRONG_STADIUM_YOURS"), gFonts.body, color,
                     x + w - mx - 10);
            }
            y += rowH;
        }
        y += 12;
        y += Paragraph(x, y, w, Tr("WRONG_STADIUM_NEEDED"), gFonts.body, Theme::green) + 8;
        if (mWrongStadiumTarget == &mState->rom) { // (an extra ROM is asked for by its release)
            Paragraph(x, y, w, Tr("WRONG_STADIUM_WESTERN"), gFonts.body);
        }

        const float bw = (w - 20) / 2, bh = 56, by = designH - 24 - 20 - bh;
        const bool done = Button(Tr("DONE"), x, by, bw, bh, gFonts.body);
        mDefaultFocus = (int)mNavItems.size();
        const bool change = Button(Tr("CHANGE_ROM"), x + bw + 20, by, bw, bh, gFonts.body);
        if (done || change) {
            mPromptStep = kPromptNone;
            mFocusReset = true;
            if (change) Pick(mWrongStadiumTarget, false, FileKind::Rom);
        }
    }

    // The Japanese ROM: its text with kanji in the port's font, or only in the kana of its own. In the launcher's
    // language and in Japanese.
    void JapaneseTextPromptPanel() {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float designH = Handheld() ? kHandheldH : kH;
        const float x = 40, w = DesignW() - 80, top = 24;
        dl->AddRectFilled(P(x - 16, top), P(x + w + 16, designH - 24), Hex(Theme::card), 10 * mScale);
        dl->AddRect(P(x - 16, top), P(x + w + 16, designH - 24), Hex(Theme::cardBorder), 10 * mScale);
        std::vector<std::string> langs = { Port::LauncherLanguage() };
        if (langs[0] != "jp") {
            langs.push_back("jp");
        }
        float y = top + 20;
        std::string kanji, kana;
        for (size_t i = 0; i < langs.size(); i++) {
            if (i != 0) {
                dl->AddRectFilled(P(x, y - 10), P(x + w, y - 9), Hex(Theme::cardBorder));
                kanji += "\n";
                kana += "\n";
            }
            y += Paragraph(x, y, w, Port::PortText("JAPANESE_TEXT_QUESTION", langs[i]), gFonts.body, Theme::green) + 8;
            y += Paragraph(x, y, w, Port::PortText("JAPANESE_TEXT_AFTER", langs[i]), gFonts.body) + 18;
            kanji += Port::PortText("JAPANESE_TEXT_KANJI", langs[i]);
            kana += Port::PortText("JAPANESE_TEXT_KANA", langs[i]);
        }
        const float bw = (w - 20) / 2, bh = 72, by = designH - 24 - 20 - bh;
        int answer = 0;
        mDefaultFocus = (int)mNavItems.size();
        if (Button((kanji + "##jp-kanji").c_str(), x, by, bw, bh, gFonts.body)) {
            answer = 2;
        }
        if (Button((kana + "##jp-kana").c_str(), x + bw + 20, by, bw, bh, gFonts.body)) {
            answer = 1;
        }
        if (answer != 0) {
            Port::JapaneseTextPromptAnswered(answer == 2);
            mPromptStep = kPromptNone;
            mFocusReset = true;
            if (mPromptFromPlay) {
                *mPlay = true;
            }
        }
    }

    // The prompt, in the system's language and then the ROM's (hippodrome-utils TRANSLATION.md): the question, then
    // "No, continue in <ROM language>" / "Yes, use the AI translation", then where to change it and an OK.
    void LanguagePromptPanel() {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float designH = Handheld() ? kHandheldH : kH;
        const float x = 40, w = DesignW() - 80, top = 24;
        dl->AddRectFilled(P(x - 16, top), P(x + w + 16, designH - 24), Hex(Theme::card), 10 * mScale);
        dl->AddRect(P(x - 16, top), P(x + w + 16, designH - 24), Hex(Theme::cardBorder), 10 * mScale);
        const std::string langs[2] = { mPrompt.locale, mPrompt.rom };
        float y = top + 20;
        if (mPromptStep == kPromptAsk) {
            const char* body = hu_language_prompt_text_id(mPrompt.kind);
            for (int i = 0; i < 2; i++) {
                const std::string& lang = langs[i];
                y += Paragraph(x, y, w, Port::PortText(body, lang, mPrompt.rom, mPrompt.locale), gFonts.body) + 8;
                y += Paragraph(x, y, w, Port::PortText("LANGUAGE_PROMPT_QUESTION", lang), gFonts.body, Theme::green) + 18;
                if (i == 0) {
                    dl->AddRectFilled(P(x, y - 10), P(x + w, y - 9), Hex(Theme::cardBorder));
                }
            }
            const float bw = (w - 20) / 2, bh = 72, by = designH - 24 - 20 - bh;
            const std::string no = Port::PortText("LANGUAGE_PROMPT_NO", langs[0], mPrompt.rom) + "\n" +
                                   Port::PortText("LANGUAGE_PROMPT_NO", langs[1], mPrompt.rom);
            const std::string yes = Port::PortText("LANGUAGE_PROMPT_YES", langs[0], "", mPrompt.locale) + "\n" +
                                    Port::PortText("LANGUAGE_PROMPT_YES", langs[1], "", mPrompt.locale);
            if (Button((no + "##lang-no").c_str(), x, by, bw, bh, gFonts.body)) {
                mPromptChoice.clear();
                mPromptStep = kPromptAfter;
                mFocusReset = true;
            }
            ImGui::PushStyleColor(ImGuiCol_Button, HexV(Theme::green));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(Hex(0x37B24D)));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(Hex(0x268A39)));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
            mDefaultFocus = (int)mNavItems.size();
            if (Button((yes + "##lang-yes").c_str(), x + bw + 20, by, bw, bh, gFonts.body)) {
                mPromptChoice = mPrompt.locale;
                mPromptStep = kPromptAfter;
                mFocusReset = true;
            }
            ImGui::PopStyleColor(4);
            return;
        }
        for (int i = 0; i < 2; i++) {
            y += Paragraph(x, y, w, Port::PortText("LANGUAGE_PROMPT_AFTER", langs[i]), gFonts.body) + 18;
        }
        const float bw = 260, bh = 56, by = designH - 24 - 20 - bh;
        const std::string ok = Port::PortText("LANGUAGE_PROMPT_OK", langs[0]) == Port::PortText("LANGUAGE_PROMPT_OK", langs[1])
                                   ? Port::PortText("LANGUAGE_PROMPT_OK", langs[0])
                                   : Port::PortText("LANGUAGE_PROMPT_OK", langs[0]) + " / " +
                                         Port::PortText("LANGUAGE_PROMPT_OK", langs[1]);
        mDefaultFocus = (int)mNavItems.size();
        if (Button((ok + "##lang-ok").c_str(), x + (w - bw) / 2, by, bw, bh, gFonts.body) ||
            ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            Port::LanguagePromptAnswered(mPromptChoice);
            mPromptStep = kPromptNone;
            mFocusReset = true;
            if (mPromptFromPlay) {
                *mPlay = true;
            }
        }
    }

    std::string mToolsStatus;
    bool mToolsTestOpened = false, mTools = false;
    void Tools() {
        const bool testOpen = getenv("PORT_LAUNCHER_OPEN_TOOLS") != nullptr && !mToolsTestOpened;
        ImGui::BeginDisabled(mCapture >= 0 || (gSaveEditor.IsOpen() && !Handheld()));
        const bool opened = Button(Tr("TOOLS"), DesignW() - 160, 8, 144, 30);
        ImGui::EndDisabled();
        if ((opened && mCapture < 0) || testOpen) {
            mToolsTestOpened = true;
            mTools = !mTools;
            mLanguage = false;
            mCheckFresh = false; // (the setup check runs again when the page opens)
            mToolsStatus.clear();
            if (Handheld()) GoToPage(mTools ? kPageTools : kPageHome);
        }
    }
    // ---- the launcher's language ----
    bool mLanguage = false, mLanguageTestOpened = false;
    // the header's button names the language in use, in that language
    void LanguageButton() {
        const bool testOpen = getenv("PORT_LAUNCHER_OPEN_LANGUAGE") != nullptr && !mLanguageTestOpened; // test hook (as OPEN_TOOLS)
        const std::string label = Tr("LANGUAGE_BUTTON", { Port::NativeLanguageName(Port::LauncherLanguage()) });
        ImGui::BeginDisabled(mCapture >= 0 || mSetup != nullptr || gSaveEditor.IsOpen());
        const bool opened = Button(label, DesignW() - 160 - 166, 8, 158, 30);
        ImGui::EndDisabled();
        if ((opened && mCapture < 0) || testOpen) {
            mLanguageTestOpened = true;
            mLanguage = !mLanguage;
            if (Handheld()) {
                mTools = false;
                GoToPage(mLanguage ? kPageLanguage : kPageHome);
            }
        }
    }
    // the system's language (launcher_language.h) or one of the eight, each by its own name
    void LanguagePanel(float x, float y, float w, float h) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        Heading(x, y, w, Tr("LANGUAGE_TITLE"), Tr("LANGUAGE_HINT"), 110, 108);
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mLanguage = false;
            if (Handheld()) GoToPage(kPageHome);
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));

        const std::string set = Port::LauncherLanguageSetting();
        const float bw = 300, bh = 38, gap = 12, lx = x + (w - 2 * bw - gap) / 2;
        float ry = y + 62;
        auto choice = [&](const std::string& code, const std::string& name, float bx, float width) {
            const bool on = set == code;
            if (on) mDefaultFocus = (int)mNavItems.size();
            if (ColorButton(name, bx, ry, width, bh, on ? 0x23406B : Theme::button, on ? 0x23406B : Theme::buttonHover)) {
                gNextLanguage = code;
                // (messages already written stay in the language they were written in)
                mToolsStatus.clear();
                mSetupResult.clear();
                gEditorStatus.clear();
            }
        };
        choice("", Tr("LANGUAGE_SYSTEM", { Port::NativeLanguageName(Port::LauncherSystemLanguage()) }), lx, 2 * bw + gap);
        ry += bh + gap + 8;
        int i = 0;
        for (const char* code : hu_language_codes) {
            choice(code, Port::NativeLanguageName(code), lx + (i % 2) * (bw + gap), bw);
            if (i++ % 2 == 1) ry += bh + 8;
        }
        ry += 10;
        ry += Hint(lx, ry, 2 * bw + gap, Tr("LANGUAGE_GAME_NOTE")) + 6;
        Hint(lx, ry, 2 * bw + gap, Tr("LANGUAGE_EDITOR_NOTE"));
    }
    // the save editor in the rectangle (design coordinates), with the launcher's scale, fonts and gamepad focus
    void EditorPanel(float x, float y, float w, float h) {
        Port::SaveEditorStyle style;
        style.scale = mScale;
        style.body = gFonts.body;
        style.small = gFonts.small;
        style.game = gFonts.game;
        style.title = gFonts.title;
        style.handheld = Handheld();
        style.nintendoCups = HasNintendoCups();
        style.glcCup = Port_Enh_GlcContinues() == PORT_GLC_CUP;
        style.navItem = [this] { return NavItem(); };
        style.setDefaultFocus = [this] { mDefaultFocus = (int)mNavItems.size(); };
        style.resetFocus = [this] { mFocusReset = true; };
        gSaveEditor.Draw(style, P(x, y), P(x + w, y + h));
    }
    // ---- Files & help: the setup check, the Stadium save, troubleshooting and where the files are ----
    Port::LauncherCheck mCheck;
    std::string mCheckRom; // CheckRom's answer when the check ran
    bool mCheckFresh = false;
    void RunCheck() {
        const auto directory = fs::u8path(Ship::Context::GetAppDirectoryPath());
        mCheck = Port::CheckLauncherFiles(directory, mState->Save(), PreflightSlots(*mState), SaveKind(*mState));
        mCheckRom = CheckRom(mState->rom);
        mCheckFresh = true;
    }
    // "3 min ago" for a file's last change, "" if it is not there
    static std::string Age(const fs::path& path) {
        std::error_code ec;
        const auto when = fs::last_write_time(path, ec);
        if (ec) return "";
        const auto secs = std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - when).count();
        if (secs < 60) return Tr("AGE_NOW");
        if (secs < 3600) return Tr("AGE_MINUTES", { std::to_string(secs / 60) });
        if (secs < 86400) return Tr("AGE_HOURS", { std::to_string(secs / 3600) });
        return Tr("AGE_DAYS", { std::to_string(secs / 86400) });
    }
    // a small grey section title with a line under it
    void Section(float x, float y, float w, const std::string& title) {
        Text(x, y, title, gFonts.small, Theme::dim);
        ImGui::GetWindowDrawList()->AddRectFilled(P(x, y + 18), P(x + w, y + 19), Hex(Theme::cardBorder));
    }
    // a status line: coloured dot and wrapped text; returns its height
    float StatusLine(float x, float y, float w, uint32_t color, const std::string& t) {
        ImGui::GetWindowDrawList()->AddCircleFilled(P(x + 5, y + 8), 4 * mScale, Hex(color));
        return std::max(18.0f, Paragraph(x + 16, y, w - 16, t, gFonts.small, Theme::text)) + 4;
    }

    void ToolsPanel(float x, float y, float w, float h) {
        State& s = *mState;
        const auto directory = fs::u8path(Ship::Context::GetAppDirectoryPath());
        const bool hh = Handheld();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        Heading(x, y, w, Tr("TOOLS_TITLE"), Tr("TOOLS_HINT"), 130, 108);
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mTools = false;
            if (hh) GoToPage(kPageHome);
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));
        if (!mCheckFresh || mChanged) RunCheck();

        const float colW = (w - 42) / 2, lx = x + 14, rx = x + 28 + colW;
        const float bh = hh ? 34 : 26; // (fingers)

        // left: setup check
        float ly = y + 56;
        Section(lx, ly, colW, Tr("TOOLS_SETUP"));
        ly += 26;
        if (mCheckRom.empty()) ly += StatusLine(lx, ly, colW, Theme::green, Tr("TOOLS_ROM_READY", { RomLabel() }));
        else ly += StatusLine(lx, ly, colW, Theme::red, Tr("TOOLS_ROM_PROBLEM", { s.rom.empty() ? Tr("TOOLS_ROM_NONE") : mCheckRom }));
        int shown = 0;
        for (const auto& e : mCheck.errors) if (shown++ < 3) ly += StatusLine(lx, ly, colW, Theme::red, TrMessage(e));
        for (const auto& wn : mCheck.warnings) if (shown++ < 3) ly += StatusLine(lx, ly, colW, 0xE0A030, TrMessage(wn));
        if (shown > 3) ly += StatusLine(lx, ly, colW, Theme::dim, Tr("TOOLS_MORE", { std::to_string(shown - 3) }));
        if (mCheck.errors.empty() && mCheck.warnings.empty()) {
            int paks = 0;
            for (const GbSlot& g : s.gb) paks += g.enabled && !g.rom.empty();
            ly += StatusLine(lx, ly, colW, Theme::green,
                             paks == 0   ? Tr("TOOLS_READY_NO_PAK")
                             : paks == 1 ? Tr("TOOLS_READY_ONE")
                                         : Tr("TOOLS_READY_MANY", { std::to_string(paks) }));
        }
        if (Button(Tr("TOOLS_CHECK_AGAIN"), lx, ly + 4, 120, bh)) {
            RunCheck();
            mToolsStatus = mCheckRom.empty() && mCheck.errors.empty() && mCheck.warnings.empty() ? Tr("TOOLS_CHECKED_READY") : Tr("TOOLS_CHECKED");
        }
        ly += bh + 18;

        // left: the Stadium save
        Section(lx, ly, colW, Tr("TOOLS_SAVE"));
        ly += 26;
        {
            const fs::path save = fs::u8path(s.Save());
            std::error_code ec;
            const auto size = fs::file_size(save, ec);
            const std::string line = ec ? Tr("TOOLS_SAVE_MISSING", { FileName(s.Save()) })
                                        : Tr("TOOLS_SAVE_CHANGED", { FileName(s.Save()), std::to_string(size / 1024), Age(save) });
            ly += Paragraph(lx, ly, colW, line, gFonts.body) + 4;
            int backups = 0;
            for (fs::directory_iterator it(fs::u8path(s.Save() + ".backups"), ec), end; !ec && it != end; it.increment(ec)) backups++;
            ly += 4 + Paragraph(lx, ly, colW, ec && backups == 0 ? Tr("TOOLS_SAVE_FIRST")
                                     : backups == 0 ? Tr("TOOLS_BACKUPS_NONE")
                                     : backups == 1 ? Tr("TOOLS_BACKUPS_ONE")
                                                    : Tr("TOOLS_BACKUPS_MANY", { std::to_string(backups) }),
                      gFonts.small, Theme::dim);
            ly += 6;
        }
        float bx = lx;
        if (Button(Tr("SAVE_EDITOR"), bx, ly, 110, bh)) {
            OpenSaveEditor(s);
            if (gSaveEditor.IsOpen()) {
                mTools = false;
                if (hh) {
                    GoToPage(kPageSaveEditor);
                    mFocusReset = true; // (this frame still draws the old page: its default would win)
                }
            } else {
                mToolsStatus = gEditorStatus;
            }
        }
        bx += 116;
        if (Button(Tr("TOOLS_EXPORT_SAVE"), bx, ly, 110, bh)) {
            std::string path, error;
            if (Port::ExportStadiumSave(fs::u8path(s.Save()), directory, path, error)) {
                mToolsStatus = hh ? Tr("TOOLS_EXPORTED_CHOOSE") : Tr("TOOLS_EXPORTED", { path });
                OfferExport(path);
            } else mToolsStatus = TrMessage(error);
        }
        bx += 116;
        if (!hh && Button(Tr("TOOLS_SHOW_FOLDER"), bx, ly, 120, bh)) OpenFolder(save_parent(s.Save()));
        if (hh && Button(Port::AnyCheatSet() ? Tr("CHEATS_ON") : Tr("CHEATS"), bx, ly, 120, bh)) { // (desktop: beside Save editor)
            mTools = false;
            GoToPage(kPageCheats);
            mFocusReset = true;
        }
        ly += bh + 8;

        // right: troubleshooting
        float ry = y + 56;
        Section(rx, ry, colW, Tr("TOOLS_TROUBLE"));
        ry += 26;
        auto action = [&](const std::string& label, float bw, const std::string& hint) {
            const bool clicked = Button(label, rx, ry, bw, bh);
            const float hw = colW - bw - 10, hintH = ParagraphHeight(hw, hint, gFonts.small);
            Paragraph(rx + bw + 10, ry + std::max(0.0f, std::floor((bh - 4 - hintH) / 2)), hw, hint, gFonts.small, Theme::dim);
            ry += std::max(bh, hintH) + 8;
            return clicked;
        };
        if (action(Tr("TOOLS_DIAGNOSTICS"), 170, Tr("TOOLS_DIAGNOSTICS_HINT"))) {
            std::string path, error;
            if (Port::ExportLauncherDiagnostics(directory, PORT_BUILD_VERSION, RendererName(s.renderer),
                                                RendererName(ActiveRenderer()), path, error)) {
                mToolsStatus = hh ? Tr("TOOLS_REPORT_CHOOSE") : Tr("TOOLS_REPORT", { path });
                OfferExport(path);
            } else mToolsStatus = TrMessage(error);
        }
        if (!hh) {
            if (s.autoPlay && action(Tr("TOOLS_AUTOPLAY_OFF"), 170, Tr("TOOLS_AUTOPLAY_HINT"))) {
                s.autoPlay = false;
                mChanged = true;
                mToolsStatus = Tr("TOOLS_AUTOPLAY_DONE");
            }
            if (Renderers().size() > 1 &&
                action(Tr("TOOLS_SAFE_RENDERER"), 170, Tr("TOOLS_SAFE_RENDERER_HINT"))) {
#ifdef __APPLE__
                s.renderer = Fast::FAST3D_SDL_METAL;
#else
                s.renderer = Fast::FAST3D_SDL_OPENGL;
#endif
                s.autoPlay = false; mChanged = true;
                mToolsStatus = Tr("TOOLS_SAFE_RENDERER_DONE", { RendererName(s.renderer) });
            }
        }
        ry += 6;

        // right: where things are
        Section(rx, ry, colW, Tr("TOOLS_WHERE"));
        ry += 26;
        if (hh) {
            ry += Paragraph(rx, ry, colW, Tr("TOOLS_WHERE_ANDROID"), gFonts.small) + 6;
            ry += Paragraph(rx, ry, colW, Tr("TOOLS_FOLDERS_ANDROID"), gFonts.small, Theme::dim) + 6;
        } else {
            ry += Paragraph(rx, ry, colW, Port::PathUtf8(directory), gFonts.small) + 6;
            ry += Paragraph(rx, ry, colW, Tr("TOOLS_FOLDERS"), gFonts.small, Theme::dim) + 6;
            if (Button(Tr("TOOLS_OPEN_FOLDER"), rx, ry, 110, bh)) OpenFolder(directory);
            Hint(rx + 120, ry + 2, colW - 120, Tr("TOOLS_COMMAND_LINE"), 34);
        }

        // the last action's result, along the bottom
        if (!mToolsStatus.empty()) {
            const float sy = y + h - 30;
            dl->AddRectFilled(P(x, sy - 6), P(x + w, sy - 5), Hex(Theme::cardBorder));
            std::string status = mToolsStatus;
            std::replace(status.begin(), status.end(), '\n', ' ');
            Paragraph(lx, sy, w - 28, status, gFonts.small, Theme::text, 26);
        }
    }
    static fs::path save_parent(const std::string& save) { return fs::u8path(save).parent_path(); }

    int mRendererFailed = 0; // the requested renderer, when the game started with another (it could not start)
    // design coordinates -> screen
    ImVec2 P(float x, float y) const {
        return ImVec2(std::round((mOrigin.x + x * mScale) * mPixelDensity) / mPixelDensity,
                      std::round((mOrigin.y + (y - mScrollOffset) * mScale) * mPixelDensity) / mPixelDensity);
    }

    // ---- scrolling: a panel's rows that outgrow it (as Diaulos' launcher) ----
    // BeginScroll(id, x, y, w, h) ... EndScroll(bottom) draws what lies between them moved up by the area's offset and
    // clipped to the area, in the same design coordinates as anywhere else. EndScroll takes the design y where the
    // content ends (unscrolled); when it reaches past the area, a scroll bar shows at its right edge (drag it, click its
    // track, or turn the mouse wheel over the area; the handheld focus scrolls its item into view, NavItem).
    struct ScrollArea {
        float offset = 0;  // design px scrolled
        float content = 0; // the content's height, last frame
        bool dragging = false;
        float grab = 0; // where the thumb was taken, from its top (design px)
    };
    static constexpr float kScrollBarW = 6, kScrollWheelStep = 48;
    std::map<std::string, ScrollArea> mScrollAreas;
    ScrollArea* mScroll = nullptr; // the area being drawn
    float mScrollX = 0, mScrollY = 0, mScrollW = 0, mScrollH = 0;
    float mScrollOffset = 0; // design px P() moves everything up by (the area's offset while it is drawn)

    void BeginScroll(const std::string& id, float x, float y, float w, float h) {
        ScrollArea& a = mScrollAreas[id];
        mScroll = &a;
        mScrollX = x, mScrollY = y, mScrollW = w, mScrollH = h;
        const float max = std::max(0.0f, a.content - h);
        if (ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + h)) && ImGui::IsWindowHovered() && !ImGui::IsAnyItemActive()) {
            a.offset -= ImGui::GetIO().MouseWheel * kScrollWheelStep;
        }
        a.offset = std::clamp(a.offset, 0.0f, max);
        ImGui::PushClipRect(P(x, y), P(x + w, y + h), true);
        mScrollOffset = a.offset;
    }

    void EndScroll(float bottom) {
        ScrollArea& a = *mScroll;
        mScrollOffset = 0;
        ImGui::PopClipRect();
        mScroll = nullptr;
        a.content = bottom - mScrollY;
        const float x = mScrollX + mScrollW - kScrollBarW - 4, y = mScrollY, h = mScrollH;
        if (a.content <= h + 0.5f) {
            a.offset = 0;
            return;
        }
        const float max = a.content - h;
        a.offset = std::min(a.offset, max);
        const float thumbH = std::max(24.0f, h * h / a.content);
        const float thumbY = y + (h - thumbH) * (a.offset / max);
        // the track takes the mouse: drag the thumb, or click the track to jump there
        ImGui::SetCursorScreenPos(P(x - 2, y));
        ImGui::PushID(&a);
        ImGui::InvisibleButton("##scroll", ImVec2((kScrollBarW + 4) * mScale, h * mScale));
        ImGui::PopID();
        const float mouseY = (ImGui::GetIO().MousePos.y - mOrigin.y) / mScale; // design y
        if (ImGui::IsItemActivated()) {
            a.dragging = true;
            a.grab = (mouseY >= thumbY && mouseY <= thumbY + thumbH) ? mouseY - thumbY : thumbH / 2;
        }
        if (!ImGui::IsItemActive()) a.dragging = false;
        if (a.dragging) {
            a.offset = std::clamp((mouseY - a.grab - y) / (h - thumbH) * max, 0.0f, max);
        }
        const bool lit = a.dragging || ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + kScrollBarW, y + h), Hex(Theme::window), kScrollBarW / 2 * mScale);
        const float ty = y + (h - thumbH) * (a.offset / max);
        dl->AddRectFilled(P(x, ty), P(x + kScrollBarW, ty + thumbH), Hex(lit ? Theme::dim : Theme::buttonHover),
                          kScrollBarW / 2 * mScale);
    }

    // (handheld) brings the focused item into the area being drawn, from next frame on
    void ScrollToItem(ImVec2 min, ImVec2 max) {
        if (mScroll == nullptr) return;
        const float top = (min.y - mOrigin.y) / mScale + mScrollOffset, bottom = (max.y - mOrigin.y) / mScale + mScrollOffset;
        const float pad = 8;
        if (top - pad < mScrollY + mScroll->offset) {
            mScroll->offset = top - pad - mScrollY;
        } else if (bottom + pad > mScrollY + mScrollH + mScroll->offset) {
            mScroll->offset = bottom + pad - mScrollY - mScrollH;
        }
        mScroll->offset = std::max(0.0f, mScroll->offset);
    }

    // ---- text ----
    // The launcher's text comes from translation/launcher.csv in eight languages, so nothing here may count on how long
    // the English is: labels shrink to the room they have, hints wrap, and rows grow with their hint.

    // a font's height in design units (nullptr: the current font)
    static float FontHeight(ImFont* font) {
        return font != nullptr ? font->FontSize * font->Scale : ImGui::GetFontSize();
    }
    float TextWidth(const std::string& t, ImFont* font = nullptr) const {
        ImFont* f = font != nullptr ? font : ImGui::GetFont();
        return f->CalcTextSizeA(FontHeight(font) * mScale, FLT_MAX, 0, t.c_str()).x / mScale;
    }
    // `t` cut to `w` design units, "..." at the end
    std::string Shortened(const std::string& t, float w, ImFont* font) const {
        if (TextWidth(t, font) <= w) return t;
        std::string cut = t;
        while (!cut.empty() && TextWidth(cut + "...", font) > w) {
            while (!cut.empty() && (cut.back() & 0xC0) == 0x80) cut.pop_back(); // (a whole UTF-8 character)
            if (!cut.empty()) cut.pop_back();
        }
        return cut + "...";
    }

    // one line (or several, split by \n) at (x, y); wider than maxW it is drawn smaller, down to 70%
    void Text(float x, float y, const std::string& t, ImFont* font = nullptr, uint32_t color = Theme::text, float maxW = 0) {
        ImFont* f = font != nullptr ? font : ImGui::GetFont();
        const float height = FontHeight(font) * mScale;
        float size = height;
        if (maxW > 0) {
            const float w = TextWidth(t, font);
            if (w > maxW) size *= std::max(0.7f, maxW / w);
        }
        const ImVec2 at = P(x, y);
        ImGui::GetWindowDrawList()->AddText(f, size, ImVec2(at.x, at.y + (height - size) / 2), Hex(color), t.c_str());
    }

    // Japanese has no spaces for ImGui to wrap at: breaks a line between any two characters where one is Japanese, but
    // never before a closing mark. Other text is returned as it is.
    static std::string WrapJapanese(ImFont* f, float size, float w, const std::string& t) {
        auto japanese = [](unsigned c) { return (c >= 0x3000 && c < 0xAC00) || (c >= 0xFF00 && c < 0xFFF0); };
        auto closing = [](unsigned c) {
            static const unsigned marks[] = { 0x3001, 0x3002, 0x300D, 0x300F, 0x30FC, 0xFF01, 0xFF09, 0xFF0C, 0xFF1A, 0xFF1F,
                                              0x3083, 0x3085, 0x3087, 0x3063, 0x30E3, 0x30E5, 0x30E7, 0x30C3, ')', ',', '.', ':' };
            return std::find(std::begin(marks), std::end(marks), c) != std::end(marks);
        };
        std::string out;
        float line = 0;
        size_t lineStart = 0, breakAt = 0; // in out; breakAt == lineStart: no place to break yet
        unsigned last = 0;
        bool any = false;
        for (const char* c = t.c_str(); *c != '\0';) {
            unsigned code = 0;
            const int n = ImTextCharFromUtf8(&code, c, nullptr);
            if (code == '\n') {
                out += '\n';
                line = 0;
                lineStart = breakAt = out.size();
            } else {
                any |= japanese(code);
                if (last == ' ' || ((japanese(last) || japanese(code)) && !closing(code) && last != 0x300C && last != 0xFF08 && last != '(')) {
                    breakAt = out.size();
                }
                const float cw = f->GetCharAdvance((ImWchar)code) * size / f->FontSize;
                if (line + cw > w && breakAt > lineStart) {
                    out.insert(breakAt, "\n");
                    lineStart = ++breakAt;
                    line = f->CalcTextSizeA(size, FLT_MAX, 0, out.c_str() + lineStart).x;
                }
                line += cw;
                out.append(c, n);
            }
            last = code;
            c += n;
        }
        return any ? out : t;
    }

    // a paragraph wrapped to `w` design units at (x, y); returns its height in design units. With maxH, one that is
    // taller is drawn smaller until it fits (down to 75%).
    float Paragraph(float x, float y, float w, const std::string& t, ImFont* font, uint32_t color = Theme::text, float maxH = 0) {
        return LayOutParagraph(x, y, w, t, font, color, maxH, true);
    }
    float ParagraphHeight(float w, const std::string& t, ImFont* font) {
        return LayOutParagraph(0, 0, w, t, font, 0, 0, false);
    }
    float LayOutParagraph(float x, float y, float w, const std::string& t, ImFont* font, uint32_t color, float maxH, bool draw) {
        ImFont* f = font != nullptr ? font : ImGui::GetFont();
        for (float factor = 1.0f;; factor -= 0.05f) {
            const float size = FontHeight(font) * mScale * factor;
            const std::string lines = WrapJapanese(f, size, w * mScale, t);
            const float height = f->CalcTextSizeA(size, FLT_MAX, w * mScale, lines.c_str()).y / mScale;
            if (maxH > 0 && height > maxH + 0.5f && factor > 0.76f) continue;
            if (draw) ImGui::GetWindowDrawList()->AddText(f, size, P(x, y), Hex(color), lines.c_str(), nullptr, w * mScale);
            return height;
        }
    }
    // a small grey explanation
    float Hint(float x, float y, float w, const std::string& t, float maxH = 0) {
        return Paragraph(x, y, w, t, gFonts.small, Theme::dim, maxH);
    }
    // a panel's heading: its title, then the hint at hintX or after a longer title; right: what its buttons take
    void Heading(float x, float y, float w, const std::string& title, const std::string& hint, float hintX, float right) {
        Text(x + 14, y + 14, title, gFonts.body, Theme::text);
        const float at = std::max(hintX, 14 + TextWidth(title, gFonts.body) + 14);
        Text(x + at, y + 15, hint, gFonts.small, Theme::dim, w - right - at - 10);
    }
    // the last item's tooltip
    void Tip(const std::string& t) {
        if (!ImGui::IsItemHovered() || !ImGui::BeginTooltip()) return;
        const float w = std::min(760.0f, ImGui::GetMainViewport()->Size.x - 40);
        const std::string lines = WrapJapanese(ImGui::GetFont(), ImGui::GetFontSize(), w, t);
        ImGui::PushTextWrapPos(w);
        ImGui::TextUnformatted(lines.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    // a button at design coordinates; true when clicked. A label too wide for it is drawn smaller.
    bool Button(const std::string& label, float x, float y, float w, float h, ImFont* font = nullptr) {
        ImGui::SetCursorScreenPos(P(x, y));
        if (font != nullptr) ImGui::PushFont(font);
        ImGui::SetWindowFontScale(mScale);
        const float room = w * mScale - 2 * ImGui::GetStyle().FramePadding.x;
        const float wide = ImGui::CalcTextSize(label.c_str(), nullptr, true).x;
        const float tall = ImGui::CalcTextSize(label.c_str(), nullptr, true).y, high = (h - 4) * mScale;
        const bool lines = label.find('\n') != std::string::npos; // (a label on two lines, launcher.csv's "\n")
        const float fit = std::min(wide > room ? room / wide : 1.0f, lines && tall > high ? high / tall : 1.0f);
        if (fit < 1.0f) ImGui::SetWindowFontScale(mScale * std::max(0.6f, fit));
        // (the place, not only the label, names the button: two labels may be the same word in some language)
        ImGui::PushID((int)x);
        ImGui::PushID((int)y);
        bool clicked = ImGui::Button(lines ? "##lines" : label.c_str(), ImVec2(w * mScale, h * mScale));
        if (lines) { // ImGui would align the lines to the left of the longest one
            const float height = ImGui::CalcTextSize(label.c_str(), nullptr, true).y;
            float ty = P(x, y).y + (h * mScale - height) / 2;
            std::istringstream in(label.substr(0, label.find("##"))); // (what follows is ImGui's id)
            for (std::string line; std::getline(in, line);) {
                const ImVec2 size = ImGui::CalcTextSize(line.c_str());
                ImGui::GetWindowDrawList()->AddText(ImVec2(P(x, y).x + (w * mScale - size.x) / 2, ty),
                                                    ImGui::GetColorU32(ImGuiCol_Text), line.c_str());
                ty += size.y;
            }
        }
        ImGui::PopID();
        ImGui::PopID();
        ImGui::SetWindowFontScale(1.0f);
        if (font != nullptr) ImGui::PopFont();
        return NavItem() || clicked;
    }

    // a check box; maxW: the room for the box and its label
    static constexpr float kCheckLabelX = 21; // where the label starts, from the box's left edge
    bool Check(const std::string& label, bool* v, float x, float y, float maxW = 0) {
        ImGui::SetCursorScreenPos(P(x, y));
        if (gFonts.body != nullptr) ImGui::PushFont(gFonts.body);
        ImGui::SetWindowFontScale(mScale);
        if (maxW > 0) {
            const float wide = ImGui::CalcTextSize(label.c_str(), nullptr, true).x, room = (maxW - kCheckLabelX) * mScale;
            if (wide > room) ImGui::SetWindowFontScale(mScale * std::max(0.7f, room / wide));
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2 * mScale, 2 * mScale));
        bool changed = ImGui::Checkbox(label.c_str(), v);
        if (NavItem()) {
            *v = !*v;
            changed = true;
        }
        ImGui::PopStyleVar();
        ImGui::SetWindowFontScale(1.0f);
        if (gFonts.body != nullptr) ImGui::PopFont();
        mChanged |= changed;
        return changed;
    }
    static std::vector<std::string> OnOff() {
        return { Tr("ON"), Tr("OFF") };
    }

    void Image(const char* name, float x, float y, float w, float h, float alpha = 1.0f) {
        ImTextureID tex = Picture(mGui, name);
        if (tex == nullptr) {
            return;
        }
        // keep the picture's aspect ratio inside the box
        ImVec2 size = mGui->GetTextureSize(std::string("launcher_") + name);
        float sc = std::min(w / std::max(1.0f, size.x), h / std::max(1.0f, size.y));
        float iw = size.x * sc, ih = size.y * sc;
        ImGui::GetWindowDrawList()->AddImage(tex, P(x + (w - iw) / 2, y + (h - ih) / 2), P(x + (w + iw) / 2, y + (h + ih) / 2),
                                             ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, (int)(alpha * 255)));
    }

    // a Game Boy Game Pak drawn in code: the shell in the game's colour, and on the label the title Pokémon that
    // gb_cart_art.cpp rebuilt from the ROM (no picture files: nothing of the games is bundled)
    void Cartridge(const std::string& kind, const Port::GbCartArt* art, float x, float y, float w, float h, float alpha) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const uint32_t shell = kind == "red" ? 0xC4323A : kind == "blue" ? 0x3456C0 : kind == "green" ? 0x3A9446
                               : kind == "yellow" ? 0xEDC232 : 0x7B8089;
        auto shade = [](uint32_t c, float f) {
            auto ch = [&](int s) { return (uint32_t)std::min(255.0f, ((c >> s) & 0xFF) * f) << s; };
            return ch(16) | ch(8) | ch(0);
        };
        const uint32_t dark = shade(shell, 0.72f), light = shade(shell, 1.18f);
        // shell, with the Game Pak's cut top-right corner
        const float cut = 12, r = 6;
        dl->PathLineTo(P(x + r, y));
        dl->PathLineTo(P(x + w - cut, y));
        dl->PathLineTo(P(x + w, y + cut));
        dl->PathArcTo(P(x + w - r, y + h - r), r * mScale, 0.0f, IM_PI * 0.5f);
        dl->PathArcTo(P(x + r, y + h - r), r * mScale, IM_PI * 0.5f, IM_PI);
        dl->PathArcTo(P(x + r, y + r), r * mScale, IM_PI, IM_PI * 1.5f);
        dl->PathFillConvex(Hex(shell, alpha));
        dl->PathLineTo(P(x + r, y));
        dl->PathLineTo(P(x + w - cut, y));
        dl->PathLineTo(P(x + w, y + cut));
        dl->PathArcTo(P(x + w - r, y + h - r), r * mScale, 0.0f, IM_PI * 0.5f);
        dl->PathArcTo(P(x + r, y + h - r), r * mScale, IM_PI * 0.5f, IM_PI);
        dl->PathArcTo(P(x + r, y + r), r * mScale, IM_PI, IM_PI * 1.5f);
        dl->PathStroke(Hex(dark, alpha), ImDrawFlags_Closed, 1.5f * mScale);
        // grip: the recessed bar along the top and ridges down both sides
        dl->AddRectFilled(P(x + 16, y + 7), P(x + w - 22, y + 19), Hex(dark, alpha), 6 * mScale);
        dl->AddRectFilled(P(x + 17, y + 8), P(x + w - 23, y + 12), Hex(light, alpha * 0.35f), 4 * mScale);
        for (int i = 0; i < 5; i++) {
            const float ry = y + 9 + i * 4.0f;
            dl->AddLine(P(x + 4, ry), P(x + 11, ry), Hex(dark, alpha), 1.5f * mScale);
            dl->AddLine(P(x + w - 9, ry + 6), P(x + w - 3, ry + 6), Hex(dark, alpha), 1.5f * mScale);
        }
        // label recess, then the label: SGB colour 0 (white) behind the Pokémon, as on the title screen
        const float lx = x + 10, ly = y + 25, lw = w - 20, lh = h - 46;
        dl->AddRectFilled(P(lx - 2, ly - 2), P(lx + lw + 2, ly + lh + 2), Hex(dark, alpha), 4 * mScale);
        const bool hasArt = art != nullptr && art->width > 0;
        dl->AddRectFilled(P(lx, ly), P(lx + lw, ly + lh), Hex(hasArt ? art->rgb[0] : shade(shell, 0.88f), alpha),
                          3 * mScale);
        if (hasArt) {
            // as large as fits; every edge snapped to the device pixel grid so the pixels stay sharp (whole device
            // pixels per GB pixel when the window is large enough, else a nearest-neighbour look)
            const float dens = mScale * mPixelDensity;
            float n = std::min((lw - 6) / art->width, (lh - 6) / art->height) * dens; // device pixels per GB pixel
            if (n >= 2) n = std::floor(n);
            const float px = n / mPixelDensity; // one GB pixel in ImGui screen units
            const ImVec2 o = P(lx + (lw - art->width * n / dens) / 2, ly + (lh - art->height * n / dens) / 2);
            auto snap = [&](float v) { return std::round(v * mPixelDensity) / mPixelDensity; };
            for (int yy = 0; yy < art->height; yy++) {
                const uint8_t* row = &art->shade[(size_t)yy * art->width];
                for (int xx = 0; xx < art->width;) {
                    const uint8_t c = row[xx];
                    int run = 1;
                    while (xx + run < art->width && row[xx + run] == c) run++;
                    if (c != 0) {
                        dl->AddRectFilled(ImVec2(snap(o.x + xx * px), snap(o.y + yy * px)),
                                          ImVec2(snap(o.x + (xx + run) * px), snap(o.y + (yy + 1) * px)),
                                          Hex(art->rgb[c], alpha));
                    }
                    xx += run;
                }
            }
        }
        // the arrow pressed into the bottom of the shell
        const float ax = x + w / 2, ay = y + h - 17;
        dl->AddTriangleFilled(P(ax - 8, ay), P(ax + 8, ay), P(ax, ay + 8), Hex(dark, alpha));
    }

    void PlayerCard(int i, float x, float y, float w, float h) {
        State& s = *mState;
        GbSlot& g = s.gb[i];
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImGui::PushID(i);
        uint32_t accent = Theme::players[i];
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        dl->AddRectFilled(P(x, y), P(x + w, y + 3), Hex(accent), 8 * mScale, ImDrawFlags_RoundCornersTop);

        Text(x + 12, y + 14, Tr("PLAYER_N_TITLE", { std::to_string(i + 1) }), gFonts.body, accent, w - 90);
        bool wasOn = g.enabled;
        const float onW = kCheckLabelX + TextWidth(Tr("ON"), gFonts.body);
        Check(Tr("ON"), &g.enabled, x + w - std::max(56.0f, onW + 14), y + 11);
        if (g.enabled && !wasOn && g.rom.empty()) {
            Pick(&g.rom, false, FileKind::GbRom); // switching a slot on without a cartridge asks for one
        }

        CartInfo info = InspectCart(g.rom, GbSave(g));
        Cartridge(g.rom.empty() ? "" : info.kind, g.rom.empty() ? nullptr : &CartArt(g.rom), x + (w - 128) / 2, y + 40,
                  128, 134, g.enabled || g.rom.empty() ? 1.0f : 0.45f);

        if (g.rom.empty()) {
            if (Button(Tr("LOAD_ROM"), x + w / 2 - 45, y + 182, 90, 26)) {
                Pick(&g.rom, false, FileKind::GbRom);
                g.enabled = true;
            }
        } else {
            if (Button(Tr("CHANGE_ROM"), x + w / 2 - 70, y + 182, 100, 26)) {
                Pick(&g.rom, false, FileKind::GbRom);
            }
            if (Button("x", x + w / 2 + 36, y + 182, 34, 26)) {
                g = GbSlot();
                mChanged = true;
            }
        }

        if (!g.rom.empty()) {
            ImDrawList* d = ImGui::GetWindowDrawList();
            d->AddCircleFilled(P(x + 17, y + 225), 4 * mScale, Hex(g.enabled ? Theme::green : Theme::dim));
            Text(x + 26, y + 214, info.label, gFonts.game, Theme::text, w - 36);
        } else {
            Text(x + 12, y + 214, Tr("NO_CARTRIDGE"), gFonts.game, Theme::dim, w - 24);
        }
        const float value = std::max(72.0f, 12 + 10 + std::max(TextWidth(Tr("TRAINER"), gFonts.body), TextWidth(Tr("TRAINER_ID"), gFonts.body)));
        Text(x + 12, y + 246, Tr("TRAINER"), gFonts.body, Theme::dim);
        Text(x + value, y + 246, info.trainer.empty() ? "-" : info.trainer, gFonts.body);
        Text(x + 12, y + 266, Tr("TRAINER_ID"), gFonts.body, Theme::dim);
        Text(x + value, y + 266, info.trainerId.empty() ? "-" : info.trainerId, gFonts.body);

        Text(x + 12, y + 300, Tr("SAVE"), gFonts.body, Theme::dim);
        std::string save = GbSave(g);
        const float saveX = std::max(52.0f, 12 + 10 + TextWidth(Tr("SAVE"), gFonts.body));
        Text(x + saveX, y + 300, Shortened(FileName(save), w - 80 - saveX, gFonts.small), gFonts.small);
        if (Button(Tr("CHANGE"), x + w - 76, y + 294, 66, 26)) {
            if (g.save.empty()) g.save = save;
            gPickGbRom = g.rom;
            Pick(&g.save, false, FileKind::GbSave, save);
        }

        const bool edit = s.debug && !save.empty();
        Text(x + 12, y + h - 26, Tr("PAK_CONTROLLER", { std::to_string(i + 1) }), gFonts.small, Theme::dim,
             edit ? w - 90 - 16 : w - 24);
        if (edit && Button(Tr("EDIT_SAVE"), x + w - 90, y + h - 33, 80, 26)) {
            OpenSaveEditor(s, i);
        }
        ImGui::PopID();
    }

    // a button in the given colour
    bool ColorButton(const std::string& label, float x, float y, float w, float h, uint32_t color, uint32_t hover) {
        ImGui::PushStyleColor(ImGuiCol_Button, HexV(color));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, HexV(hover));
        bool clicked = Button(label, x, y, w, h);
        ImGui::PopStyleColor(2);
        return clicked;
    }

    // Controls: the bindings of one player's N64 inputs (keyboard grey, controller blue); click a binding to change
    // it, right-click to remove it, + adds one. Shown in place of the player cards.
    void ControlsPanel(float x, float y, float w, float h) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        if (mCapture >= 0) {
            UpdateCapture();
        }
        if (mSetup != nullptr) {
            UpdateSetup();
        }
        const auto pads = Port::ConnectedPads();
        const Port::PadInfo* mine = nullptr;
        for (const auto& pd : pads) {
            if (pd.port == mPort) mine = &pd;
        }
        ImGui::BeginDisabled(mCapture >= 0 || mSetup != nullptr);

        Text(x + 14, y + 14, Tr("CONTROLS_TITLE"), gFonts.body, Theme::players[mPort], 90);
        for (int i = 0; i < 4; i++) {
            ImGui::PushID(i);
            bool on = i == mPort;
            if (ColorButton(Tr("PLAYER_N", { std::to_string(i + 1) }), x + 110 + i * 84, y + 9, 78, 26,
                            on ? Theme::cardBorder : Theme::card, Theme::buttonHover)) {
                mPort = i;
            }
            if (on) {
                dl->AddRectFilled(P(x + 110 + i * 84, y + 35), P(x + 188 + i * 84, y + 37), Hex(Theme::players[i]));
            }
            // a dot on the tab when the player has a controller; bright while it is pressed
            if (Port::PadPortBits() & (1 << i)) {
                dl->AddCircleFilled(P(x + 181 + i * 84, y + 15), 3 * mScale,
                                    Hex(Port::PadActive(i) ? 0x7CFC9A : Theme::green, Port::PadActive(i) ? 1.0f : 0.6f));
            }
            ImGui::PopID();
        }
        // the player's controller (pad_assign.h: each connected controller gets a player, in the order they were
        // connected); Change gives the player the next one. A player with a controller is plugged in for the game
        // (Port_ControllerBits); without one, players 2-4 can still be plugged in by hand.
        {
            const float hx = x + 458, hw = (x + w - 252) - hx;
            if (mine != nullptr) {
                dl->AddCircleFilled(P(hx + 5, y + 22), 4 * mScale, Hex(Port::PadActive(mPort) ? 0x7CFC9A : Theme::green));
                Text(hx + 14, y + 8, Shortened(mine->name, 130, gFonts.small), gFonts.small, Theme::text);
                Text(hx + 14, y + 23, Port::PadActive(mPort) ? Tr("CONTROLS_INPUT_ACTIVE") : Tr("CONTROLS_INPUT_TEST"),
                     gFonts.small, Theme::dim, hw - 14 - 64);
            } else if (mPort == 0) {
                Text(hx, y + 8, Tr("CONTROLS_KEYBOARD"), gFonts.small, Theme::text, hw - 132);
                Text(hx, y + 23, Tr("CONTROLS_NO_PAD"), gFonts.small, Theme::dim, pads.empty() ? hw - 6 : hw - 132);
            } else {
                std::string key = "gPort.Controller" + std::to_string(mPort + 1) + ".PluggedIn";
                bool plugged = CVarGetInteger(key.c_str(), 0) != 0;
                if (Check(Tr("CONTROLS_PLUGGED"), &plugged, hx, y + 11, pads.empty() ? hw - 6 : hw - 132)) {
                    CVarSetInteger(key.c_str(), plugged ? 1 : 0);
                    CVarSave();
                }
                Tip(Tr("CONTROLS_PLUGGED_TIP", { std::to_string(mPort + 1) }));
            }
            // the next connected controller in connection order (another player's gives up its place)
            if (!pads.empty() && !(pads.size() == 1 && mine != nullptr)) {
                std::vector<Port::PadInfo> byId = pads;
                std::sort(byId.begin(), byId.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
                size_t next = 0;
                if (mine != nullptr) {
                    for (size_t k = 0; k < byId.size(); k++) {
                        if (byId[k].id == mine->id) next = (k + 1) % byId.size();
                    }
                }
                const float bw = mine != nullptr ? 58 : 126;
                if (Button(Tr(mine != nullptr ? "CHANGE" : "CONTROLS_USE_PAD"), hx + hw - bw, y + 9, bw, 26, gFonts.small)) {
                    Port::SetPadPort(byId[next].id, mPort);
                }
                Tip(Tr("CONTROLS_GIVE_PAD_TIP", { std::to_string(mPort + 1), byId[next].name }));
            }
        }
        if (Button(Tr("CONTROLS_RESET"), x + w - 246, y + 9, 130, 26)) {
            ResetBindings(mPort);
        }
        Tip(Tr(mPort == 0 ? "CONTROLS_RESET_TIP_1" : "CONTROLS_RESET_TIP_N"));
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mControls = false;
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));

        constexpr int kRows = 10;
        for (int i = 0; i < kInputCount; i++) {
            float cx = x + 14 + (i / kRows) * 466, cy = y + 56 + (i % kRows) * 29;
            InputRow(i, cx, cy);
        }
        // a connected controller SDL does not know (no mapping): offer to set it up, else the usual hint
        const auto unknown = Port::UnknownJoysticks();
        if (!unknown.empty()) {
            dl->AddCircleFilled(P(x + 19, y + h - 15), 4 * mScale, Hex(0xE0A030));
            Text(x + 30, y + h - 22, Tr("CONTROLS_UNKNOWN_PAD", { unknown[0].name }), gFonts.small, Theme::text, w - 124 - 40);
            if (Button(Tr("CONTROLS_SET_UP"), x + w - 124, y + h - 28, 110, 24, gFonts.small)) {
                StartSetup(unknown[0]);
            }
        } else if (!mSetupResult.empty()) {
            Text(x + 14, y + h - 22, mSetupResult, gFonts.small, Theme::green, w - 28);
        } else {
            Text(x + 14, y + h - 22,
                 Tr("CONTROLS_HINT"),
                 gFonts.small, Theme::dim, w - 28);
        }
        ImGui::EndDisabled();
        if (mSetup != nullptr) {
            SetupOverlay(x, y, w, h);
        }

        if (mCapture >= 0) {
            dl->AddRectFilled(P(x, y + 45), P(x + w, y + h), Hex(Theme::window, 0.75f), 8 * mScale,
                              ImDrawFlags_RoundCornersBottom);
            float bw = 380, bh = 84, bx = x + (w - bw) / 2, by = y + (h - bh) / 2;
            dl->AddRectFilled(P(bx, by), P(bx + bw, by + bh), Hex(Theme::card), 8 * mScale);
            dl->AddRect(P(bx, by), P(bx + bw, by + bh), Hex(Theme::players[mPort]), 8 * mScale);
            Text(bx + 20, by + 18, Tr("CONTROLS_PRESS", { kInputs[mCapture].Label() }), gFonts.body, Theme::text, bw - 40);
            Text(bx + 20, by + 48, Tr("CONTROLS_ESC"), gFonts.small, Theme::dim, bw - 40);
        }
    }

    void InputRow(int i, float x, float y) {
        const Input& in = kInputs[i];
        ImGui::PushID(i);
        Text(x, y + 5, in.Label(), gFonts.body, Theme::dim, 90);
        auto list = Bindings(mPort, in);
        constexpr size_t kShown = 3;
        float bx = x + 96;
        for (size_t n = 0; n < list.size() && n < kShown; n++) {
            const Binding& b = list[n];
            const std::string label = Shortened(b.name, 12 * 7, gFonts.body) + "##" + b.id;
            if (ColorButton(label, bx, y, 92, 24, b.pad ? 0x23406B : Theme::button,
                            b.pad ? 0x2D528A : Theme::buttonHover)) {
                StartCapture(i, b.id);
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                RemoveBinding(mPort, in, b.id);
            }
            Tip(Tr(b.pad ? "CONTROLS_BINDING_PAD" : "CONTROLS_BINDING_KEY", { b.name }));
            bx += 98;
        }
        if (list.size() > kShown) {
            Text(bx, y + 6, "+" + std::to_string(list.size() - kShown), gFonts.small, Theme::dim);
        }
        if (Button("+", x + 96 + kShown * 98 + 22, y, 26, 24)) {
            StartCapture(i, "");
        }
        ImGui::PopID();
    }

    // ---- setting up a controller SDL does not know: press each button in turn, giving an SDL mapping ----
    // (saved to gamecontrollerdb.txt, Port::AddPadMapping). Buttons, hats and axes are read from the raw joystick;
    // each step waits until everything is released again.
    struct SetupStep {
        const char* key;   // SDL's mapping name
        const char* prompt; // launcher.csv's id
        bool stick;        // an axis pushed right/down (else a button, maybe an axis or hat standing in for one)
    };
    static constexpr SetupStep kSetupSteps[] = {
        { "a", "SETUP_A", false },
        { "b", "SETUP_B", false },
        { "x", "SETUP_X", false },
        { "y", "SETUP_Y", false },
        { "start", "SETUP_START", false },
        { "back", "SETUP_BACK", false },
        { "leftshoulder", "SETUP_L", false },
        { "rightshoulder", "SETUP_R", false },
        { "lefttrigger", "SETUP_LT", false },
        { "righttrigger", "SETUP_RT", false },
        { "dpup", "SETUP_DPAD_UP", false },
        { "dpdown", "SETUP_DPAD_DOWN", false },
        { "dpleft", "SETUP_DPAD_LEFT", false },
        { "dpright", "SETUP_DPAD_RIGHT", false },
        { "leftx", "SETUP_LEFT_X", true },
        { "lefty", "SETUP_LEFT_Y", true },
        { "rightx", "SETUP_RIGHT_X", true },
        { "righty", "SETUP_RIGHT_Y", true },
    };
    SDL_Joystick* mSetup = nullptr;
    Port::UnknownJoystick mSetupPad;
    int mSetupStep = 0;
    bool mSetupArmed = false;
    std::vector<int16_t> mSetupRest; // each axis at rest
    std::string mSetupMap, mSetupResult;

    void StartSetup(const Port::UnknownJoystick& pad) {
        mSetup = SDL_OpenJoystick(pad.id);
        if (mSetup == nullptr) return;
        mSetupPad = pad;
        mSetupStep = 0;
        mSetupArmed = false;
        mSetupMap.clear();
        mSetupResult.clear();
        mSetupRest.assign(SDL_GetNumJoystickAxes(mSetup), 0);
        for (int a = 0; a < (int)mSetupRest.size(); a++) mSetupRest[a] = SDL_GetJoystickAxis(mSetup, a);
    }
    void EndSetup() {
        if (mSetup != nullptr) SDL_CloseJoystick(mSetup);
        mSetup = nullptr;
    }
    // what is held on the joystick, in SDL's mapping words ("b3", "h0.1", "a2", "-a1"...), or "" when nothing is
    std::string SetupInput(bool stick) {
        for (int b = 0; b < SDL_GetNumJoystickButtons(mSetup); b++) {
            if (SDL_GetJoystickButton(mSetup, b)) return "b" + std::to_string(b);
        }
        for (int hh = 0; hh < SDL_GetNumJoystickHats(mSetup); hh++) {
            const Uint8 v = SDL_GetJoystickHat(mSetup, hh);
            if (v == SDL_HAT_UP || v == SDL_HAT_DOWN || v == SDL_HAT_LEFT || v == SDL_HAT_RIGHT) {
                return "h" + std::to_string(hh) + "." + std::to_string(v);
            }
        }
        for (int a = 0; a < (int)mSetupRest.size(); a++) {
            const int rest = mSetupRest[a], v = SDL_GetJoystickAxis(mSetup, a), d = v - rest;
            if (std::abs(d) < 20000) continue;
            const std::string n = std::to_string(a);
            if (stick) return d > 0 ? "a" + n : "a" + n + "~"; // ~: the axis runs the other way
            if (rest < -16000) return "a" + n;                 // a trigger resting at one end
            return (d > 0 ? "+a" : "-a") + n;                  // half an axis as a button
        }
        return "";
    }
    void SetupNext(const std::string& input) {
        if (!input.empty()) mSetupMap += std::string(kSetupSteps[mSetupStep].key) + ":" + input + ",";
        mSetupArmed = false;
        if (++mSetupStep < (int)std::size(kSetupSteps)) return;
        std::string name = mSetupPad.name;
        std::replace(name.begin(), name.end(), ',', ' ');
        const std::string mapping = mSetupPad.guid + "," + name + "," + mSetupMap + "platform:" + SDL_GetPlatform() + ",";
        std::string error;
        mSetupResult = Port::AddPadMapping(mapping, error) ? Tr("SETUP_DONE", { name }) : TrMessage(error);
        EndSetup();
    }
    void UpdateSetup() {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            EndSetup();
            return;
        }
        if (!SDL_JoystickConnected(mSetup)) {
            mSetupResult = Tr("SETUP_DISCONNECTED");
            EndSetup();
            return;
        }
        const std::string input = SetupInput(kSetupSteps[mSetupStep].stick);
        if (!mSetupArmed) {
            mSetupArmed = input.empty(); // (the last step's input released)
            return;
        }
        if (!input.empty()) SetupNext(input);
    }
    void SetupOverlay(float x, float y, float w, float h) {
        if (mSetup == nullptr) return;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y + 45), P(x + w, y + h), Hex(Theme::window, 0.8f), 8 * mScale, ImDrawFlags_RoundCornersBottom);
        const float bw = 460, bh = 150, bx = x + (w - bw) / 2, by = y + (h - bh) / 2;
        dl->AddRectFilled(P(bx, by), P(bx + bw, by + bh), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(bx, by), P(bx + bw, by + bh), Hex(Theme::players[mPort]), 8 * mScale);
        Text(bx + 20, by + 14, Tr("SETUP_TITLE", { mSetupPad.name }), gFonts.small, Theme::dim, bw - 40);
        Text(bx + 20, by + 40, Tr(kSetupSteps[mSetupStep].prompt), gFonts.game, Theme::text, bw - 40);
        Text(bx + 20, by + 76,
             mSetupArmed ? Tr("SETUP_STEP", { std::to_string(mSetupStep + 1), std::to_string(std::size(kSetupSteps)) })
                         : Tr("SETUP_RELEASE"),
             gFonts.small, Theme::dim, bw - 40);
        dl->AddRectFilled(P(bx + 20, by + 96), P(bx + bw - 20, by + 99), Hex(Theme::button));
        dl->AddRectFilled(P(bx + 20, by + 96), P(bx + 20 + (bw - 40) * mSetupStep / (float)std::size(kSetupSteps), by + 99),
                          Hex(Theme::players[mPort]));
        if (Button(Tr("SETUP_SKIP"), bx + bw - 214, by + bh - 40, 90, 28)) SetupNext("");
        if (Button(Tr("CANCEL"), bx + bw - 114, by + bh - 40, 94, 28)) EndSetup();
    }

    void StartCapture(int input, const std::string& replaceId) {
        mCapture = input;
        mCaptureId = replaceId;
        mArmed = false; // the click (or key) that started it must be released first
    }

    void UpdateCapture() {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            mCapture = -1;
            return;
        }
        if (!mArmed) {
            mArmed = !CaptureBinding(mPort, kInputs[mCapture], mCaptureId, mWindow, false) &&
                     !ImGui::IsAnyMouseDown();
            return;
        }
        if (CaptureBinding(mPort, kInputs[mCapture], mCaptureId, mWindow, true)) {
            mCapture = -1;
        }
    }

    // ---- graphics settings ----
    // (the port's internal resolution, Port::ResolutionSetting in Engine.h (gPort.Resolution.*); libultraship's
    // gMSAAValue and gVsyncEnabled; the config's Window.Fullscreen.Enabled, applied on Play; gPort.Interpolate and
    // gPort.FrameSkip, read by os_devices.cpp). Layout after the usual PC-game and emulator settings pages: one
    // Internal resolution list (Dolphin, DuckStation), Scaling next to it, two presets that light up when they match.
    struct ResEntry {
        int mode, value;
    };
    static constexpr ResEntry kResEntries[] = {
        { Port::kResWindow, 0 }, { Port::kResN64, 1 },     { Port::kResN64, 2 },     { Port::kResN64, 3 },
        { Port::kResN64, 4 },    { Port::kResN64, 5 },     { Port::kResN64, 6 },     { Port::kResHeight, 480 },
        { Port::kResHeight, 720 }, { Port::kResHeight, 1080 }, { Port::kResHeight, 1440 }, { Port::kResHeight, 2160 },
    };
    static constexpr int kMsaa[] = { 1, 2, 4, 8 };

    static int ResIndex(const Port::ResolutionSetting& r) {
        for (int i = 0; i < (int)std::size(kResEntries); i++) {
            const ResEntry& e = kResEntries[i];
            if (e.mode == r.mode && (e.mode == Port::kResWindow || e.value == (e.mode == Port::kResN64 ? r.multiple : r.height))) {
                return i;
            }
        }
        return -1;
    }
    static void SetResolution(const ResEntry& e) {
        Port::ResolutionSetting r = Port::GetResolutionSetting();
        // the N64's own sizes look their best with Integer scaling: picking one from another kind switches Scaling to
        // it (it can be changed back); leaving them goes back to Smooth
        if (e.mode == Port::kResN64 && r.mode != Port::kResN64) r.upscale = Port::kUpscaleExact;
        else if (e.mode != Port::kResN64 && r.mode == Port::kResN64 && r.upscale == Port::kUpscaleExact) {
            r.upscale = Port::kUpscaleSmooth;
        }
        r.mode = e.mode;
        if (e.mode == Port::kResN64) r.multiple = e.value;
        if (e.mode == Port::kResHeight) r.height = e.value;
        Port::SetResolutionSetting(r);
    }
    static void SetUpscale(int upscale) {
        Port::ResolutionSetting r = Port::GetResolutionSetting();
        r.upscale = upscale;
        Port::SetResolutionSetting(r);
    }
    static void SetMsaa(int level) {
        CVarSetInteger("gMSAAValue", level);
        Port::GetWindow()->SetMsaaLevel(level);
    }
    static std::shared_ptr<Ship::Config> WindowConfig() {
        return Port::GetWindow()->GetContext()->GetChildren().GetFirst<Ship::Config>();
    }

    // a resolution in the launcher's language: its name ("2x", "720p", "Match window") and its pixel size, if it has one
    static std::pair<std::string, std::string> ResolutionParts(const ResEntry& e) {
        if (e.mode == Port::kResWindow) return { Tr("GRAPHICS_MATCH_WINDOW"), "" };
        const std::string label = Port::ResolutionLabel(e.mode, e.value);
        const size_t sp = label.find(' ');
        return { e.mode == Port::kResN64 && e.value == 1 ? Tr("GRAPHICS_NATIVE") : label.substr(0, sp), label.substr(sp + 1) };
    }
    static std::string ResolutionText(int index) {
        if (index < 0) return Tr("CUSTOM");
        const auto [name, size] = ResolutionParts(kResEntries[index]);
        return size.empty() ? name : name + " " + size;
    }
    // what Recommended stands for here (Port::DescribePick, in the launcher's language)
    std::string PickText(const Port::GraphicsPick& pick) const {
        static const char* const kClasses[] = { "GRAPHICS_GPU_0", "GRAPHICS_GPU_1", "GRAPHICS_GPU_2", "GRAPHICS_GPU_3", "GRAPHICS_GPU_4" };
        const auto [name, size] = ResolutionParts({ pick.resMode, pick.resValue });
        return Tr(pick.smooth ? "GRAPHICS_PICK_ON" : "GRAPHICS_PICK_OFF",
                  { mGpu.name.empty() ? Tr("GRAPHICS_GPU_UNKNOWN") : mGpu.name, Tr(kClasses[(int)pick.gpuClass]),
                    size.empty() ? name : name + " " + size,
                    pick.msaa > 1 ? Tr("GRAPHICS_PICK_AA", { std::to_string(pick.msaa) }) : Tr("GRAPHICS_PICK_NO_AA") });
    }

    // The Internal resolution list: a combo the width of four buttons, entries named with their pixel size for the
    // current shape. Left/Right on the closed list step to the previous/next entry (keyboard and gamepad, like the
    // button rows); A/Enter opens it on the current entry, B/Escape closes it unchanged.
    void ResolutionCombo(float x, float y, float w) {
        const Port::ResolutionSetting r = Port::GetResolutionSetting();
        const int cur = ResIndex(r);
        ImGui::SetCursorScreenPos(P(x, y));
        ImGui::SetWindowFontScale(mScale);
        const float fh = ImGui::GetFontSize();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8 * mScale, std::max(0.0f, (26 * mScale - fh) / 2)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ImGui::GetStyle().FrameRounding);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, HexV(Theme::button));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, HexV(Theme::buttonHover));
        ImGui::PushStyleColor(ImGuiCol_Button, HexV(Theme::button));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, HexV(Theme::buttonHover));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, HexV(Theme::card));
        ImGui::PushStyleColor(ImGuiCol_Header, HexV(0x23406B));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, HexV(Theme::buttonHover));
        ImGui::SetNextItemWidth(w * mScale);
        const std::string preview = ResolutionText(cur);
        static int sOpenForTest = getenv("PORT_LAUNCHER_OPEN_RESOLUTION") != nullptr ? 2 : 0; // test hook: the list open
        if (sOpenForTest > 0 && --sOpenForTest == 0) {
            ImGui::OpenPopupEx(ImHashStr("##ComboPopup", 0, ImGui::GetID("##internalres")));
        }
        const bool open = ImGui::BeginCombo("##internalres", preview.c_str(), ImGuiComboFlags_HeightLargest);
        const bool focused = ImGui::IsItemFocused();
        int pick = -1;
        if (open) {
            // (the launcher brings its own window to the front every frame, Draw: the list goes above it)
            ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
            ImGui::SetWindowFontScale(mScale);
            for (int i = 0; i < (int)std::size(kResEntries); i++) {
                const ResEntry& e = kResEntries[i];
                if (i == 1 || i == 7) ImGui::Separator();
                const auto [name, size] = ResolutionParts(e);
                ImGui::PushID(i);
                if (ImGui::Selectable(name.c_str(), i == cur)) pick = i;
                if (i == cur && ImGui::IsWindowAppearing()) ImGui::SetItemDefaultFocus();
                if (!size.empty()) {
                    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(size.c_str()).x);
                    ImGui::TextColored(HexV(Theme::dim), "%s", size.c_str());
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        } else if (focused && cur >= 0) {
            const bool left = ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow);
            const bool right = ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_RightArrow);
            if (left && cur > 0) pick = cur - 1;
            if (right && cur + 1 < (int)std::size(kResEntries)) pick = cur + 1;
        }
        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(2);
        ImGui::SetWindowFontScale(1.0f);
        if (pick >= 0 && pick != cur) SetResolution(kResEntries[pick]);
    }

    // Internal resolution for the D-pad: < the size >, stepping through the same list as ResolutionCombo
    void ResolutionStepper(float x, float y, float w) {
        const int cur = ResIndex(Port::GetResolutionSetting());
        const int n = (int)std::size(kResEntries);
        if (Button("<##res", x, y, 34, 26) && cur > 0) SetResolution(kResEntries[cur - 1]);
        if (Button(">##res", x + w - 34, y, 34, 26)) SetResolution(kResEntries[cur < 0 ? 0 : std::min(cur + 1, n - 1)]);
        const std::string label = ResolutionText(cur);
        ImGui::GetWindowDrawList()->AddRectFilled(P(x + 40, y), P(x + w - 40, y + 26), Hex(Theme::button), 5 * mScale);
        const float tw = std::min(TextWidth(label, gFonts.body), w - 88);
        Text(x + (w - tw) / 2, y + 5, label, gFonts.body, Theme::text, w - 88);
    }

    // the pixel height of the display the window is on (a Retina display's pixels, not its points); 0 if unknown
    static int DisplayPixelHeight() {
        SDL_Window* sdl = MainWindow();
        if (sdl == nullptr) return 0;
        const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(sdl));
        if (mode == nullptr || mode->h <= 0) return 0;
        return (int)std::lround(mode->h * std::max(1.0f, mode->pixel_density));
    }

    // a row of buttons, the chosen one highlighted; returns the index clicked, or -1. Labels wider than bw widen the
    // buttons as far as the row stays within maxW.
    int Choice(const char* id, const std::vector<std::string>& labels, int chosen, float x, float y, float bw = 64, float maxW = 0) {
        if (maxW > 0) {
            float wide = bw;
            for (const std::string& label : labels) wide = std::max(wide, TextWidth(label, gFonts.body) + 12);
            bw = std::max(bw, std::min(wide, (maxW + 4) / labels.size() - 4));
        }
        int clicked = -1;
        ImGui::PushID(id);
        for (int i = 0; i < (int)labels.size(); i++) {
            ImGui::PushID(i);
            const bool on = i == chosen;
            if (ColorButton(labels[i], x + i * (bw + 4), y, bw, 26, on ? 0x23406B : Theme::button,
                            on ? 0x23406B : Theme::buttonHover)) {
                clicked = i;
            }
            ImGui::PopID();
        }
        ImGui::PopID();
        return clicked;
    }

    static std::string TexturePackFile() {
        return Port::ResolveLauncherPath(CVarGetString("gPort.TexturePack.File", ""),
                                         fs::u8path(Ship::Context::GetAppDirectoryPath()));
    }

    // What is in a pack (nullptr: it cannot be read), read again when the file changes
    const Port::TexturePackInfo* InspectTexturePack(const std::string& file) {
        std::error_code ec;
        const auto time = fs::last_write_time(fs::u8path(file), ec);
        if (file != mTexturePackSeen || time != mTexturePackTime) {
            mTexturePackSeen = file;
            mTexturePackTime = time;
            mTexturePackInfo = {};
            mTexturePackReadable = Port::ReadTexturePackInfo(file, mTexturePackInfo);
        }
        return mTexturePackReadable ? &mTexturePackInfo : nullptr;
    }

    // A file was picked as the texture pack: used if it is one
    void TexturePackPicked() {
        if (mTexturePackPick.empty()) return;
        const std::string file = std::exchange(mTexturePackPick, "");
        const auto directory = fs::u8path(Ship::Context::GetAppDirectoryPath());
        std::string unused = file; // (Android)
        Port::TexturePackInfo info;
        if (Port::ReadTexturePackInfo(file, info)) {
            unused = TexturePackFile();
            CVarSetString("gPort.TexturePack.File", Port::StoreLauncherPath(file, directory).c_str());
            CVarSetInteger("gPort.TexturePack.Enabled", 1);
        } else {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Tr("IMPORT_FILE_FAILED").c_str(),
                                     Tr("GRAPHICS_TEXTURES_BAD").c_str(), MainWindow());
        }
#if defined(__ANDROID__)
        // a pack is hundreds of megabytes, and what is picked here is the app's own copy (ImportPicked)
        const fs::path copy = fs::u8path(unused);
        if (!unused.empty() && unused != TexturePackFile() &&
            copy.parent_path().parent_path() == fs::u8path(Ship::Context::GetPathRelativeToAppDirectory("imported"))) {
            std::error_code ec;
            fs::remove(copy, ec);
            fs::remove(copy.parent_path(), ec);
        }
#endif
    }

    void GraphicsPanel(float x, float y, float w, float h) {
        State& s = *mState;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        Heading(x, y, w, Tr("GRAPHICS_TITLE"), Tr("KEPT_HINT"), 110, 108);
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mGraphics = false;
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));

        const float lx = x + 14, cx = x + 190, tx = x + 560, pitch = 33;
        float ry = y + 53;
        const float choiceW = tx - cx - 14;
        auto label = [&](const std::string& name, const std::string& hint) {
            Text(lx, ry + 5, name, gFonts.body, Theme::text, cx - lx - 8);
            Hint(tx, ry + 1, x + w - 14 - tx, hint, pitch - 3);
        };
        auto onOff = [&](const char* id, bool on) { return Choice(id, OnOff(), on ? 0 : 1, cx, ry, 64, choiceW); };

        // Display: windowed or (borderless) fullscreen; the launcher keeps its own window, the game gets this on Play.
        // A handheld is always full screen: there it is the picture's shape instead (the desktop's bottom bar has that).
        if (Handheld()) {
            label(Tr("SCREEN"), s.aspect == 1 ? Tr("GRAPHICS_SCREEN_169") : Tr("GRAPHICS_SCREEN_43"));
            int c = Choice("aspect", { "4:3", "16:9" }, s.aspect, cx, ry);
            if (c >= 0 && c != s.aspect) {
                s.aspect = c;
                mChanged = true;
            }
        } else {
            auto config = WindowConfig();
            const bool full = config != nullptr && config->GetBool("Window.Fullscreen.Enabled", false);
            label(Tr("GRAPHICS_DISPLAY"), Tr("GRAPHICS_DISPLAY_HINT"));
            int c = Choice("display", { Tr("GRAPHICS_WINDOWED"), Tr("GRAPHICS_FULLSCREEN") }, full ? 1 : 0, cx, ry, 96, choiceW);
            if (c >= 0 && config != nullptr && (c == 1) != full) {
                config->SetBool("Window.Fullscreen.Enabled", c == 1);
                config->Save();
            }
        }
        ry += pitch;
        const Port::ResolutionSetting r = Port::GetResolutionSetting();
        // Internal resolution: how many pixels the game is drawn with (Port::ResolutionSetting)
        {
            int rw = 0, rh = 0;
            Port::RenderSize(&rw, &rh);
            std::string hint;
            // a fixed size taller than the display is drawn and then shrunk to the display (or the window): it costs
            // the work of the larger picture (2160p is four times the pixels of 1080p; on an M5 MacBook Air's GPU a
            // menu picture took 4.6 ms at 2160p, 1.6 ms at 1080p) for little sharpness
            const int lines = r.mode == Port::kResN64 ? 240 * r.multiple : r.mode == Port::kResHeight ? r.height : 0;
            const int displayLines = DisplayPixelHeight();
            if (lines > 0 && displayLines > 0 && lines > displayLines) {
                hint = Tr("GRAPHICS_RESOLUTION_TALL",
                          { std::to_string(displayLines), std::to_string(displayLines >= 1440 ? 1440 : displayLines >= 1080 ? 1080 : 720) });
            } else if (rw > 0) {
                hint = Tr("GRAPHICS_RESOLUTION_DRAWS", { std::to_string(rw), std::to_string(rh) });
            } else {
                hint = Tr("GRAPHICS_RESOLUTION_LOWER");
            }
            label(Tr("GRAPHICS_RESOLUTION"), hint);
            if (Handheld()) ResolutionStepper(cx, ry, 4 * 64 + 3 * 4);
            else ResolutionCombo(cx, ry, 4 * 64 + 3 * 4);
        }
        ry += pitch;
        // Scaling: how a fixed resolution's picture is stretched to the window (not used by Match window)
        {
            const bool used = r.mode != Port::kResWindow;
            label(Tr("GRAPHICS_SCALING"), used ? Tr("GRAPHICS_SCALING_HINT")
                                  : Tr("GRAPHICS_SCALING_UNUSED"));
            ImGui::BeginDisabled(!used);
            int c = Choice("scaling", { Tr("GRAPHICS_INTEGER"), Tr("GRAPHICS_SHARP"), Tr("GRAPHICS_SMOOTH") }, used ? r.upscale : Port::kUpscaleSmooth, cx, ry, 84, choiceW);
            ImGui::EndDisabled();
            if (c >= 0 && used) SetUpscale(c);
        }
        ry += pitch;
        // anti-aliasing (MSAA)
        const int msaa = CVarGetInteger("gMSAAValue", 1);
        {
            int chosen = 0;
            for (int i = 0; i < (int)std::size(kMsaa); i++) {
                if (msaa == kMsaa[i]) chosen = i;
            }
            label(Tr("GRAPHICS_AA"), Tr("GRAPHICS_AA_HINT"));
            int c = Choice("msaa", { Tr("OFF"), "2x", "4x", "8x" }, chosen, cx, ry);
            if (c >= 0) SetMsaa(kMsaa[c]);
        }
        ry += pitch;
        const bool vsync = CVarGetInteger("gVsyncEnabled", 1) != 0;
        {
            label(Tr("GRAPHICS_VSYNC"), Tr("GRAPHICS_VSYNC_HINT"));
            int c = onOff("vsync", vsync);
            if (c >= 0) CVarSetInteger("gVsyncEnabled", c == 0 ? 1 : 0);
        }
        ry += pitch;
        // Smooth motion (frame interpolation)
        {
            label(Tr("GRAPHICS_MOTION"), Tr("GRAPHICS_MOTION_HINT"));
            int c = onOff("smooth", s.smooth);
            if (c >= 0) {
                s.smooth = c == 0;
                mChanged = true;
            }
        }
        ry += pitch;
        // frame skipping when drawing falls behind (os_devices.cpp, WantSkipWhileBehind)
        const bool skip = CVarGetInteger("gPort.FrameSkip", 1) != 0;
        {
            label(Tr("GRAPHICS_SPEED"), Tr("GRAPHICS_SPEED_HINT"));
            int c = onOff("skip", skip);
            if (c >= 0) CVarSetInteger("gPort.FrameSkip", c == 0 ? 1 : 0);
        }
        ry += pitch;
        // HD texture pack (texture_pack.h). Turning it on without a pack asks for one.
        {
            const std::string file = TexturePackFile();
            const Port::TexturePackInfo* pack = file.empty() ? nullptr : InspectTexturePack(file);
            const bool on = pack != nullptr && CVarGetInteger("gPort.TexturePack.Enabled", 0) != 0;
            label(Tr("GRAPHICS_TEXTURES"),
                  file.empty()      ? Tr("GRAPHICS_TEXTURES_HINT")
                  : pack == nullptr ? Tr("GRAPHICS_TEXTURES_GONE", { FileName(file) })
                                    : Tr(pack->romVersion == sCheckedRomVersion || s.rom.empty() ? "GRAPHICS_TEXTURES_PACK"
                                                                                                 : "GRAPHICS_TEXTURES_OTHER",
                                         { std::to_string(pack->textures), ReleaseLabel((PortRomVersion)pack->romVersion) }));
            int c = onOff("textures", on);
            if (c == 0 && pack == nullptr) Pick(&mTexturePackPick, false, FileKind::TexturePack, file);
            else if (c >= 0) CVarSetInteger("gPort.TexturePack.Enabled", c == 0 ? 1 : 0);
            if (Button(file.empty() ? Tr("ADD") : Tr("CHANGE"), cx + 2 * 64 + 2 * 4 + 8, ry, 94, 26)) {
                Pick(&mTexturePackPick, false, FileKind::TexturePack, file);
            }
        }

        // presets: lit when the settings match one (Display is not part of them). Recommended is picked for this
        // machine's graphics chip and the game window's size (graphics_advisor.h).
        const Port::GraphicsPick& pick = Recommended();
        const bool pickedRes = r.mode == pick.resMode && (pick.resMode == Port::kResWindow ||
                                                          (pick.resMode == Port::kResN64 && r.multiple == pick.resValue) ||
                                                          (pick.resMode == Port::kResHeight && r.height == pick.resValue));
        const bool recommended = pickedRes && msaa == pick.msaa && vsync && s.smooth == pick.smooth && skip;
        const bool lowPower = r.mode == Port::kResN64 && r.multiple == 2 && r.upscale == Port::kUpscaleSmooth &&
                              msaa == 1 && vsync && !s.smooth && skip;
        auto apply = [&](const ResEntry& e, int msaaLevel, bool smooth) {
            SetResolution(e);
            SetUpscale(Port::kUpscaleSmooth);
            SetMsaa(msaaLevel);
            CVarSetInteger("gVsyncEnabled", 1);
            CVarSetInteger("gPort.FrameSkip", 1);
            s.smooth = smooth;
            mChanged = true;
        };
        const float by = y + h - 40;
        dl->AddRectFilled(P(x, by - 8), P(x + w, by - 7), Hex(Theme::cardBorder));
        Text(lx, by + 6, Tr("GRAPHICS_PRESET"), gFonts.body, Theme::text, 62);
        const uint32_t lit = 0x23406B;
        if (ColorButton(Tr("GRAPHICS_RECOMMENDED"), lx + 66, by, 120, 28, recommended ? lit : Theme::button,
                        recommended ? lit : Theme::buttonHover)) {
            apply({ pick.resMode, pick.resValue }, pick.msaa, pick.smooth);
        }
        Tip(Tr("GRAPHICS_RECOMMENDED_TIP", { PickText(pick) }));
        if (ColorButton(Tr("GRAPHICS_LOW_POWER"), lx + 192, by, 110, 28, lowPower ? lit : Theme::button,
                        lowPower ? lit : Theme::buttonHover)) {
            apply({ Port::kResN64, 2 }, 1, false);
        }
        Tip(Tr("GRAPHICS_LOW_POWER_TIP"));
        Text(x + w - 160, by + 7, Tr("GRAPHICS_CURRENT", { recommended ? Tr("GRAPHICS_RECOMMENDED") : lowPower ? Tr("GRAPHICS_LOW_POWER") : Tr("CUSTOM") }),
             gFonts.small, Theme::dim, 150);
        CVarSave();
    }

    // launcher > Enhancements: the hippodrome-utils options (enhancements/enhancements.h), on by default, on pages as
    // Diaulos' panel: Quality of Life, Gameplay (this game's own battles: game_specific/1 and the shared battle
    // specs), Stat Exp, Aesthetics and Restored content. A page's rows scroll under the page tabs once they outgrow it.
    void EnhancementsPanel(float x, float y, float w, float h) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        // (the hint says that the enhancements are on by default; the gags are not, and the rules start as this game's)
        Heading(x, y, w, Tr("ENH_TITLE"), mEnhancementsPage >= kGagsPage ? "" : Tr("ENH_HINT"), 140, 108);
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mEnhancements = false;
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));
        if (getenv("PORT_LAUNCHER_ENHANCEMENTS_PAGE") != nullptr && !mEnhancementsPageTestSet) { // test hook
            mEnhancementsPageTestSet = true;
            mEnhancementsPage = std::clamp(atoi(getenv("PORT_LAUNCHER_ENHANCEMENTS_PAGE")), 0, kEnhancementPages - 1);
        }
        const float lx = x + 14;
        {
            const int p = Choice("enh-page", { Tr("ENH_PAGE_QOL"), Tr("ENH_PAGE_GAMEPLAY"), Tr("ENH_PAGE_STATEXP"), Tr("ENH_PAGE_LOOKS"), Tr("ENH_PAGE_RESTORED"), Tr("ENH_PAGE_GAGS"), Tr("ENH_PAGE_RULES") },
                                 mEnhancementsPage, lx, y + 56, std::min(130.0f, (w - 28) / kEnhancementPages), w - 28);
            if (p >= 0) mEnhancementsPage = p;
        }
        const float top = y + 98; // the page's first row
        BeginScroll("enhancements-" + std::to_string(mEnhancementsPage), x, y + 88, w, h - 92);
        float bottom = top;
        switch (mEnhancementsPage) {
            case 0: bottom = QualityOfLifeRows(x, top, w); break;
            case 1: bottom = GameplayRows(x, top, w); break;
            case 2: bottom = StatExpRows(x, top, w); break;
            case 3: bottom = AestheticsRows(x, top, w); break;
            case 4: bottom = RestoredRows(x, top, w); break;
            case kGagsPage: bottom = GagsRows(x, top, w); break;
            default: bottom = RulesRows(x, top, w); break;
        }
        EndScroll(bottom + 4);
    }
    static constexpr int kEnhancementPages = 7;
    static constexpr int kGagsPage = 5;

    // Enhancements > Rules: the battle rules (rules/rules.h). For a rule set as a whole, what it changes from this game's
    // own rules; for "Custom", every rule with its options. Either way the ones most players look for come first, and all
    // others by level and chapter are folded away (rules.json sets the levels and the order).
    float RulesRows(float x, float y, float w) {
        const float lx = x + 14, cx = x + 190, right = x + w - 24;
        float ry = y + Hint(lx, y + 1, w - 40, Tr("RULES_HINT")) + 16;

        // the rule sets
        const int chosen = Port::ChosenRuleSet();
        const bool custom = mCustomRules || chosen < 0;
        Text(lx, ry + 5, Tr("RULES_SET"), gFonts.body, Theme::text, cx - lx - 8);
        std::vector<int> presets;
        for (int s = 0; s < (int)Port::RuleSets().size(); s++) {
            if (Port::RuleSets()[s].preset) presets.push_back(s);
        }
        const int columns = 4;
        const float gap = 4, bw = (right - cx - (columns - 1) * gap) / columns;
        for (int i = 0; i <= (int)presets.size(); i++) {
            const float bx = cx + (i % columns) * (bw + gap), by = ry + (i / columns) * 30;
            const bool last = i == (int)presets.size();
            const bool on = last ? custom : !custom && chosen == presets[i];
            if (ColorButton(last ? Tr("CUSTOM") : TrRule(Port::RuleSets()[presets[i]].name), bx, by, bw, 26,
                            on ? 0x23406B : Theme::button, on ? 0x23406B : Theme::buttonHover)) {
                if (!last) Port::ChooseRuleSet(presets[i]);
                else if (!custom) Port::ChooseCustomRules(); // (the first time it starts from the rule set that was chosen)
                if (!last || !custom) mCustomShortcut = false;
                mCustomRules = last;
            }
        }
        ry += 30 * ((int)presets.size() / columns + 1) + 4;
        ry += Hint(cx, ry, right - cx, custom ? Tr("RULES_CUSTOM_HINT") : TrRule(Port::RuleSets()[chosen].about)) + 14;

        // the choice as text, to share it
        Text(lx, ry + 5, Tr("RULES_SHARE"), gFonts.body, Theme::text, cx - lx - 8);
        if (Button(Tr("RULES_COPY"), cx, ry, bw, 26)) {
            ImGui::SetClipboardText(Port::RulesText().c_str());
            mRulesNote = "RULES_COPIED";
        }
        if (Button(Tr("RULES_PASTE"), cx + bw + gap, ry, bw, 26)) {
            const char* text = ImGui::GetClipboardText();
            const bool read = text != nullptr && Port::ReadRulesText(text);
            mRulesNote = read ? "RULES_PASTED" : "RULES_NO_CODE";
            if (read) mCustomRules = mCustomShortcut = false;
        }
        if (mRulesNote != nullptr) {
            const float nx = cx + 2 * (bw + gap) + 6;
            Text(nx, ry + 7, Tr(mRulesNote), gFonts.small, Theme::dim, right - nx);
        }
        ry += 40;
        if (!custom && Port::CustomRulesKept()) { // else "Custom" starts from here anyway
            if (Button(Tr("RULES_CUSTOM_START"), cx, ry, 2 * bw + gap, 26)) {
                Port::StartCustomRules();
                mCustomRules = true;
            }
            const float nx = cx + 2 * (bw + gap) + 6;
            ry += std::max(26.0f, Hint(nx, ry + 1, right - nx, Tr("RULES_CUSTOM_START_HINT"))) + 14;
        }
        if (!custom && chosen == Port::OwnRuleSet()) return ry; // it changes nothing

        const auto shown = [custom](int rule) { return custom ? Port::RuleActive(rule) : Port::RuleChanged(rule); };
        ry = RulesHeading(x, ry, w, Tr(custom ? "RULES_TOP" : "RULES_CHANGES"));
        int others = 0;
        for (int rule = 0; rule < (int)Port::Rules().size(); rule++) {
            if (shown(rule) && !Port::InShortcut(rule)) {
                if (Port::Rules()[rule].level != Port::RuleLevel::Top) others++;
                else ry = custom ? RuleRow(x, ry, w, rule) : RuleChangeRow(x, ry, w, rule);
            }
            for (int s = 0; s < (int)Port::RuleShortcuts().size(); s++) {
                if (Port::RuleShortcuts()[s].after == rule) ry = custom ? ShortcutRow(x, ry, w, s) : ShortcutChangeRow(x, ry, w, s);
            }
        }
        if (others == 0) return ry;

        ry = RulesHeading(x, ry, w, custom ? Tr("RULES_ADVANCED") : Tr("RULES_SMALLER", { std::to_string(others) }));
        if (custom) ry += Hint(lx, ry, w - 40, Tr("RULES_ADVANCED_WARNING")) + 10;
        if (Button(Tr(mAdvancedRules ? "RULES_ADVANCED_HIDE" : custom ? "RULES_ADVANCED_SHOW" : "RULES_SMALLER_SHOW"), lx, ry, 168, 26)) {
            mAdvancedRules = !mAdvancedRules;
        }
        ry += 40;
        if (!mAdvancedRules) return ry;
        ry = RulesLevel(x, ry, w, Port::RuleLevel::Common, Tr("RULES_COMMON"), !custom);
        ry = RulesLevel(x, ry, w, Port::RuleLevel::Uncommon, Tr("RULES_UNCOMMON"), !custom);
        ry = RulesLevel(x, ry, w, Port::RuleLevel::Edgecase, Tr("RULES_EDGECASE"), !custom);
        return ry;
    }

    // the rules of one level, by chapter; changes: only what differs from this game's own, and how
    float RulesLevel(float x, float y, float w, Port::RuleLevel level, const std::string& title, bool changes) {
        float ry = y;
        bool any = false;
        for (int chapter = 0; chapter < (int)Port::RuleChapters().size(); chapter++) {
            bool headed = false;
            for (int rule = 0; rule < (int)Port::Rules().size(); rule++) {
                const Port::Rule& r = Port::Rules()[rule];
                if (r.level != level || r.chapter != chapter || Port::InShortcut(rule)) continue;
                if (changes ? !Port::RuleChanged(rule) : !Port::RuleActive(rule)) continue;
                if (!any) ry = RulesHeading(x, y, w, title);
                any = true;
                if (!headed) {
                    Text(x + 14, ry, TrRule(Port::RuleChapters()[chapter]), gFonts.body, Theme::dim);
                    ry += 26;
                    headed = true;
                }
                ry = changes ? RuleChangeRow(x, ry, w, rule) : RuleRow(x, ry, w, rule);
            }
        }
        return ry;
    }

    float RulesHeading(float x, float y, float w, const std::string& title) {
        ImGui::GetWindowDrawList()->AddRectFilled(P(x + 14, y), P(x + w - 24, y + 1), Hex(Theme::cardBorder));
        Text(x + 14, y + 10, title, gFonts.body, Theme::text);
        return y + 38;
    }

    // one rule of a rule set: its title and question, the answer of that set, and what this means
    float RuleChangeRow(float x, float y, float w, int rule) {
        const Port::Rule& r = Port::Rules()[rule];
        const Port::RuleOption& o = Port::RuleOptions(rule)[Port::RuleChoice(rule)];
        return ChangeRow(x, y, w, r.title, r.question, o.label, o.detail);
    }

    // the same for a shortcut, in place of its rules
    float ShortcutChangeRow(float x, float y, float w, int shortcut) {
        const int chosen = Port::ShortcutChoice(shortcut);
        if (chosen < 0 || std::ranges::none_of(Port::ShortcutRules(shortcut), Port::RuleChanged)) return y;
        const Port::RuleShortcut& r = Port::RuleShortcuts()[shortcut];
        const Port::RuleShortcutOption& o = Port::ShortcutOptions(shortcut)[chosen];
        return ChangeRow(x, y, w, r.title, r.question, o.label, o.detail);
    }

    float ChangeRow(float x, float y, float w, const char* title, const char* question, const char* label, const char* detail) {
        const float lx = x + 14, cx = x + 250, dx = cx + 180;
        const float titleH = Paragraph(lx, y, cx - lx - 14, TrRule(title), gFonts.body);
        const float leftH = titleH + 3 + Hint(lx, y + titleH + 3, cx - lx - 14, TrRule(question));
        const float labelH = Paragraph(cx, y + 2, dx - cx - 14, TrRule(label), gFonts.small);
        const float detailH = Hint(dx, y + 2, x + w - 24 - dx, TrRule(detail));
        return y + std::max({ leftH, labelH + 2, detailH + 2 }) + 14;
    }

    std::string RuleSetNames(uint32_t sets) {
        std::string names;
        for (int s = 0; s < (int)Port::RuleSets().size(); s++) {
            if ((sets >> s & 1) != 0) names += (names.empty() ? "" : ", ") + TrRule(Port::RuleSets()[s].shortName);
        }
        return names;
    }

    // a row like a rule's (RuleRow), whose options answer several rules at once. "Custom" has those rules below it
    float ShortcutRow(float x, float y, float w, int shortcut) {
        if (!Port::ShortcutActive(shortcut)) return y;
        const Port::RuleShortcut& r = Port::RuleShortcuts()[shortcut];
        const float lx = x + 14, cx = x + 250, ox = x + w - 24 - 190; // (ox: the rule sets' names)
        const float titleH = Paragraph(lx, y + 4, cx - lx - 14, TrRule(r.title), gFonts.body);
        const float leftH = 4 + titleH + 3 + Hint(lx, y + 4 + titleH + 3, cx - lx - 14, TrRule(r.question));
        const int matching = Port::ShortcutChoice(shortcut);
        if (matching < 0) mCustomShortcut = true; // (and it stays so when a click makes the rules match again)
        const auto options = Port::ShortcutOptions(shortcut);
        const int last = (int)options.size(), chosen = mCustomShortcut ? last : matching;
        const auto detail = [&](int o) { return o == last ? Tr("RULES_SHORTCUT_CUSTOM") : TrRule(options[o].detail); };
        float ry = y;
        ImGui::PushID(r.title);
        for (int o = 0; o <= last; o++) {
            const bool on = o == chosen;
            if (ColorButton(o == last ? Tr("CUSTOM") : TrRule(options[o].label), cx, ry, ox - cx - 10, 26,
                            on ? 0x23406B : Theme::button, on ? 0x23406B : Theme::buttonHover)) {
                mCustomShortcut = o == last; // (it starts from the option that was chosen)
                if (o != last) Port::ChooseShortcut(shortcut, o);
            }
            Tip(detail(o));
            if (o != last) Hint(ox, ry + 1, 190, RuleSetNames(options[o].ruleSets), 26);
            ry += 30;
        }
        ImGui::PopID();
        ry += Hint(cx, ry, x + w - 24 - cx, detail(chosen));
        ry = std::max(ry, y + leftH) + 16;
        if (chosen == last) {
            for (const int rule : Port::ShortcutRules(shortcut)) ry = RuleRow(x, ry, w, rule);
        }
        return ry;
    }

    // one rule: its title and question, and beside them its options, each with the rule sets that have it
    float RuleRow(float x, float y, float w, int rule) {
        if (!Port::RuleActive(rule)) return y;
        const Port::Rule& r = Port::Rules()[rule];
        const float lx = x + 14, cx = x + 250, ox = x + w - 24 - 190; // (ox: the rule sets' names)
        const float titleH = Paragraph(lx, y + 4, cx - lx - 14, TrRule(r.title), gFonts.body);
        const float leftH = 4 + titleH + 3 + Hint(lx, y + 4 + titleH + 3, cx - lx - 14, TrRule(r.question));
        const int chosen = Port::RuleChoice(rule);
        const auto options = Port::RuleOptions(rule);
        float ry = y;
        ImGui::PushID(rule);
        for (int o = 0; o < (int)options.size(); o++) {
            if (!Port::RuleOptionThere(rule, o)) continue;
            const bool on = o == chosen;
            if (ColorButton(TrRule(options[o].label), cx, ry, ox - cx - 10, 26, on ? 0x23406B : Theme::button,
                            on ? 0x23406B : Theme::buttonHover)) {
                Port::ChooseRuleOption(rule, o);
            }
            Tip(TrRule(options[o].detail));
            Hint(ox, ry + 1, 190, RuleSetNames(options[o].ruleSets), 26);
            ry += 30;
        }
        ImGui::PopID();
        ry += Hint(cx, ry, x + w - 24 - cx, TrRule(options[chosen].detail));
        return std::max(ry, y + leftH) + 16;
    }

    // Enhancements > Gags: the jokes (enhancements/gags.c), off by default
    float GagsRows(float x, float y, float w) {
        const float lx = x + 14, cx = x + 190, tx = x + 370;
        float ry = y + Hint(lx, y + 1, w - 40, Tr("ENH_GAGS_HINT")) + 18;
        auto row = [&](const char* name, const char* id, const char* hint, int on, void (*set)(int)) {
            Text(lx, ry + 5, Tr(name), gFonts.body, Theme::text, cx - lx - 8);
            const float hintH = Hint(tx, ry + 1, x + w - 24 - tx, Tr(hint));
            const int c = Choice(id, OnOff(), on != 0 ? 0 : 1, cx, ry, 64, tx - cx - 14);
            if (c >= 0) set(c == 0);
            ry += std::max(44.0f, hintH + 14);
        };
        row("ENH_BALDTRES", "baldtres", "ENH_BALDTRES_HINT", Port_Enh_BaldtresEnabled(), Port_Enh_SetBaldtresEnabled);
        row("ENH_METRONOME", "metronome", "ENH_METRONOME_HINT", Port_Enh_MetronomeModeEnabled(), Port_Enh_SetMetronomeModeEnabled);
        row("ENH_MISSINGNO", "missingno", "ENH_MISSINGNO_HINT", Port_Enh_MissingnoRentalEnabled(), Port_Enh_SetMissingnoRentalEnabled);
        return ry;
    }

    // Enhancements > Quality of Life: on / off rows; returns the design y under the last row
    float QualityOfLifeRows(float x, float y, float w) {
        const float lx = x + 14, cx = x + 190, tx = x + 370;
        float ry = y;
        auto row = [&](const std::string& name, const char* id, const std::string& hint, bool on) {
            Text(lx, ry + 5, name, gFonts.body, Theme::text, cx - lx - 8);
            const float hintH = Hint(tx, ry + 1, x + w - 24 - tx, hint);
            const int c = Choice(id, OnOff(), on ? 0 : 1, cx, ry, 64, tx - cx - 14);
            ry += std::max(44.0f, hintH + 14);
            return c;
        };
        int c = row(Tr("ENH_MOVEDESC"), "movedesc",
                    Tr("ENH_MOVEDESC_HINT"),
                    Port_Enh_MoveDescriptionsEnabled() != 0);
        if (c >= 0) {
            Port_Enh_SetMoveDescriptionsEnabled(c == 0);
        }
        c = row(Tr("ENH_QUEUE"), "queue",
                Tr("ENH_QUEUE_HINT"),
                Port_Enh_OrderQueueEnabled() != 0);
        if (c >= 0) {
            Port_Enh_SetOrderQueueEnabled(c == 0);
        }
        c = row(Tr("ENH_BARS"), "bars",
                Tr("ENH_BARS_HINT"),
                Port_Enh_SummaryBarsEnabled() != 0);
        if (c >= 0) {
            Port_Enh_SetSummaryBarsEnabled(c == 0);
        }
        c = row(Tr("ENH_MEMORY"), "memory",
                Tr("ENH_MEMORY_HINT"),
                Port_Enh_TrainerMemoryEnabled() != 0);
        if (c >= 0) {
            Port_Enh_SetTrainerMemoryEnabled(c == 0);
        }
        c = row(Tr("ENH_A2D"), "a2d",
                Tr("ENH_A2D_HINT"),
                Port_Enh_AnalogToDigitalEnabled() != 0);
        if (c >= 0) {
            Port_Enh_SetAnalogToDigitalEnabled(c == 0);
        }
        {
            Text(lx, ry + 5, Tr("ENH_COMBO"), gFonts.body, Theme::text, cx - lx - 8);
            c = Choice("combo", { Tr("MODE_OFF"), Tr("ENH_COMBO_MAP"), Tr("ENH_COMBO_GUARD") }, Port_Enh_ComboMode(), cx, ry, 96, 480);
            if (c >= 0) Port_Enh_SetComboMode(c);
            ry += std::max(64.0f, 33 + Hint(lx, ry + 33, w - 40, Tr("ENH_COMBO_HINT")) + 15);
        }
        c = row(Tr("ENH_RENTALNAV"), "rentalnav",
                Tr("ENH_RENTALNAV_HINT"),
                Port_Enh_BetterRentalNavigationEnabled() != 0);
        if (c >= 0) {
            Port_Enh_SetBetterRentalNavigationEnabled(c == 0);
        }
        return ry;
    }

    // Enhancements > Gameplay: this game's own battles (hippodrome-utils docs/specs/game_specific/1): Harder vs Mewtwo
    // (HARDER_VS_MEWTWO.md; its labels are the spec's) and the rival fix (RIVAL_BUG_FIX.md); Continues in GLC
    // (docs/specs/CONTINUES_IN_GLC.md; its labels and description are the spec's); level adjustment
    // (docs/specs/LEVEL_ADJUSTMENT.md)
    float GameplayRows(float x, float y, float w) {
        const float lx = x + 14, cx = x + 190;
        float ry = y;
        {
            static const char* const kNow[PORT_MEWTWO_TIERS] = {
                "ENH_MEWTWO_0",
                "ENH_MEWTWO_1",
                "ENH_MEWTWO_2",
                "ENH_MEWTWO_3",
                "ENH_MEWTWO_4",
                "ENH_MEWTWO_5",
            };
            const int tier = Port_Enh_HarderMewtwo();
            Text(lx, ry + 5, Tr("ENH_MEWTWO"), gFonts.body, Theme::text, cx - lx - 8);
            const int c = Choice("mewtwo", { Tr("MODE_OFF"), Tr("CHOICE_EASY"), Tr("CHOICE_MEDIUM"), Tr("CHOICE_HARD"), Tr("CHOICE_LUNATIC"), Tr("CHOICE_KAIZO") }, tier, cx, ry, 80, x + w - 24 - cx);
            if (c >= 0) Port_Enh_SetHarderMewtwo(c);
            const float hintH = Hint(lx, ry + 33, w - 40,
                                     Tr("ENH_MEWTWO_HINT", { Tr(kNow[tier >= 0 && tier < PORT_MEWTWO_TIERS ? tier : 0]) }));
            ry += std::max(70.0f, 33 + hintH + 15);
        }
        {
            Text(lx, ry + 5, Tr("ENH_RIVAL"), gFonts.body, Theme::text, cx - lx - 8);
            const int c = Choice("rival", OnOff(), Port_Enh_RivalFixEnabled() != 0 ? 0 : 1, cx, ry, 64, 300);
            if (c >= 0) Port_Enh_SetRivalFixEnabled(c == 0);
            ry += 33 + Hint(lx, ry + 33, w - 40, Tr("ENH_RIVAL_HINT")) + 15;
        }
        {
            const int mode = Port_Enh_GlcContinues();
            Text(lx, ry + 5, Tr("ENH_GLC"), gFonts.body, Theme::text, cx - lx - 8);
            const int c = Choice("glc", { Tr("MODE_OFF"), Tr("MODE_ON"), Tr("ENH_GLC_CUP") }, mode, cx, ry, 64, 300);
            if (c >= 0) Port_Enh_SetGlcContinues(c); // the choices are PORT_GLC_OFF, _ON and _CUP in order
            const float hintH = Hint(lx, ry + 33, w - 40, Tr("ENH_GLC_HINT"));
            ry += std::max(80.0f, 33 + hintH + 15);
        }
        {
            Text(lx, ry + 5, Tr("ENH_LEVEL"), gFonts.body, Theme::text, cx - lx - 8);
            const int c = Choice("level", OnOff(), Port_Enh_LevelAdjustmentEnabled() != 0 ? 0 : 1, cx, ry, 64, 300);
            if (c >= 0) Port_Enh_SetLevelAdjustmentEnabled(c == 0);
            ry += 33 + Hint(lx, ry + 33, w - 40, Tr("ENH_LEVEL_HINT")) + 15;
        }
        return ry;
    }

    // Enhancements > Aesthetics: how the Pokémon look
    float AestheticsRows(float x, float y, float w) {
        const float lx = x + 14, cx = x + 190;
        float ry = y;
        int c;
        {
            // three wider choices: the hint goes under them
            static const int kModes[3] = { PORT_HUE_RESTRICTED, PORT_HUE_UNRESTRICTED, PORT_HUE_OFF };
            const int mode = Port_Enh_HueChoiceMode();
            int chosen = 2;
            for (int i = 0; i < 3; i++) {
                if (kModes[i] == mode) chosen = i;
            }
            Text(lx, ry + 5, Tr("ENH_HUE"), gFonts.body, Theme::text, cx - lx - 8);
            c = Choice("hue", { Tr("ENH_HUE_RESTRICTED"), Tr("ENH_HUE_UNRESTRICTED"), Tr("MODE_OFF") }, chosen, cx, ry, 96, 480);
            ry += std::max(64.0f, 33 + Hint(lx, ry + 33, w - 40, Tr("ENH_HUE_HINT")) + 15);
            if (c >= 0) Port_Enh_SetHueChoiceMode(kModes[c]);
        }
        {
            Text(lx, ry + 5, Tr("ENH_REPLAY_HUES"), gFonts.body, Theme::text, cx - lx - 8);
            c = Choice("replay-hues", { Tr("MODE_OFF"), Tr("ENH_REPLAY_HUES_PLAIN"), Tr("ENH_REPLAY_HUES_ALL") },
                       Port_Enh_ReplayHuesMode(), cx, ry, 96, 480); // the choices in the order of their values
            ry += std::max(64.0f, 33 + Hint(lx, ry + 33, w - 40, Tr("ENH_REPLAY_HUES_HINT")) + 15);
            if (c >= 0) Port_Enh_SetReplayHuesMode(c);
        }
        {
            Text(lx, ry + 5, Tr("ENH_COMBO_GLYPHS"), gFonts.body, Theme::text, cx - lx - 8);
            c = Choice("combo-glyphs", { Tr("ENH_COMBO_GLYPHS_C"), "Nintendo", "Xbox", "PlayStation" },
                       Port_Enh_ComboGlyphs(), cx, ry, 96, 480); // the choices in the order of their values
            ry += std::max(64.0f, 33 + Hint(lx, ry + 33, w - 40, Tr("ENH_COMBO_GLYPHS_HINT")) + 15);
            if (c >= 0) Port_Enh_SetComboGlyphs(c);
        }
        return ry;
    }

    // the ROM in State::extraRoms used for kind (-1: none)
    int ExtraRomIndex(Port::ExtraRomKind kind) {
        std::vector<PortRomVersion> versions;
        for (const std::string& path : mState->extraRoms) {
            versions.push_back(path.empty() ? PORT_ROM_VERSION_COUNT : ExtraRomVersionOf(path));
        }
        return Port::ChooseExtraRom(kind, versions);
    }

    // the game will have the Nintendo Cups: the Japanese ROM is beside the chosen one
    bool HasNintendoCups() {
        CheckRom(mState->rom);
        std::vector<PortRomVersion> extras;
        for (Port::ExtraRomKind kind : Port::ExtraRomKindsFor(sCheckedRomVersion)) {
            const int used = ExtraRomIndex(kind);
            if (used >= 0) extras.push_back(ExtraRomVersionOf(mState->extraRoms[used]));
        }
        return Port::RestoredChoicesFor(sCheckedRomVersion, extras).nintendoCup;
    }

    // Puts path in the place of every ROM of that kind ("" removes them). The ones only another loaded ROM takes stay,
    // for when that ROM is loaded again, while there is room.
    void SetExtraRom(Port::ExtraRomKind kind, const std::string& path) {
        auto& roms = mState->extraRoms;
        for (int i; (i = ExtraRomIndex(kind)) >= 0;) roms[i].clear();
        mChanged = true;
        if (path.empty()) return;
        auto usable = [&](const std::string& rom) {
            CheckRom(mState->rom);
            for (Port::ExtraRomKind k : Port::ExtraRomKindsFor(sCheckedRomVersion)) {
                if (Port::ExtraRomFits(k, ExtraRomVersionOf(rom))) return true;
            }
            return false;
        };
        auto place = std::find(roms.begin(), roms.end(), "");
        if (place == roms.end()) place = std::find_if_not(roms.begin(), roms.end(), usable);
        if (place != roms.end()) *place = path;
    }

    // Enhancements > Restored content (RESTORED_CONTENT.md, restored_content.cpp): the other Stadium releases that have
    // what the ROM lacks (one, or two beside USA 1.0 and a French, German, Spanish or Italian ROM), and the choices they
    // make possible (each shown only when both versions of it are there)
    float RestoredRows(float x, float y, float w) {
        State& s = *mState;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float lx = x + 14, cx = x + 190, tx = x + 420;
        float ry = y;
        Text(lx, ry, Tr("RESTORED_HINT"), gFonts.small, Theme::dim, w - 40);
        ry += 24;
        CheckRom(s.rom);
        const PortRomVersion loaded = sCheckedRomVersion;
        if (loaded == PORT_ROM_VERSION_COUNT) { // which ones are needed depends on it
            return ry + Hint(lx, ry + 4, w - 40, Tr("RESTORED_ROM_FIRST")) + 14;
        }

        struct Row {
            Port::ExtraRomKind kind;
            std::string path;
            PortRomVersion version = PORT_ROM_VERSION_COUNT;
            bool fits = false;
        };
        std::vector<Row> rows;
        std::vector<PortRomVersion> extras; // the ones in use
        for (Port::ExtraRomKind kind : Port::ExtraRomKindsFor(loaded)) {
            std::string& picked = mExtraPicks[(int)kind];
            if (!picked.empty() && Port::ExtraRomFits(kind, ExtraRomVersionOf(picked))) {
                SetExtraRom(kind, picked);
                picked.clear();
            }
            Row row{ kind };
            const int used = ExtraRomIndex(kind);
            if (used >= 0) extras.push_back(ExtraRomVersionOf(s.extraRoms[used]));
            // a file that does not fit is shown until another is picked, but not kept
            if (!picked.empty()) row.path = picked;
            else if (used >= 0) row.path = s.extraRoms[used];
            if (!row.path.empty()) row.version = ExtraRomVersionOf(row.path);
            row.fits = Port::ExtraRomFits(kind, row.version);
            rows.push_back(row);
        }
        // the statuses line up after the longest file name
        float sx = tx;
        for (const Row& row : rows) {
            if (!row.path.empty()) sx = std::max(sx, cx + 16 + TextWidth(FileName(row.path), gFonts.body));
        }
        for (const Row& row : rows) {
            const char* label = row.kind == Port::ExtraRomKind::Japanese ? "RESTORED_ROM_JAPANESE"
                                : row.kind == Port::ExtraRomKind::LaterWestern ? "RESTORED_ROM_LATER"
                                : row.kind == Port::ExtraRomKind::English ? "RESTORED_ROM_ENGLISH"
                                : row.kind == Port::ExtraRomKind::Western ? "RESTORED_ROM_WESTERN"
                                                                          : "RESTORED_ROM_ORIGINAL_OR_JAPANESE";
            ImGui::PushID((int)row.kind);
            Text(lx, ry + 5, Tr(label), gFonts.body, Theme::text, cx - lx - 8);
            Text(cx, ry + 5, row.path.empty() ? Tr("RESTORED_NONE") : FileName(row.path), gFonts.body,
                 row.path.empty() ? Theme::dim : Theme::text);
            if (!row.path.empty()) {
                const std::string name = ReleaseLabel(row.version);
                // ポケモンスタジアム２ goes here, and the file is another Japanese Stadium game
                const bool wrongStadium = Port::ExtraRomFits(row.kind, PORT_ROM_JP) &&
                                          row.version == PORT_ROM_VERSION_COUNT &&
                                          OtherStadiumFile(row.path) != Port::OtherStadium::None;
                Text(sx, ry + 6,
                     row.fits                                  ? name
                     : wrongStadium                            ? Tr("MSG_ROM_WRONG_STADIUM")
                     : row.version == PORT_ROM_VERSION_COUNT ? Tr("RESTORED_NOT_ACCEPTED")
                                                               : Tr("RESTORED_NOT_USED", { name }),
                     gFonts.small, row.fits ? Theme::green : Theme::red, x + w - 200 - sx);
            }
            std::string& picked = mExtraPicks[(int)row.kind];
            if (Button(row.path.empty() ? Tr("ADD") : Tr("CHANGE"), x + w - 190, ry, 84, 26)) {
                Pick(&picked, false, FileKind::Rom, row.path.empty() ? s.rom : row.path);
            }
            if (!row.path.empty() && Button(Tr("REMOVE"), x + w - 100, ry, 84, 26)) {
                if (!picked.empty()) picked.clear();
                else SetExtraRom(row.kind, "");
                mChanged = true;
            }
            ImGui::PopID();
            ry += 34;
        }
        const char* needs = loaded == PORT_ROM_US ? "RESTORED_NEEDS_USA_1_0"
                            : loaded == PORT_ROM_JP ? "RESTORED_NEEDS_JAPANESE"
                            : rows.size() > 1       ? "RESTORED_NEEDS_TRANSLATED"
                                                    : "RESTORED_NEEDS_ENGLISH";
        ry += 2 + Hint(lx, ry + 2, w - 40, Tr(needs)) + 14;
        dl->AddRectFilled(P(x, ry), P(x + w, ry + 1), Hex(Theme::cardBorder));
        ry += 12;
        const Port::RestoredContentChoices c = Port::RestoredChoicesFor(loaded, extras);
        Text(lx, ry + 5, Tr("RESTORED_GALLERY"), gFonts.body, Theme::text, cx - lx - 8);
        Text(cx, ry + 5,
             c.gallery                 ? Tr("RESTORED_AVAILABLE")
             : loaded == PORT_ROM_JP ? Tr("RESTORED_NOT_IN_JAPANESE")
                                       : Tr("RESTORED_NEED_ENGLISH"),
             gFonts.body,
             c.gallery ? Theme::green : Theme::dim, x + w - 24 - cx);
        ry += 34;
        Text(lx, ry + 5, Tr("RESTORED_CUPS"), gFonts.body, Theme::text, cx - lx - 8);
        Text(cx, ry + 5, c.nintendoCup ? Tr("RESTORED_AVAILABLE") : Tr("RESTORED_NEED_JAPANESE"), gFonts.body,
             c.nintendoCup ? Theme::green : Theme::dim, tx - cx - 14);
        Hint(tx, ry + 6, x + w - 24 - tx, Tr("RESTORED_CUPS_HINT"), 26);
        ry += 34;
        if (c.jynx) {
            const int color = Port_Enh_JynxColor();
            const bool original = color == PORT_JYNX_ROM ? c.jynxOriginalDefault : color == PORT_JYNX_ORIGINAL;
            Text(lx, ry + 5, Tr("RESTORED_JYNX"), gFonts.body, Theme::text, cx - lx - 8);
            const int ch = Choice("jynx", { Tr("ORIGINAL"), Tr("RESTORED_JYNX_PURPLE") }, original ? 0 : 1, cx, ry, 84, tx - cx - 10);
            Hint(tx, ry + 1, x + w - 24 - tx, Tr("RESTORED_JYNX_HINT"), 40);
            if (ch >= 0) Port_Enh_SetJynxColor(ch == 0 ? PORT_JYNX_ORIGINAL : PORT_JYNX_PURPLE);
            ry += 46;
        }
        if (c.nidoqueen) {
            const int anim = Port_Enh_NidoqueenAnimation();
            const bool japanese = anim == PORT_NIDOQUEEN_ROM ? c.nidoqueenJapaneseDefault : anim == PORT_NIDOQUEEN_JAPANESE;
            Text(lx, ry + 5, Tr("RESTORED_NIDOQUEEN"), gFonts.body, Theme::text, cx - lx - 8);
            const int ch = Choice("nidoqueen", { Tr("RESTORED_NIDOQUEEN_INTL"), Tr("RESTORED_NIDOQUEEN_JP") },
                                  japanese ? 1 : 0, cx, ry, 110, tx - cx - 10);
            Hint(tx, ry + 1, x + w - 24 - tx, Tr("RESTORED_NIDOQUEEN_HINT"), 40);
            if (ch >= 0) Port_Enh_SetNidoqueenAnimation(ch == 0 ? PORT_NIDOQUEEN_INTERNATIONAL : PORT_NIDOQUEEN_JAPANESE);
            ry += 46;
        }
        return ry;
    }

    // Enhancements > Stat Exp (STATEXP_DIFFICULTY): a column per group with Vanilla, the five presets and Custom; the
    // range in use, and once custom its two sliders and any error (a range with its maximum below its minimum stays
    // vanilla until it is fixed). Returns the design y under the taller column.
    float StatExpRows(float x, float y, float w) {
        y += 13 + Hint(x + 14, y, w - 40, Tr("STATEXP_HINT"));
        float bottom = y;
        static const char* const kNames[2] = { "STATEXP_RENTAL", "STATEXP_OPPONENT" };
        static const char* const kHints[2] = { "STATEXP_RENTAL_HINT", "STATEXP_OPPONENT_HINT" };
        const float colW = (w - 42) / 2;
        for (int g = 0; g < 2; g++) {
            const float cx = x + 14 + g * (colW + 14);
            const hu_se_side side = g == PORT_SE_RENTAL ? HU_SE_RENTAL : HU_SE_OPPONENT;
            float ry = y;
            hu_se_bounds r;
            Port_Enh_StatExpBounds(g, &r);
            Text(cx, ry + 5, Tr(kNames[g]), gFonts.body, Theme::text, colW);
            // (both columns' choices start on the same line)
            const float hintH = std::max(ParagraphHeight(colW - 10, Tr(kHints[0]), gFonts.small),
                                         ParagraphHeight(colW - 10, Tr(kHints[1]), gFonts.small));
            Hint(cx, ry + 26, colW - 10, Tr(kHints[g]));
            ry += std::max(62.0f, 26 + hintH + 14);
            ImGui::PushID(g);
            bool changed = false;
            // a bound: its seven modes in two rows (Vanilla Casual Easy Medium / Hard Kaizo Custom), the value of a
            // preset beside them, and a slider once it is Custom; a Minimum above the Maximum moves the other one
            auto bound = [&](const std::string& label, const char* id, hu_se_bound& b, bool is_min) {
                const float bx = cx + 84;
                Text(cx, ry + 5, label, gFonts.body, Theme::text, 80);
                ImGui::PushID(id);
                const int c1 = Choice("m1", { Tr("STATEXP_VANILLA"), Tr("CHOICE_CASUAL"), Tr("CHOICE_EASY"), Tr("CHOICE_MEDIUM") },
                                      b.mode <= HU_SE_MEDIUM ? b.mode : -1, bx, ry, 70);
                const int c2 = Choice("m2", { Tr("CHOICE_HARD"), Tr("CHOICE_KAIZO"), Tr("CUSTOM") },
                                      b.mode >= HU_SE_HARD ? b.mode - HU_SE_HARD : -1, bx, ry + 30, 70);
                bool bound_changed = false;
                if (c1 >= 0 || c2 >= 0) {
                    const uint8_t mode = (uint8_t)(c1 >= 0 ? c1 : HU_SE_HARD + c2);
                    if (mode == HU_SE_CUSTOM && b.mode != HU_SE_CUSTOM) {
                        uint16_t v; // Custom starts from the value the bound had
                        b.custom = hu_se_bound_value(&b, side, &v) ? v : (is_min ? 0 : 65535);
                    }
                    b.mode = mode;
                    bound_changed = true;
                }
                uint16_t v;
                if (b.mode != HU_SE_CUSTOM && hu_se_bound_value(&b, side, &v)) {
                    Text(bx + 4 * 74 + 6, ry + 5, std::to_string(v), gFonts.body, Theme::dim);
                }
                ry += 62;
                if (b.mode == HU_SE_CUSTOM) {
                    ImGui::SetCursorScreenPos(P(bx, ry));
                    ImGui::SetNextItemWidth((colW - 84) * mScale);
                    ImGui::PushStyleColor(ImGuiCol_SliderGrab, HexV(0x4C7BD9));
                    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, HexV(0x6E95E6));
                    int value = b.custom;
                    if (ImGui::SliderInt("##value", &value, 0, 65535, "%d", ImGuiSliderFlags_AlwaysClamp)) {
                        b.custom = (uint16_t)value;
                        bound_changed = true;
                    }
                    ImGui::PopStyleColor(2);
                    ry += 34;
                }
                ImGui::PopID();
                if (bound_changed) {
                    hu_se_bounds_fix(&r, side, is_min);
                    changed = true;
                }
            };
            bound(Tr("STATEXP_MIN"), "min", r.min, true);
            bound(Tr("STATEXP_MAX"), "max", r.max, false);
            uint16_t lo, hi;
            const bool has_lo = hu_se_bound_value(&r.min, side, &lo), has_hi = hu_se_bound_value(&r.max, side, &hi);
            std::string summary = Tr("STATEXP_OWN");
            if (has_lo && has_hi) {
                summary = Tr("STATEXP_RANGE", { std::to_string(lo), std::to_string(hi) });
            } else if (has_lo) {
                summary = Tr("STATEXP_AT_LEAST", { std::to_string(lo) });
            } else if (has_hi) {
                summary = Tr("STATEXP_AT_MOST", { std::to_string(hi) });
            }
            if (has_lo || has_hi) {
                summary += "\n" + Tr("STATEXP_RECALC");
            }
            bottom = std::max(bottom, ry + 2 + Hint(cx, ry + 2, colW - 10, summary) + 14);
            ImGui::PopID();
            if (changed) {
                Port_Enh_SetStatExpBounds(g, &r);
            }
        }
        return bottom;
    }

    // launcher > Sound: CVars gSound.*, handed to the audio paths at once (Port::ApplySoundSettings, sound_settings.h)
    void SoundPanel(float x, float y, float w, float h) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        Heading(x, y, w, Tr("SOUND_TITLE"), Tr("KEPT_HINT"), 90, 108);
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mSound = false;
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));
        bool changed = false;

        // volumes (left column)
        const float lx = x + 14, sx = x + 150, sw = 250;
        float ry = y + 60;
        auto volume = [&](const std::string& name, const char* cvar, const std::string& hint) {
            Text(lx, ry + 4, name, gFonts.body, Theme::text, sx - lx - 8);
            int v = std::clamp(CVarGetInteger(cvar, 100), 0, 100);
            ImGui::SetCursorScreenPos(P(sx, ry));
            ImGui::SetNextItemWidth(sw * mScale);
            ImGui::PushStyleColor(ImGuiCol_SliderGrab, HexV(0x4C7BD9));
            ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, HexV(0x6E95E6));
            const std::string id = std::string("##") + cvar;
            if (Handheld()) { // the D-pad cannot drag a slider: - and + in steps of 10
                ImGui::PopStyleColor(2);
                const auto set = [&](int nv) { nv = std::clamp(nv, 0, 100); if (nv != v) { CVarSetInteger(cvar, nv); changed = true; } };
                if (Button(("-" + id).c_str(), sx, ry, 34, 26)) set(v - 10);
                if (Button(("+" + id).c_str(), sx + sw - 34, ry, 34, 26)) set(v + 10);
                ImDrawList* d = ImGui::GetWindowDrawList();
                d->AddRectFilled(P(sx + 40, ry), P(sx + sw - 40, ry + 26), Hex(Theme::button), 5 * mScale);
                d->AddRectFilled(P(sx + 40, ry), P(sx + 40 + (sw - 80) * v / 100.0f, ry + 26), Hex(0x2C4C80), 5 * mScale);
                const std::string level = v == 0 ? Tr("SOUND_LEVEL_OFF") : std::to_string(v) + "%";
                Text(sx + sw / 2 - 14, ry + 5, level, gFonts.body);
                ry += 44;
                return;
            }
            if (ImGui::SliderInt(id.c_str(), &v, 0, 100, v == 0 ? Tr("SOUND_LEVEL_OFF").c_str() : "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
                CVarSetInteger(cvar, v);
                changed = true;
            }
            ImGui::PopStyleColor(2);
            Tip(hint);
            ry += 44;
        };
        volume(Tr("SOUND_MASTER"), "gSound.Master", Tr("SOUND_MASTER_TIP"));
        volume(Tr("SOUND_MUSIC"), "gSound.Music", Tr("SOUND_MUSIC_TIP"));
        volume(Tr("SOUND_EFFECTS"), "gSound.Effects", Tr("SOUND_EFFECTS_TIP"));
        volume(Tr("SOUND_VOICES"), "gSound.Voices", Tr("SOUND_VOICES_TIP"));
        volume(Tr("SOUND_GAME_BOY"), "gSound.GameBoy", Tr("SOUND_GAME_BOY_TIP"));

        // switches (right column)
        const float cx = x + 470, ox = x + 640;
        float oy = y + 60;
        auto option = [&](const std::string& name, const std::string& hint, const char* id, const std::vector<std::string>& labels,
                          int chosen, float bw) {
            Text(cx, oy + 5, name, gFonts.body, Theme::text, ox - cx - 8);
            const int c = Choice(id, labels, chosen, ox, oy, bw, x + w - 14 - ox);
            Hint(cx, oy + 30, x + w - 14 - cx, hint, 38);
            oy += 74;
            return c;
        };
        {
            const int c = option(Tr("SOUND"), Tr("SOUND_ON_HINT"), "snd-on", OnOff(),
                                 CVarGetInteger("gSound.On", 1) != 0 ? 0 : 1, 64);
            if (c >= 0) {
                CVarSetInteger("gSound.On", c == 0 ? 1 : 0);
                changed = true;
            }
        }
        {
            const int c = option(Tr("SOUND_BACKGROUND"), Tr("SOUND_BACKGROUND_HINT"), "snd-bg",
                                 { Tr("SOUND_BACKGROUND_PLAY"), Tr("SOUND_BACKGROUND_MUTE") }, CVarGetInteger("gSound.MuteInBackground", 0) != 0 ? 1 : 0, 64);
            if (c >= 0) {
                CVarSetInteger("gSound.MuteInBackground", c);
                changed = true;
            }
        }
        {
            const int c = option(Tr("SOUND_DELAY"), Tr("SOUND_DELAY_HINT"),
                                 "snd-delay", { Tr("SOUND_DELAY_SHORT"), Tr("SOUND_DELAY_NORMAL"), Tr("SOUND_DELAY_LONG") }, std::array<int, 3>{ 1, 0, 2 }[std::clamp(
                                                                               CVarGetInteger("gSound.Delay", 0), 0, 2)],
                                 72);
            if (c >= 0) {
                CVarSetInteger("gSound.Delay", std::array<int, 3>{ 1, 0, 2 }[c]); // buttons: short, normal, long
                changed = true;
            }
        }

        // defaults
        const float by = y + h - 40;
        dl->AddRectFilled(P(x, by - 8), P(x + w, by - 7), Hex(Theme::cardBorder));
        if (Button(Tr("SOUND_DEFAULTS"), lx, by, 90, 28)) {
            for (const char* cvar : { "gSound.Master", "gSound.Music", "gSound.Effects", "gSound.Voices", "gSound.GameBoy" }) {
                CVarSetInteger(cvar, 100);
            }
            CVarSetInteger("gSound.On", 1);
            CVarSetInteger("gSound.MuteInBackground", 0);
            CVarSetInteger("gSound.Delay", 0);
            changed = true;
        }
        Text(lx + 104, by + 7, Tr("SOUND_STEREO_NOTE"), gFonts.small, Theme::dim, w - 104 - 28);
        if (changed) {
            Port::ApplySoundSettings();
            CVarSave();
        }
    }

    // Cheats (cheats.h, GitHub issue #203, as in Plethron): battle cheats ticked per player, GameShark codes per Transfer
    // Pak. All off by default; kept as port settings (gCheats.*), never in the N64 save. Shown in place of the player
    // cards.
    void CheatsPanel(float x, float y, float w, float h) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card), 8 * mScale);
        dl->AddRect(P(x, y), P(x + w, y + h), Hex(Theme::cardBorder), 8 * mScale);
        Heading(x, y, w, Tr("CHEATS_TITLE"), Tr("CHEATS_HINT"), 90, 208);
        if (!mCheatsLoaded) {
            for (int p = 0; p < 4; p++) {
                const char* codes = CVarGetString(Port::GbCheatKey(p).c_str(), "");
                snprintf(mGbCodes[p].data(), mGbCodes[p].size(), "%s", codes != nullptr ? codes : "");
            }
            mCheatsLoaded = true;
        }
        bool changed = false;
        if (Button(Tr("CHEATS_ALL_OFF"), x + w - 208, y + 9, 94, 26)) {
            Port::ClearCheats();
            for (auto& codes : mGbCodes) codes[0] = '\0';
            changed = true;
        }
        if (Button(Tr("DONE"), x + w - 108, y + 9, 94, 26)) {
            mCheats = false;
            mCheatsLoaded = false;
        }
        dl->AddRectFilled(P(x, y + 44), P(x + w, y + 45), Hex(Theme::cardBorder));

        // battle cheats (left): one row per cheat, a box per player
        const float lx = x + 14, cx = x + 268;
        Text(lx, y + 56, Tr("CHEATS_BATTLES"), gFonts.body, Theme::text, cx - lx - 8);
        for (int p = 0; p < 4; p++) {
            Text(cx + p * 44 + 2, y + 58, std::to_string(p + 1) + "P", gFonts.small, Theme::dim);
        }
        float ry = y + 80;
        for (int c = 0; c < PORT_CHEAT_COUNT; c++) {
            const Port::CheatInfo& info = Port::Cheat(c);
            const std::string key = std::string("gCheats.") + info.key;
            const std::string name = Tr(("CHEAT_" + std::string(info.key)).c_str());
            Text(lx, ry + 4, name, gFonts.body, Theme::text, cx - lx - 8);
            ImGui::SetCursorScreenPos(P(lx, ry));
            ImGui::InvisibleButton((key + "##tip").c_str(), ImVec2(240 * mScale, 26 * mScale));
            Tip(Tr(("CHEAT_" + std::string(info.key) + "_HINT").c_str()));
            int mask = CVarGetInteger(key.c_str(), 0);
            for (int p = 0; p < 4; p++) {
                bool on = (mask >> p) & 1;
                const std::string id = "##" + key + std::to_string(p);
                if (Check(id.c_str(), &on, cx + p * 44, ry)) {
                    mask = on ? (mask | (1 << p)) : (mask & ~(1 << p));
                    if (mask != 0) CVarSetInteger(key.c_str(), mask);
                    else CVarClear(key.c_str());
                    changed = true;
                }
                Tip(Tr("CHEATS_FOR_PLAYER", { name, std::to_string(p + 1) }));
            }
            ry += 27;
        }
        Text(lx, ry + 6, Tr("CHEATS_PLAYERS_NOTE"), gFonts.small,
             Theme::dim, 520 - 14 - 24);

        // Game Boy cheats (right): GameShark codes per Transfer Pak
        const float gx = x + 520, gw = w - 520 - 14;
        dl->AddRectFilled(P(gx - 14, y + 52), P(gx - 13, y + h - 12), Hex(Theme::cardBorder));
        Text(gx, y + 56, Tr("CHEATS_GB"), gFonts.body, Theme::text, gw);
        float gy = y + 82;
        for (int p = 0; p < 4; p++) {
            std::vector<std::string> errors;
            const auto codes = Port::ParseGbCheats(mGbCodes[p].data(), &errors);
            Text(gx, gy + 4, Tr("CHEATS_PAK", { std::to_string(p + 1) }), gFonts.body, Theme::text, 52);
            ImGui::SetCursorScreenPos(P(gx + 56, gy));
            ImGui::SetNextItemWidth((gw - 56) * mScale);
            if (gFonts.body != nullptr) ImGui::PushFont(gFonts.body);
            ImGui::SetWindowFontScale(mScale);
            const std::string id = "##gbcodes" + std::to_string(p);
            if (ImGui::InputTextWithHint(id.c_str(), Tr("CHEATS_CODES_HINT").c_str(), mGbCodes[p].data(), mGbCodes[p].size(),
                                         ImGuiInputTextFlags_CharsUppercase)) {
                if (mGbCodes[p][0] != '\0') CVarSetString(Port::GbCheatKey(p).c_str(), mGbCodes[p].data());
                else CVarClear(Port::GbCheatKey(p).c_str());
                changed = true;
            }
            ImGui::SetWindowFontScale(1.0f);
            if (gFonts.body != nullptr) ImGui::PopFont();
            NavItem();
            std::string status;
            uint32_t color = Theme::dim;
            if (!errors.empty()) {
                status = Tr("CHEATS_CODES_BAD", { errors[0] + (errors.size() > 1 ? " (+" + std::to_string(errors.size() - 1) + ")" : "") });
                color = Theme::red;
            } else if (!codes.empty()) {
                status = Tr(codes.size() == 1 ? "CHEATS_CODES_ONE" : "CHEATS_CODES_MANY",
                            { std::to_string(p + 1), std::to_string(codes.size()) });
            }
            if (!status.empty()) Text(gx + 56, gy + 30, status, gFonts.small, color, gw - 56);
            gy += 52;
        }
        Paragraph(gx, gy + 2, gw, Tr("CHEATS_GB_WARNING"), gFonts.small, Theme::red, y + h - 8 - gy);
        if (changed) CVarSave();
    }

    void BottomBar(float x, float y, float w, float h) {
        State& s = *mState;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(P(x, y), P(x + w, y + h), Hex(Theme::card));
        dl->AddRectFilled(P(x, y), P(x + w, y + 1), Hex(Theme::cardBorder));
        Image("n64", x + 24, y + 20, 124, 80);

        std::string romError = CheckRom(s.rom);
        if (romError.empty()) { // (the release's name is longer in some languages: the status goes after it)
            const std::string label = RomLabel();
            const float sx = x + std::max(406.0f, 168 + std::min(TextWidth(label, gFonts.game), 290.0f) + 14);
            Text(x + 168, y + 22, label, gFonts.game, Theme::text, 290);
            dl->AddCircleFilled(P(sx, y + 33), 4 * mScale, Hex(Theme::green));
            Text(sx + 8, y + 26, Tr("ROM_OK"), gFonts.body, Theme::green);
        } else {
            Text(x + 168, y + 22, s.rom.empty() ? Tr("NO_STADIUM_ROM") : FileName(s.rom), gFonts.game, Theme::text, 230);
            dl->AddCircleFilled(P(x + 406, y + 33), 4 * mScale, Hex(Theme::red));
            Text(x + 414, y + 26, romError, gFonts.body, Theme::red, 716 - 414 - 8);
        }
        if (Button(s.rom.empty() ? Tr("LOAD_ROM") : Tr("CHANGE"), x + 164, y + 56, 76, 26)) {
            Pick(&s.rom, false, FileKind::Rom);
        }
        Text(x + 250, y + 61, Shortened(Tr("SAVE_FILE", { FileName(s.Save()) }), 192, gFonts.small), gFonts.small, Theme::dim);
        if (Button(Tr("IMPORT_SAVE"), x + 450, y + 56, 100, 26)) {
            Pick(&s.Save(), false, FileKind::Save, s.Save(), true, SaveKind(s));
        }
        Tip(Tr("IMPORT_SAVE_TIP"));
        if (s.debug) {
            static bool sTestClicked = false; // test hook: PORT_LAUNCHER_TEST_SAVE_EDITOR=1 clicks it once
            if (Button(Tr("SAVE_EDITOR"), x + 556, y + 56, 96, 26) ||
                (!sTestClicked && getenv("PORT_LAUNCHER_TEST_SAVE_EDITOR") != nullptr && (sTestClicked = true))) {
                OpenSaveEditor(s);
                if (getenv("PORT_LAUNCHER_TEST_SAVE_EDITOR") != nullptr) {
                    fprintf(stderr, "[launcher] save editor: %s\n", gSaveEditor.IsOpen() ? "open" : gEditorStatus.c_str());
                }
            }
        }
        // cheats (Debug, beside Save editor; also whenever one is set, so a cheat is never on unseen): the cheats panel
        const bool cheatsSet = Port::AnyCheatSet();
        if (s.debug || cheatsSet) {
            const uint32_t on = cheatsSet ? 0x8A5A12 : Theme::button; // amber while a cheat is set
            if (ColorButton(mCheats ? Tr("PLAYERS") : Tr("CHEATS"), x + 658, y + 56, 64, 26, mCheats ? Theme::button : on,
                            mCheats || !cheatsSet ? Theme::buttonHover : 0xA06A1A)) {
                mCheats = !mCheats;
                mGraphics = mControls = mLanguage = mTools = mSound = false;
                mEnhancements = false;
            }
            Tip(cheatsSet ? Tr("CHEATS_ON_TIP")
                                            : Tr("CHEATS_OFF_TIP"));
        }
        if (s.debug && !gEditorStatus.empty()) {
            Hint(x + 728, y + 56, 122, gEditorStatus, 26);
        }
        Check(Tr("DEBUG"), &s.debug, x + 164, y + 88, 66);
        if (Button(mSound ? Tr("PLAYERS") : Tr("SOUND"), x + 234, y + 86, 96, 26)) {
            mSound = !mSound;
            mGraphics = mControls = mLanguage = mTools = mCheats = false;
            mEnhancements = false;
        }
        Tip(Tr("SOUND_TIP"));
        if (Button(mGraphics ? Tr("PLAYERS") : Tr("GRAPHICS"), x + 340, y + 86, 100, 26)) {
            mGraphics = !mGraphics;
            mEnhancements = false;
            mControls = mLanguage = mTools = mSound = mCheats = false;
        }
        Tip(Tr("GRAPHICS_TIP"));
        if (Button(mControls ? Tr("PLAYERS") : Tr("CONTROLS"), x + 450, y + 86, 100, 26)) {
            mControls = !mControls;
            mGraphics = mLanguage = mTools = mSound = mCheats = false;
            mEnhancements = false;
        }
        if (Button(mEnhancements ? Tr("PLAYERS") : Tr("ENHANCEMENTS"), x + 560, y + 86, 124, 26)) {
            const bool open = !mEnhancements;
            mEnhancements = open;
            mGraphics = mControls = mLanguage = mTools = mSound = mCheats = false;
        }
        Tip(Tr("ENHANCEMENTS_TIP"));
        // the game picture's shape (the rest of the window gets black bars)
        Text(x + 698, y + 91, Tr("SCREEN"), gFonts.small, Theme::dim, 44);
        for (int a = 0; a < 2; a++) {
            const bool on = s.aspect == a;
            if (ColorButton(a == 0 ? "4:3" : "16:9", x + 744 + a * 56, y + 86, 52, 26, on ? 0x23406B : Theme::button,
                            on ? 0x23406B : Theme::buttonHover)) {
                s.aspect = a;
                mChanged = true;
            }
            Tip(a == 0 ? Tr("ASPECT_43_TIP") : Tr("ASPECT_169_TIP"));
        }

        // the renderer (from the next start): cycles through the ones this build has
        {
            const int active = ActiveRenderer();
            const bool pending = s.renderer != active;
            const std::string label = Tr("RENDERER", { RendererName(s.renderer) });
            if (ColorButton(label, x + 716, y + 16, 128, 24, pending ? 0x23406B : Theme::button,
                            pending ? 0x23406B : Theme::buttonHover)) {
                const std::vector<int> ids = Renderers();
                auto it = std::find(ids.begin(), ids.end(), s.renderer);
                s.renderer = it == ids.end() || it + 1 == ids.end() ? ids.front() : *(it + 1);
                mChanged = true;
            }
            if (ImGui::IsItemHovered()) {
                std::string tip = Tr("RENDERER_TIP");
                if (mRendererFailed != 0 && s.renderer == mRendererFailed) {
                    tip = Tr("RENDERER_FAILED_TIP", { RendererName(mRendererFailed), RendererName(active) });
                } else if (pending) {
                    tip += "\n" + Tr("RENDERER_NOW", { RendererName(active) });
                }
                Tip(tip);
            }
            if (pending) {
                Text(x + 716, y + 43, Tr("RENDERER_ACTIVE", { RendererName(active) }), gFonts.small, Theme::dim, 132);
                if (mRendererFailed == s.renderer) {
                    Text(x + 716, y + 63, Tr("RENDERER_UNAVAILABLE"), gFonts.small, Theme::dim, 132);
                }
#ifdef _WIN32
                if (mRendererFailed != s.renderer &&
                    Button(Tr("RESTART_APPLY"), x + 716, y + 60, 128, 22, gFonts.small)) {
                    *mRestart = true;
                }
#endif
            }
        }

        // PLAY: green, rounded, white border
        ImGui::BeginDisabled(!romError.empty());
        ImGui::PushStyleColor(ImGuiCol_Button, HexV(Theme::green));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(Hex(0x37B24D)));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(Hex(0x268A39)));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8 * mScale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2 * mScale);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 0.85f));
        if (Button(Tr("PLAY"), x + w - 206, y + 12, 182, 66, gFonts.play)) {
            RequestPlay(s);
        }
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(2);
        ImGui::EndDisabled();
        Check(Tr("AUTO_PLAY"), &s.autoPlay, x + w - 158, y + 86, 150);
        Tip(Tr("AUTO_PLAY_TIP"));
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) && romError.empty() && !mControls && !mTools && !mGraphics && !mSound && !mEnhancements && !mCheats && !mLanguage) {
            RequestPlay(s);
        }
        (void)mQuit;
    }

    // ---- handheld layout ----

    // The last ImGui item as a gamepad focus target: true when it has the focus and A was pressed this frame.
    bool NavItem() {
        if (!Handheld()) {
            return false;
        }
        const int index = (int)mNavItems.size();
        mNavItems.push_back({ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() });
        if (index != mFocus || mCapture >= 0) {
            return false;
        }
        if ((ImGui::GetCurrentWindow()->Flags & ImGuiWindowFlags_ChildWindow) && !ImGui::IsItemVisible())
            ImGui::SetScrollHereY(0.5f);
        ScrollToItem(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const float pad = 3 * mScale;
        ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x - pad, a.y - pad), ImVec2(b.x + pad, b.y + pad),
                                            Hex(Theme::players[0]), 8 * mScale, 0, 3 * mScale);
        return mNavAccept;
    }

    // Moves the focus to the nearest item in the pressed direction (last frame's item rectangles); presses repeat
    // while held. A presses the focused item (NavItem), B leaves the page.
    void NavBeginFrame() {
        NavInput in = ReadNavInput();
        auto edge = [](bool now, bool& was) {
            bool pressed = now && !was;
            was = now;
            return pressed;
        };
        mNavAccept = edge(in.accept, mWasAccept) && mCapture < 0;
        mNavBack = edge(in.back, mWasBack) && mCapture < 0;
        int dx = in.left ? -1 : in.right ? 1 : 0, dy = in.up ? -1 : in.down ? 1 : 0;
        auto now = std::chrono::steady_clock::now();
        bool move = false;
        if (dx != 0 || dy != 0) {
            if (dx != mHeldDx || dy != mHeldDy) {
                move = true;
                mRepeatAt = now + std::chrono::milliseconds(400);
            } else if (now >= mRepeatAt) {
                move = true;
                mRepeatAt = now + std::chrono::milliseconds(130);
            }
        }
        mHeldDx = dx;
        mHeldDy = dy;
        if (mFocusReset) { // no focus this frame; NavEndFrame picks the default the new view named
            mFocusReset = false;
            mFocus = -1;
            mNavPrev.clear();
            move = false;
        }
        if (mNavPrev.empty()) {
            mFocus = -1; // (the page's items are not known before its first frame)
        } else if (mFocus < 0 || mFocus >= (int)mNavPrev.size()) {
            mFocus = mDefaultFocus;
        }
        if (move && mCapture < 0 && mFocus >= 0 && mFocus < (int)mNavPrev.size()) {
            auto center = [](const NavRect& r) { return ImVec2((r.min.x + r.max.x) / 2, (r.min.y + r.max.y) / 2); };
            ImVec2 c = center(mNavPrev[mFocus]);
            float best = 1e30f;
            int bestIndex = -1;
            for (int i = 0; i < (int)mNavPrev.size(); i++) {
                ImVec2 o = center(mNavPrev[i]);
                float along = dx != 0 ? (o.x - c.x) * dx : (o.y - c.y) * dy;
                float across = dx != 0 ? std::fabs(o.y - c.y) : std::fabs(o.x - c.x);
                if (i == mFocus || along <= 1.0f) {
                    continue;
                }
                float score = along + 2.0f * across; // straight ahead first
                if (score < best) {
                    best = score;
                    bestIndex = i;
                }
            }
            if (bestIndex >= 0) {
                mFocus = bestIndex;
            }
        }
        mNavItems.clear();
    }

    void NavEndFrame() {
        mNavPrev = mNavItems;
        if (mFocus < 0 && !mNavPrev.empty()) {
            mFocus = mDefaultFocus;
        }
    }

    void GoToPage(int page) {
        mPage = page;
        mControls = page == kPageControls;
        mGraphics = page == kPageGraphics;
        mSound = page == kPageSound;
        mCheats = page == kPageCheats;
        mLanguage = page == kPageLanguage;
        mFocusReset = true; // the page's default item (this frame still draws the page before it)
    }

    void DrawHandheld() {
        NavBeginFrame();
        Tools();
        LanguageButton();
        if (mNavBack && mPage != kPageHome) {
            mTools = false;
            GoToPage(kPageHome);
            mNavBack = false;
        }
        if ((mPage == kPageControls && !mControls) || (mPage == kPageGraphics && !mGraphics) ||
            (mPage == kPageSound && !mSound) || (mPage == kPageCheats && !mCheats)) { // the panel's Done button
            GoToPage(kPageHome);
        }
        if (mPage == kPageSaveEditor) {
            if (mNavBack) { // B: out of a picker or the Pokémon dialog first, then close (asking about unsaved edits)
                gSaveEditor.Back();
                mNavBack = false;
            }
            if (!gSaveEditor.IsOpen()) {
                GoToPage(kPageHome);
            }
        } else if (gSaveEditor.IsOpen()) { // opened from a Transfer Pak card
            GoToPage(kPageSaveEditor);
            mFocusReset = true;
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        Text(24, 14, "stadion", gFonts.title);
        const std::string pageName = mPage == kPageTransferPak ? Tr("HANDHELD_PAK") : mPage == kPageControls ? Tr("CONTROLS")
                               : mPage == kPageGraphics ? Tr("GRAPHICS") : mPage == kPageSound ? Tr("SOUND")
                               : mPage == kPageTools ? Tr("TOOLS") : mPage == kPageSaveEditor ? Tr("SAVE_EDITOR")
                               : mPage == kPageCheats ? Tr("CHEATS")
                               : mPage == kPageLanguage ? Tr("LANGUAGE") : "";
        Text(220, 17, pageName, gFonts.body, Theme::dim);
        dl->AddRectFilled(P(0, 50), P(DesignW(), 51), Hex(Theme::cardBorder));

        if (mPage == kPageSaveEditor) {
            mDefaultFocus = 0; // (the editor names its own: the current section)
            EditorPanel(16, 62, DesignW() - 32, 438);
        } else if (mPage == kPageLanguage) {
            LanguagePanel(16, 62, DesignW() - 32, 366); // (it names the language in use as the default focus)
            if (Button(Tr("BACK"), 16, 444, 160, 48, gFonts.game)) {
                GoToPage(kPageHome);
            }
        } else if (mPage == kPageTools) {
            ToolsPanel(16, 62, DesignW() - 32, 430);
            mDefaultFocus = 3; // Check again (0, 1: the header's Files & help and Language, 2: Done)
        } else if (mPage == kPageTransferPak) {
            for (int i = 0; i < 4; i++) {
                PlayerCard(i, 16 + i * (222 + 14), 62, 222, 366);
            }
            mDefaultFocus = 2; // the first card (0, 1: the header's Files & help and Language)
            if (Button(Tr("BACK"), 16, 444, 160, 48, gFonts.game)) {
                GoToPage(kPageHome);
            }
        } else if (mPage == kPageGraphics || mPage == kPageSound) {
            if (mPage == kPageGraphics) GraphicsPanel(16, 62, DesignW() - 32, 366);
            else SoundPanel(16, 62, DesignW() - 32, 366);
            mDefaultFocus = 3; // the first setting (0, 1: the header's Files & help and Language, 2: Done)
            if (Button(Tr("BACK"), 16, 444, 160, 48, gFonts.game)) {
                GoToPage(kPageHome);
            }
        } else if (mPage == kPageCheats) {
            CheatsPanel(16, 62, DesignW() - 32, 366);
            mDefaultFocus = 4; // the first cheat (0, 1: the header's Files & help and Language, 2: All off, 3: Done)
            if (Button(Tr("BACK"), 16, 444, 160, 48, gFonts.game)) {
                GoToPage(kPageHome);
            }
        } else if (mPage == kPageControls) {
            ControlsPanel(16, 62, DesignW() - 32, 366);
            mDefaultFocus = 2; // the first player (0, 1: the header's Files & help and Language)
            ImGui::BeginDisabled(mCapture >= 0);
            if (Button(Tr("BACK"), 16, 444, 160, 48, gFonts.game)) {
                GoToPage(kPageHome);
            }
            ImGui::EndDisabled();
        } else {
            HandheldHome();
        }
        Text(24, 512, mPage == kPageHome ? Tr("HANDHELD_HINT_HOME")
                                         : Tr("HANDHELD_HINT_PAGE"),
             gFonts.small, Theme::dim);
        NavEndFrame();
    }

    void HandheldHome() {
        State& s = *mState;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // the Stadium cartridge: picture, ROM and save
        const float cx = 24, cy = 66, cw = 440, ch = 426;
        dl->AddRectFilled(P(cx, cy), P(cx + cw, cy + ch), Hex(Theme::card), 10 * mScale);
        dl->AddRect(P(cx, cy), P(cx + cw, cy + ch), Hex(Theme::cardBorder), 10 * mScale);
        Image("stadion", cx + (cw - 190) / 2, cy + 20, 190, 190);
        std::string romError = CheckRom(s.rom);
        Text(cx + 24, cy + 228, romError.empty() ? RomLabel() : (s.rom.empty() ? Tr("NO_STADIUM_ROM") : FileName(s.rom)),
             gFonts.title, Theme::text, cw - 48);
        dl->AddCircleFilled(P(cx + 30, cy + 272), 5 * mScale, Hex(romError.empty() ? Theme::green : Theme::red));
        Text(cx + 42, cy + 263, romError.empty() ? Tr("ROM_OK") : romError, gFonts.game, romError.empty() ? Theme::green : Theme::red,
             cw - 42 - 24);
        Text(cx + 24, cy + 296, Shortened(Tr("SAVE_FILE", { FileName(s.Save()) }), cw - 48, gFonts.body), gFonts.body, Theme::dim);
        if (Button(s.rom.empty() ? Tr("LOAD_ROM") : Tr("CHANGE_ROM"), cx + 24, cy + 340, 190, 56, gFonts.game)) {
            Pick(&s.rom, false, FileKind::Rom);
        }
        if (Button(Tr("IMPORT_SAVE"), cx + cw - 214, cy + 340, 190, 56, gFonts.game)) {
            Pick(&s.Save(), false, FileKind::Save, s.Save(), true, SaveKind(s));
        }

        // PLAY (the default focus: A starts the game right away)
        const float rx = 488, rw = DesignW() - 24 - rx;
        ImGui::BeginDisabled(!romError.empty());
        ImGui::PushStyleColor(ImGuiCol_Button, HexV(Theme::green));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(Hex(0x37B24D)));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(Hex(0x268A39)));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10 * mScale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2 * mScale);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1, 1, 1, 0.85f));
        mDefaultFocus = (int)mNavItems.size();
        if (Button(Tr("PLAY"), rx, cy, rw, 150, gFonts.play) && romError.empty()) {
            RequestPlay(s);
        }
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(2);
        ImGui::EndDisabled();
        if (!romError.empty()) {
            mDefaultFocus = -1; // (set below: the ROM button)
        }

        // options, two per row
        const float bw = (rw - 14) / 2, bh = 60;
        float y = cy + 170;
        int on = 0;
        for (const GbSlot& g : s.gb) on += g.enabled && !g.rom.empty();
        const std::string pak = on == 0 ? Tr("HANDHELD_PAK_OFF") : Tr("HANDHELD_PAK_ON", { std::to_string(on) });
        if (Button(pak, rx, y, bw, bh, gFonts.game)) {
            GoToPage(kPageTransferPak);
        }
        if (Button(Tr("CONTROLS"), rx + bw + 14, y, bw, bh, gFonts.game)) {
            GoToPage(kPageControls);
        }
        y += bh + 14;
        if (Button(Tr("GRAPHICS"), rx, y, bw, bh, gFonts.game)) {
            GoToPage(kPageGraphics);
        }
        if (Button(CVarGetInteger("gSound.On", 1) != 0 ? Tr("SOUND") : Tr("SOUND_OFF"), rx + bw + 14, y, bw, bh, gFonts.game)) {
            GoToPage(kPageSound);
        }
        y += bh + 14;
        // what Graphics is set to, at a glance
        const Port::ResolutionSetting r = Port::GetResolutionSetting();
        const int cur = ResIndex(r);
        const std::string res = ResolutionText(cur);
        Text(rx + 4, y + 8,
             Tr(s.smooth ? "HANDHELD_GRAPHICS_ON" : "HANDHELD_GRAPHICS_OFF", { s.aspect == 1 ? "16:9" : "4:3", res }),
             gFonts.small, Theme::dim, rw - 8);
        Text(rx + 4, y + 28, Tr("HANDHELD_TOOLS_NOTE"), gFonts.small, Theme::dim, rw - 8);
        if (mDefaultFocus < 0) {
            mDefaultFocus = 2; // no valid ROM: Load ROM (0, 1: the header's Files & help and Language)
        }
    }

    struct NavRect {
        ImVec2 min, max;
    };
    static constexpr int kPageHome = 0, kPageTransferPak = 1, kPageControls = 2, kPageTools = 3, kPageSaveEditor = 4,
                         kPageGraphics = 5, kPageSound = 6, kPageCheats = 7, kPageLanguage = 8;
    int mPage = kPageHome;
    std::vector<NavRect> mNavItems, mNavPrev; // this frame's and last frame's focus targets, in drawing order
    int mFocus = -1, mDefaultFocus = 0;
    bool mFocusReset = false; // the save editor changed its view: the new view's default focus
    bool mNavAccept = false, mNavBack = false, mWasAccept = true, mWasBack = true; // (held at start: not a press)
    int mHeldDx = 0, mHeldDy = 0;
    std::chrono::steady_clock::time_point mRepeatAt;

    State* mState;
    bool* mPlay;
    bool* mQuit;
    bool* mRestart;
    Fast::Fast3dGui* mGui;
    std::shared_ptr<Ship::Window> mWindow;
    bool mControls = false; // the controls panel instead of the player cards
    bool mGraphics = false; // the graphics panel instead of the player cards
    std::string mTexturePackPick; // the file just picked (TexturePackPicked)
    std::string mTexturePackSeen; // InspectTexturePack: the file it last read, and what it found
    fs::file_time_type mTexturePackTime{};
    Port::TexturePackInfo mTexturePackInfo;
    bool mTexturePackReadable = false;
    Port::GpuFacts mGpu;     // the graphics chip (Recommended)
    bool mGpuKnown = false;
    Port::GraphicsPick mPick;
    bool mEnhancements = false;   // in the graphics panel: the enhancements page
    bool mAdvancedRules = getenv("PORT_LAUNCHER_ADVANCED_RULES") != nullptr; // the rules page: Advanced options unfolded (test hook)
    bool mCustomShortcut = false; // ... "Custom" was clicked for a shortcut (there is only one)
    bool mCustomRules = false; // ... "Custom" was clicked, though the choice still matches a rule set
    const char* mRulesNote = nullptr; // ... and what became of its last copy or paste
    std::array<std::string, 5> mExtraPicks; // by Port::ExtraRomKind: a ROM just picked, until it is found to fit
    int mEnhancementsPage = 0;    // in the enhancements panel: its page (EnhancementsPanel's tabs)
    bool mEnhancementsPageTestSet = false;
    bool mSound = false;    // the sound panel instead of the player cards
    bool mCheats = false;   // the cheats panel instead of the player cards
    bool mCheatsTestOpened = false;
    bool mCheatsLoaded = false; // the code fields hold the settings (read when the panel opens)
    std::array<std::array<char, 512>, 4> mGbCodes{};
    bool mSoundTestOpened = false;
    bool mGraphicsTestOpened = false;
    int mPort = 0;          // whose controls it shows
    int mCapture = -1;      // the input (kInputs) waiting for a key or controller input, -1: none
    std::string mCaptureId; // the binding it replaces ("": adds one)
    bool mArmed = false;    // the inputs held when the capture started were released
    float mScale = 1.0f, mPixelDensity = 1.0f;
    ImVec2 mOrigin;
    bool mChanged = false;
};

// Test hook: PORT_LAUNCHER_SCRIPT=<file> drives the launcher with ImGui input, one command per line:
//   <frame> click <x> <y>   left click at design coordinates (the 1060x556 layout; 960x540 handheld)
//   <frame> move <x> <y>    <frame> wheel <dy>
//   <frame> text <string>   typed characters      <frame> key <name>   Enter, Escape, Tab, Backspace, Up, Down,
//                                                                       Left, Right, Ctrl+S, Ctrl+A
//   <frame> shot <file.ppm> the picture (saved twice: Metal reads the screen back a frame late)
//   <frame> quit
// It goes through ImGui's input queue like the mouse and keyboard, so it checks the real controls (also under Wine).
struct ScriptStep {
    int frame;
    std::string cmd, arg;
};

std::vector<ScriptStep> LoadScript(const char* path) {
    std::vector<ScriptStep> steps;
    std::ifstream f(fs::u8path(path));
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        ScriptStep st{};
        size_t a = line.find(' ');
        if (a == std::string::npos) continue;
        st.frame = atoi(line.substr(0, a).c_str());
        size_t b = line.find(' ', a + 1);
        st.cmd = line.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
        st.arg = b == std::string::npos ? "" : line.substr(b + 1);
        steps.push_back(st);
    }
    return steps;
}

// returns true for quit
bool RunScriptStep(const ScriptStep& st) {
    ImGuiIO& io = ImGui::GetIO();
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float designH = Handheld() ? kHandheldH : kH;
    const float scale = std::min(vp->Size.x / DesignW(), vp->Size.y / designH);
    auto pos = [&](const std::string& arg) {
        float x = 0, y = 0;
        sscanf(arg.c_str(), "%f %f", &x, &y);
        return ImVec2(vp->Pos.x + (vp->Size.x - DesignW() * scale) / 2 + x * scale, vp->Pos.y + (vp->Size.y - designH * scale) / 2 + y * scale);
    };
    if (st.cmd == "click" || st.cmd == "move") {
        ImVec2 p = pos(st.arg);
        io.AddMousePosEvent(p.x, p.y);
        if (st.cmd == "click") {
            io.AddMouseButtonEvent(0, true);
            io.AddMouseButtonEvent(0, false);
        }
    } else if (st.cmd == "wheel") {
        io.AddMouseWheelEvent(0, (float)atof(st.arg.c_str()));
    } else if (st.cmd == "text") {
        io.AddInputCharactersUTF8(st.arg.c_str());
    } else if (st.cmd == "key") {
        static const std::pair<const char*, ImGuiKey> keys[] = {
            { "Enter", ImGuiKey_Enter }, { "Escape", ImGuiKey_Escape }, { "Tab", ImGuiKey_Tab },
            { "Backspace", ImGuiKey_Backspace }, { "Up", ImGuiKey_UpArrow }, { "Down", ImGuiKey_DownArrow },
            { "Left", ImGuiKey_LeftArrow }, { "Right", ImGuiKey_RightArrow }, { "S", ImGuiKey_S }, { "A", ImGuiKey_A },
        };
        std::string name = st.arg;
        const bool ctrl = name.rfind("Ctrl+", 0) == 0;
        if (ctrl) name = name.substr(5);
        for (auto [n, k] : keys) {
            if (name == n) {
                if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, true);
                io.AddKeyEvent(k, true);
                io.AddKeyEvent(k, false);
                if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, false);
            }
        }
    } else if (st.cmd == "vpad") { // the test pad (PORT_TEST_UNKNOWN_PAD): press button N, "-" releases
        Port::PressTestPad(st.arg == "-" ? -1 : atoi(st.arg.c_str()));
    } else if (st.cmd == "quit") {
        return true;
    }
    return false;
}

} // namespace

namespace Port {

// The launcher's game-size font (16 px, ♀ / ♂ included) for the port's own windows during play (the summary bars,
// the trainer memory screen), in the largest raster not bigger than `pixels`, the smallest size the caller draws: text
// drawn smaller than its raster loses one-pixel strokes (a '-' vanished), drawn larger it only softens. nullptr
// before the launcher (or EnsureGameFonts) has built its fonts.
ImFont* CardFont(float pixels) {
    if (gFontSets.empty()) return nullptr;
    const bool portFont = !gPortFontSets.empty() && Port::TextInPortFont();
    const FontSet* best = &gFontSets.front(); // (the smallest: the sets are in increasing order)
    for (const FontSet& set : gFontSets) {
        if (16.0f * set.rasterScale <= pixels * 1.05f && set.rasterScale > best->rasterScale) best = &set;
    }
    return portFont ? gPortFontSets[(size_t)(best - gFontSets.data())] : best->fonts.game;
}

void EnsureGameFonts() {
    if (gFontSets.empty()) {
        gJapaneseRom = Port::LoadedRomVersion() == PORT_ROM_JP;
        LoadFonts(Load());
        if (gJapaneseRom) {
            AddLanguageGlyphs();
        }
    }
}

void UpdateGameFonts() {
    static std::string sLanguage;
    // (the Japanese ROM has no other text languages: AddLanguageGlyphs)
    if (gFontSets.empty() || gJapaneseRom || Port::LoadedRomVersion() == PORT_ROM_JP) return;
    const std::string language = Port::TextTargetLanguage();
    if (language == sLanguage) return;
    sLanguage = language;
    const std::string all = Port::PortTextCharacters({ language }) + Port::NameCharacters(language) +
                            Port::NintendoCupNameCharacters(language);
    const bool built = ImGui::GetIO().Fonts->IsBuilt();
    if (Port::TextInPortFont()) { // letters and digits too: a game font of its own in every set, made once
        if (!gPortFontSets.empty()) return;
        static const ImWchar kLatin[] = { 0x0020, 0x00FF, 0 };
        ExtraFont& face = GameTextInPop(false) ? gPopFont : gUnifont;
        const char* file = &face == &gPopFont ? "fonts/pop_subset.ttf" : "fonts/unifont_subset.otf";
        if (face.data.empty() && !LoadExtraFont(face, file)) return; // (the usual game font, then)
        for (const FontSet& set : gFontSets) {
            const float pixels = 16 * set.rasterScale;
            ImFontConfig cfg;
            cfg.FontDataOwnedByAtlas = false;
            cfg.PixelSnapH = true;
            ImFont* font = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(face.data.data(), (int)face.data.size(), pixels,
                                                                     &cfg, kLatin);
            MergeGlyphs(font, pixels, all + "\u2640\u2642", GameTextInPop(false));
            font->Scale = 1.0f / set.rasterScale;
            gPortFontSets.push_back(font);
        }
        if (built) ReloadFontTexture();
        return;
    }
    // only what the font lacks: Latin languages mostly need nothing, and the atlas stays as it is
    ImFont* have = gFontSets.front().fonts.game;
    std::string missing;
    for (const char* c = all.c_str(); *c != '\0';) {
        unsigned int code = 0;
        const int n = std::max(1, ImTextCharFromUtf8(&code, c, nullptr));
        if (code > 0xFF && (!built || have->FindGlyphNoFallback((ImWchar)code) == nullptr)) missing.append(c, n);
        c += n;
    }
    if (missing.empty()) return;
    for (const FontSet& set : gFontSets) { // (every set: CardFont picks one by the size it draws at)
        MergeGlyphs(set.fonts.game, 16 * set.rasterScale, missing, GameTextInPop(false));
    }
    if (built) ReloadFontTexture();
}

std::string RunLauncher(const std::shared_ptr<Fast::Fast3dWindow>& window, bool& restart) {
    State state = Load();
    bool play = false, quit = false;

    // start directly: the stored ROM, unless Shift is held (or it is no longer valid)
    window->HandleEvents();
    bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
#if defined(_WIN32)
    // DirectX uses a native Win32 window, so SDL does not receive its keyboard events.
    shift = shift || (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
#endif
    // (the handheld layout has no Auto-play: without a Shift key there would be no way back to the launcher)
    if (!(state.autoPlay && !shift && getenv("PORT_FORCE_LAUNCHER") == nullptr && !Handheld() && CheckRom(state.rom).empty() &&
          [&] { const auto c = CheckLauncherFiles(fs::u8path(Ship::Context::GetAppDirectoryPath()), state.Save(), PreflightSlots(state), SaveKind(state));
                return c.errors.empty() && c.warnings.empty(); }())) {
        // Give the launcher its own readable window and restore the game size on Play.
        SDL_Window* sdl = MainWindow();
        int gameW = 0, gameH = 0;
        float rasterScale = 1.0f; // pixels per design unit, as far as known before the first frame
        const float launcherHeight = Handheld() ? kHandheldH : kH;
        if (sdl != nullptr && !window->IsFullscreen()) {
            SDL_GetWindowSize(sdl, &gameW, &gameH);
            float scale = SDL_GetWindowDisplayScale(sdl) / std::max(1.0f, SDL_GetWindowPixelDensity(sdl));
            SDL_Rect usable{};
            if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(sdl), &usable)) {
                scale = std::min({scale, (usable.w - 32) / DesignW(), (usable.h - 80) / launcherHeight});
            }
            if (scale > 0) {
                rasterScale = scale * std::max(1.0f, SDL_GetWindowPixelDensity(sdl));
                SDL_SetWindowSize(sdl, int(std::round(DesignW() * scale)), int(std::round(launcherHeight * scale)));
                SDL_SetWindowPosition(sdl, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            }
            SDL_SetWindowTitle(sdl, Tr("WINDOW_TITLE").c_str());
        }
#ifdef _WIN32
        HWND nativeWindow = nullptr;
        RECT gameRect{};
        if (sdl == nullptr && !window->IsFullscreen()) {
            nativeWindow = static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw);
            MONITORINFO monitor{sizeof(monitor)};
            if (nativeWindow && GetWindowRect(nativeWindow, &gameRect) &&
                GetMonitorInfoW(MonitorFromWindow(nativeWindow, MONITOR_DEFAULTTONEAREST), &monitor)) {
                using GetWindowDpi = UINT (WINAPI*)(HWND);
                const auto getWindowDpi = reinterpret_cast<GetWindowDpi>(
                    GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
                const UINT dpi = getWindowDpi ? getWindowDpi(nativeWindow) : 96;
                RECT client{};
                GetClientRect(nativeWindow, &client);
                const int frameWidth = (gameRect.right - gameRect.left) - client.right;
                const int frameHeight = (gameRect.bottom - gameRect.top) - client.bottom;
                const RECT& work = monitor.rcWork;
                const float scale = std::min({dpi / 96.0f,
                    (work.right - work.left - frameWidth) / DesignW(),
                    (work.bottom - work.top - frameHeight) / launcherHeight});
                if (scale > 0) {
                    const int width = int(std::round(DesignW() * scale)) + frameWidth;
                    const int height = int(std::round(launcherHeight * scale)) + frameHeight;
                    SetWindowPos(nativeWindow, nullptr, work.left + (work.right - work.left - width) / 2,
                                 work.top + (work.bottom - work.top - height) / 2, width, height,
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                }
            } else {
                nativeWindow = nullptr;
            }
        }
#endif
        LoadFonts(state); // add the launcher fonts before the first frame builds the atlas
        gFontSet = NearestFontSet(rasterScale); // (when the window turns out otherwise, UpdateLauncherLanguage follows)
        AddLanguageGlyphs();
        auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(window->GetGui());
        // the controller deck, for the controls panel (the game's osContInit sets it up again, which is harmless)
        static uint8_t controllerBits;
        static OSContStatus controllerStatus[MAXCONTROLLERS];
        osContInit(nullptr, &controllerBits, controllerStatus);
        auto launcher = std::make_shared<LauncherWindow>(&state, &play, &quit, &restart, gui.get(), window);
        launcher->Init();
        launcher->Show();
        window->GetGui()->AddGuiWindow(launcher);
        static Gfx empty[1];
        gSPEndDisplayList(&empty[0]);
        // test hook: PORT_LAUNCHER_PLAY_AFTER=<frames> presses PLAY after that many frames (when the ROM is valid)
        const char* playAfter = getenv("PORT_LAUNCHER_PLAY_AFTER");
        // PORT_TRACE_PACING=1: launcher frames more than 40 ms apart
        static const bool tracePacing = getenv("PORT_TRACE_PACING") != nullptr;
        auto lastFrame = std::chrono::steady_clock::now();
        if (getenv("PORT_TEST_UNKNOWN_PAD") != nullptr) Port::AttachTestPad();
        static const char* scriptPath = getenv("PORT_LAUNCHER_SCRIPT");
        std::vector<ScriptStep> script = scriptPath != nullptr ? LoadScript(scriptPath) : std::vector<ScriptStep>{};
        for (int frame = 0; !play && !quit && !restart && window->IsRunning(); frame++) {
            window->HandleEvents();
            Port::DebugMinimize((unsigned long long)frame); // test hook: PORT_DEBUG_MINIMIZE
            for (const ScriptStep& st : script) {
                if (st.frame == frame) quit |= RunScriptStep(st);
                if (st.cmd == "shot" && (st.frame == frame - 1 || st.frame == frame - 2)) Port::SaveScreen(st.arg.c_str());
            }
            window->DrawAndRunGraphicsCommands(empty, {});
            if (UpdateLauncherLanguage() && sdl != nullptr) SDL_SetWindowTitle(sdl, Tr("WINDOW_TITLE").c_str());
            auto now = std::chrono::steady_clock::now();
            if (tracePacing && frame > 0 && now - lastFrame > std::chrono::milliseconds(40)) {
                fprintf(stderr, "[launcher] frame %d came %.0f ms after the last\n", frame,
                        std::chrono::duration<double, std::milli>(now - lastFrame).count());
            }
            lastFrame = now;
            if (playAfter != nullptr && frame >= atoi(playAfter) && CheckRom(state.rom).empty() && ReadyToPlay(state)) {
                play = true;
            }
            // test hook: PORT_LAUNCHER_SHOT=<file.ppm> saves the launcher's picture at frame 60 and closes it
            static const char* shot = getenv("PORT_LAUNCHER_SHOT");
            if (shot != nullptr && frame >= 58) { // (Metal reads the screen back a frame late)
                Port::SaveScreen(shot);
                quit = frame >= 60;
            }
        }
        window->GetGui()->RemoveGuiWindow(launcher->GetName());
        Store(state);
        gSaveEditor.Close(); // (unsaved edits are dropped with the window, as the browser page did)
        if (!play || restart) {
            return "";
        }
#ifdef _WIN32
        if (nativeWindow && !window->IsFullscreen()) {
            SetWindowPos(nativeWindow, nullptr, gameRect.left, gameRect.top,
                         gameRect.right - gameRect.left, gameRect.bottom - gameRect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
#endif
        if (sdl != nullptr && gameW > 0) {
            // a window of the chosen shape (other shapes still work, with black bars)
            if (gameH > 0) {
                gameW = state.aspect == 1 ? gameH * 16 / 9 : gameH * 4 / 3;
            }
            SDL_SetWindowSize(sdl, gameW, gameH);
            SDL_SetWindowPosition(sdl, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            SDL_SetWindowTitle(sdl, "stadion");
        }
        // Graphics > Display: the game window windowed or fullscreen (the launcher kept its own window)
        if (auto config = window->GetContext()->GetChildren().GetFirst<Ship::Config>()) {
            const bool full = config->GetBool("Window.Fullscreen.Enabled", false);
            if (full != window->IsFullscreen()) {
                window->SetFullscreen(full);
            }
        }
    }

    // the choices go to the game the way the command line passes them
    if (!state.Save().empty()) {
        std::error_code ec;
        fs::create_directories(fs::u8path(state.Save()).parent_path(), ec);
        SetEnv("PORT_FLASH_FILE", state.Save());
    }
    static const char* romVars[4] = { "PORT_GB_ROM", "PORT_GB_ROM2", "PORT_GB_ROM3", "PORT_GB_ROM4" };
    static const char* saveVars[4] = { "PORT_GB_SAVE", "PORT_GB_SAVE2", "PORT_GB_SAVE3", "PORT_GB_SAVE4" };
    for (int i = 0; i < 4; i++) {
        const GbSlot& g = state.gb[i];
        if (g.enabled && !g.rom.empty()) {
            SetEnv(romVars[i], g.rom);
            SetEnv(saveVars[i], GbSave(g));
        }
    }
    return state.rom;
}

void UseShipHomeDefaults(bool japanese) {
    if (getenv("PORT_RECORD") == nullptr) {
        SetEnv("PORT_RECORD", Ship::Context::GetPathRelativeToAppDirectory("last_input.rec"));
    }
    if (getenv("PORT_FLASH_FILE") == nullptr) { // the launcher's default save
        std::error_code ec;
        fs::create_directories(fs::u8path(DefaultSave(japanese)).parent_path(), ec);
        SetEnv("PORT_FLASH_FILE", DefaultSave(japanese));
    }
}

} // namespace Port
