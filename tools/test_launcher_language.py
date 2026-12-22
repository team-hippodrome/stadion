"""The launcher's language from the system's preferred languages (src/port/launcher_language.cpp), run natively."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LauncherLanguageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = os.environ.get('CXX') or shutil.which('clang++') or shutil.which('g++')
        if not compiler:
            raise unittest.SkipTest('A C++17 compiler is needed')
        cls.build = tempfile.TemporaryDirectory()
        source = Path(cls.build.name) / 'language.cpp'
        source.write_text('''#include "launcher_language.h"
#include <iostream>
int main(int argc, char** argv) {
    std::cout << Port::ResolveLauncherLanguage(std::vector<std::string>(argv + 1, argv + argc));
}
''', encoding='utf-8')
        cls.exe = Path(cls.build.name) / ('language.exe' if os.name == 'nt' else 'language')
        subprocess.run([compiler, '-std=c++17', '-I' + str(ROOT / 'src/port'), str(source),
                        str(ROOT / 'src/port/launcher_language.cpp'), '-o', str(cls.exe)],
                       check=True, capture_output=True)

    @classmethod
    def tearDownClass(cls):
        cls.build.cleanup()

    def check(self, cases):
        for preferred, expected in cases:
            with self.subTest(preferred=preferred):
                run = subprocess.run([str(self.exe), *preferred], check=True, text=True, capture_output=True)
                self.assertEqual(run.stdout, expected)

    def test_exact_match_then_without_the_region(self):
        self.check([(['de'], 'de'), (['ko-KR'], 'ko'), (['es-MX'], 'es'), (['pt-BR'], 'pt'), (['pt-PT'], 'pt'),
                    (['fr_CA'], 'fr'), (['ja'], 'jp'), (['ja-JP'], 'jp'), (['EN-us'], 'en'), (['de-Latn-AT'], 'de')])

    def test_the_first_supported_entry_of_the_list_wins(self):
        self.check([(['nl-NL', 'de-AT', 'fr-FR'], 'de'), (['zh-Hans-CN', 'ko-KR', 'en-US'], 'ko'),
                    (['en-US', 'ja-JP'], 'en')])

    def test_a_supported_entry_goes_before_a_related_language(self):
        # Catalan is close to Spanish, but this person also listed French
        self.check([(['ca-ES', 'fr-FR'], 'fr'), (['ca-ES', 'nl-NL'], 'es'), (['nl-NL', 'ca-ES'], 'es')])

    def test_related_languages_as_in_cldr(self):
        self.check([(['ca'], 'es'), (['gl-ES'], 'es'), (['eu'], 'es'), (['gsw-CH'], 'de'), (['lb-LU'], 'de'),
                    (['br-FR'], 'fr'), (['oc'], 'fr'), (['scn'], 'it')])

    def test_english_when_nothing_matches(self):
        self.check([([], 'en'), ([''], 'en'), (['nl-NL'], 'en'), (['zh-Hant-TW', 'ru-RU'], 'en'), (['C'], 'en')])


if __name__ == '__main__':
    unittest.main()
