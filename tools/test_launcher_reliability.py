"""Native integration tests for preflight, protected persistence, exports and diagnostic privacy."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class ReliabilityTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = os.environ.get('CXX') or shutil.which('clang++') or shutil.which('g++')
        if not compiler:
            raise unittest.SkipTest('A C++17 compiler is needed')
        cls.build = tempfile.TemporaryDirectory()
        source = Path(cls.build.name) / 'driver.cpp'
        source.write_text(r"""#include "launcher_reliability.h"
#include "linked_save.h"
#include <iostream>
#include <fstream>
#include <thread>
int main(int argc, char** argv) {
    std::string path, directory, second; std::getline(std::cin, path); std::getline(std::cin, directory);
    auto home = std::filesystem::u8path(directory), file = std::filesystem::u8path(path);
    std::string mode = argv[1], output, error;
    if (mode == "write" || mode == "twice" || mode == "gbwrite") {
        std::vector<uint8_t> data(mode == "gbwrite" ? 32768 : 131072, uint8_t(argc > 2 ? atoi(argv[2]) : 7));
        bool ok = Port::WriteProtectedSave(file, data.data(), data.size(), error);
        if (ok && mode == "twice") { data[0] = 42; ok = Port::WriteProtectedSave(file, data.data(), data.size(), error); }
        if (!ok) { std::cerr << error; return 1; } return 0;
    }
    if (mode == "link") { bool ok = Port::LinkSave(file, directory, error); std::cerr << error; return ok ? 0 : 1; }
    if (mode == "sync") { std::cout << int(Port::SyncLinkedSave(file)) << Port::LinkedSaveChanged(file) << Port::CopyHasOwnChanges(file); return 0; }
    if (mode == "linkwatch") { // the original is another program's, then the game's own, then another program's again
        auto wait = [&](Port::SaveFileWatch& w) { bool c = false; for (int i = 0; i < 16; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(260)); c = w.Changed(); } return c; };
        Port::SaveFileWatch w; w.Start(file); std::cout << wait(w);
        std::vector<uint8_t> own(32768, 9); Port::WriteProtectedSave(file, own.data(), own.size(), error);
        w.Wrote(own.data(), own.size()); Port::SyncLinkedSave(file); std::cout << wait(w) << w.ChangedNow();
        std::ofstream(home, std::ios::binary) << std::string(32768, char(5)); std::cout << wait(w) << w.ChangedNow();
        return 0;
    }
    if (mode == "redact") { std::string text((std::istreambuf_iterator<char>(std::cin)), {}); std::cout << Port::RedactDiagnosticLog(text); return 0; }
    if (mode == "export" || mode == "diagnostics") {
        bool ok = mode == "export" ? Port::ExportStadiumSave(file, home, output, error) :
            Port::ExportLauncherDiagnostics(home, "test-build", "Vulkan", "OpenGL", output, error);
        if (!ok) { std::cerr << error; return 1; } std::cout << output; return 0;
    }
    if (mode == "watch") {
        auto put = [&](int value, size_t size) { std::ofstream(file, std::ios::binary) << std::string(size, char(value)); };
        auto look = [&](Port::SaveFileWatch& w) { bool c = false; for (int i = 0; i < 3; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(260)); c = w.Changed(); } std::cout << c; };
        { Port::SaveFileWatch w; std::cout << w.Start(file).size(); look(w); put(1, 32768); look(w); }   // no file, then one
        std::cout << " ";
        { Port::SaveFileWatch w; std::cout << w.Start(file).size(); look(w); put(1, 32768); look(w);      // the same bytes again
          std::filesystem::remove(file); look(w); std::cout << w.ChangedNow(); put(1, 32768); look(w);    // gone and back
          std::vector<uint8_t> own(32768, 2); Port::WriteProtectedSave(file, own.data(), own.size(), error);
          w.Wrote(own.data(), own.size()); look(w); std::cout << w.ChangedNow();                          // the game's own write
          put(3, 32768); look(w); put(2, 32768); look(w); }                                               // another program's
        std::cout << " ";
        { Port::SaveFileWatch w; w.Start(file); auto time = std::filesystem::last_write_time(file); put(4, 32768);
          std::filesystem::last_write_time(file, time); look(w); std::cout << w.ChangedNow(); }           // within one clock tick
        return 0;
    }
    std::array<Port::LauncherSlot, 4> slots;
    for (auto& slot : slots) { std::getline(std::cin, slot.rom); std::getline(std::cin, slot.save); slot.enabled = !slot.rom.empty(); }
    auto check = Port::CheckLauncherFiles(home, path, slots);
    for (const auto& e : check.errors) std::cout << "ERROR " << e << "\n";
    for (const auto& w : check.warnings) std::cout << "WARNING " << w << "\n";
    return check.errors.empty() ? 0 : 1;
}
""", encoding='utf-8')
        cls.exe = Path(cls.build.name) / ('driver.exe' if os.name == 'nt' else 'driver')
        subprocess.run([compiler, '-std=c++17', '-pthread', *(['-static'] if os.name == 'nt' else []), '-I' + str(ROOT / 'src/port'), str(source),
                        str(ROOT / 'src/port/launcher_files.cpp'), str(ROOT / 'src/port/launcher_reliability.cpp'),
                        str(ROOT / 'src/port/gb_jp_save.cpp'), str(ROOT / 'src/port/linked_save.cpp'),
                        '-o', str(cls.exe)], check=True, capture_output=True)
        cls.fixture = (ROOT / 'tools/save_editor/fixtures/first_save.flash').read_bytes()

    @classmethod
    def tearDownClass(cls): cls.build.cleanup()

    def invoke(self, mode, path, home, extra='', value=None):
        args = [str(self.exe), mode] + ([str(value)] if value is not None else [])
        return subprocess.run(args, input=str(path)+'\n'+str(home)+'\n'+extra,
                              text=True, encoding='utf-8', capture_output=True, timeout=30)

    def gb_rom(self, path):
        data = bytearray(0x100000)
        data[0x134:0x13f] = b'POKEMON RED'
        data[0x147:0x14a] = bytes([0x13, 5, 3])
        data[0x14d] = (-sum(data[0x134:0x14d])-25) & 255
        path.write_bytes(data)

    def test_preflight_missing_save_is_new_and_does_not_create_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); save = home/'saves/new.flash'
            result = self.invoke('check', save, home)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertFalse(save.exists())
            self.assertFalse(list(home.rglob('.stadium-write-check-*')))

    def test_preflight_wrong_save_and_blocked_folder_preserve_data(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); bad = home/'bad.flash'; bad.write_bytes(b'not a cartridge')
            result = self.invoke('check', bad, home)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('wrong size', result.stdout)
            self.assertEqual(bad.read_bytes(), b'not a cartridge')
            blocked = home/'not-a-folder'; blocked.write_bytes(b'keep')
            result = self.invoke('check', blocked/'save.flash', home)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(blocked.read_bytes(), b'keep')

    def test_preflight_rom_header_save_size_and_shared_slot_checks(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); rom = home/'red.gb'; self.gb_rom(rom)
            save = home/'stadium.flash'; save.write_bytes(self.fixture)
            gb = home/'red.sav'; gb.write_bytes(bytes(32768))
            result = self.invoke('check', save, home, f'{rom}\n{gb}\n')
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertIn('checksum', result.stdout)
            result = self.invoke('check', save, home, f'{rom}\n{gb}\n{rom}\n{gb}\n')
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('share the same', result.stdout)
            gb.write_bytes(bytes(100))
            self.assertNotEqual(self.invoke('check', save, home, f'{rom}\n{gb}\n').returncode, 0)
            data = bytearray(rom.read_bytes()); data[0x14d] ^= 1; rom.write_bytes(data)
            self.assertIn('header', self.invoke('check', save, home, f'{rom}\n{gb}\n').stdout)

    def test_japanese_save_checksum_is_read_in_its_own_layout(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); rom = home/'green.gb'
            data = bytearray(0x80000)
            data[0x134:0x141] = b'POKEMON GREEN'
            data[0x146:0x14c] = bytes([3, 3, 4, 3, 0, 0x33])  # SGB, MBC1+RAM+battery, 512 KB, 32 KB, Japan
            data[0x14d] = (-sum(data[0x134:0x14d])-25) & 255
            rom.write_bytes(data)
            save = home/'stadium.flash'; save.write_bytes(self.fixture)
            gb = home/'green.sav'; sav = bytearray(32768)
            sav[0x2598:0x259e] = bytes([0x8a, 0x93, 0x8b, 0x50, 0x50, 0x50])  # サトシ
            sav[0x3594] = (~sum(sav[0x2598:0x3594])) & 255
            gb.write_bytes(sav)
            result = self.invoke('check', save, home, f'{rom}\n{gb}\n')
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertNotIn('Trainer checksum', result.stdout)
            self.assertNotIn('not a recognized', result.stdout)

    def test_protected_write_backs_up_once_per_session(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); save = home/'Pokémon 저장.flash'; save.write_bytes(self.fixture)
            result = self.invoke('twice', save, home)
            self.assertEqual(result.returncode, 0, result.stderr)
            backups = list(Path(str(save)+'.backups').glob('*.bak'))
            self.assertEqual(len(backups), 1)
            self.assertEqual(backups[0].read_bytes(), self.fixture)
            self.assertEqual(save.read_bytes()[0], 42)
            self.assertFalse(list(home.glob('.stadium-save-*')))

    def test_game_boy_battery_ram_keeps_its_original_size_and_backup(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); save = home/'battery.sav'; original = bytes([3])*32768
            save.write_bytes(original)
            result = self.invoke('gbwrite', save, home)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(save.read_bytes(), bytes([7])*32768)
            backups = list(Path(str(save)+'.backups').glob('*.bak'))
            self.assertEqual(len(backups), 1)
            self.assertEqual(backups[0].read_bytes(), original)

    def test_watch_sees_other_programs_changes_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            result = self.invoke('watch', home/'red.sav', home)
            self.assertEqual(result.stdout, '001 3276800000' + '00' + '11 01', result.stderr)

    def test_linked_save_follows_the_chosen_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); copy = home/'copy.sav'; file = home/'chosen.sav'; base = Path(str(copy)+'.base')
            full = lambda value: bytes([value])*32768
            sync = lambda: self.invoke('sync', copy, file).stdout # state, changed by another program, own changes
            copy.write_bytes(full(1)); self.assertEqual(sync(), '000')                 # not linked
            file.write_bytes(full(1)); self.assertEqual(self.invoke('link', copy, file).returncode, 0)
            self.assertEqual(sync(), '100')
            file.write_bytes(full(2)); self.assertEqual(sync(), '100')                 # the emulator saved
            self.assertEqual(copy.read_bytes(), full(2))
            copy.write_bytes(full(3)); self.assertEqual(sync(), '100')                 # Stadion saved
            self.assertEqual(file.read_bytes(), full(3))
            copy.write_bytes(full(4)); file.write_bytes(full(4)[:100]+full(3)[100:])   # ... and was stopped halfway
            self.assertEqual(sync(), '100'); self.assertEqual(file.read_bytes(), full(4))
            copy.write_bytes(full(5)); file.write_bytes(full(6)); self.assertEqual(sync(), '200') # both changed
            self.assertEqual((copy.read_bytes(), file.read_bytes()), (full(6), full(6)))
            self.assertIn(full(5), [p.read_bytes() for p in Path(str(copy)+'.backups').glob('*.bak')])
            file.write_bytes(b''); self.assertEqual(sync(), '310')                     # caught while being written
            file.unlink(); copy.write_bytes(full(7)); self.assertEqual(sync(), '301')  # gone: the copy is played
            file.write_bytes(full(6)); self.assertEqual(sync(), '100')                 # back, with the changes made since
            self.assertEqual((file.read_bytes(), base.read_bytes()), (full(7), full(7)))

    def test_watch_looks_at_the_chosen_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); copy = home/'copy.sav'; file = home/'chosen.sav'
            copy.write_bytes(bytes(32768)); file.write_bytes(bytes(32768)); self.invoke('link', copy, file)
            result = self.invoke('linkwatch', copy, file)
            self.assertEqual(result.stdout, '00011', result.stderr)
            self.assertEqual(file.read_bytes(), bytes([5])*32768)

    def test_rotates_five_previous_sessions_and_handles_new_saves(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp); save = home/'new.flash'
            for value in range(8):
                result = self.invoke('write', save, home, value=value)
                self.assertEqual(result.returncode, 0, result.stderr)
            backups = sorted(Path(str(save)+'.backups').glob('*.bak'))
            self.assertEqual([p.read_bytes()[0] for p in backups], [2,3,4,5,6])
            self.assertEqual(save.read_bytes(), bytes([7])*131072)

    def test_backup_failure_prevents_overwriting_active_save(self):
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp); save=home/'stadium.flash'; save.write_bytes(self.fixture)
            Path(str(save)+'.backups').write_bytes(b'block backup folder')
            result=self.invoke('write',save,home)
            self.assertNotEqual(result.returncode,0)
            self.assertEqual(save.read_bytes(),self.fixture)
            self.assertFalse(list(home.glob('.stadium-save-*')))

    def test_export_normalizes_without_modifying_source_or_previous_export(self):
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp); save=home/'emulator.sra'
            source=bytes(self.fixture[i^3] for i in range(len(self.fixture))); save.write_bytes(source)
            first=self.invoke('export',save,home); second=self.invoke('export',save,home)
            self.assertEqual(first.returncode,0,first.stderr)
            self.assertNotEqual(first.stdout,second.stdout)
            self.assertEqual(Path(first.stdout).read_bytes(),self.fixture)
            self.assertEqual(Path(second.stdout).read_bytes(),self.fixture)
            self.assertEqual(save.read_bytes(),source)

    def test_diagnostics_redact_paths_and_game_filenames_and_are_bounded(self):
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp); (home/'logs').mkdir()
            secret='ROM C:\\Users\\Private Name\\Downloads\\Pokémon.z64\nSave /Users/private/person folder/progress.sav\nAndroid /storage/emulated/0/secret.gb\nrelative-person.sav failed\n'
            (home/'logs/stadion.log').write_text('old secret marker\n'+'x'*40000+'\n'+secret+'port_env.txt: PORT_PRIVATE=env-value-never-export\nAuthorization: Bearer credential-never-export\nVulkan failed to initialize\n',encoding='utf-8')
            (home/'stadion.cfg.json').write_text('{"private": "never export config"}')
            result=self.invoke('diagnostics','',home)
            self.assertEqual(result.returncode,0,result.stderr)
            text=Path(result.stdout).read_text(encoding='utf-8')
            for value in ['Private Name','private/person','secret.gb','relative-person','never export config','old secret marker','env-value-never-export','credential-never-export']:
                self.assertNotIn(value,text)
            self.assertIn('Vulkan failed',text)
            self.assertIn('Requested renderer: Vulkan',text)
            self.assertIn('Active renderer: OpenGL',text)
            self.assertLess(len(text),18000)

if __name__ == '__main__': unittest.main()
