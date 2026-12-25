"""translation/launcher.csv against the code that reads it: every id exists and is used, and every English message the
launcher translates by its text (Port::TrMessage) has a row."""
from pathlib import Path
import csv
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / 'src/port'
LANGUAGES = ['en', 'es', 'jp', 'pt', 'de', 'ko', 'fr', 'it']
# the sources whose English messages the launcher shows
MESSAGE_SOURCES = ['launcher_files.cpp', 'launcher_reliability.cpp', 'rom_check.cpp', 'pad_assign.cpp']
# ... and what else they write in English: the log's messages about the settings file and the game's saves
LOG_ONLY = ['Cannot replace ', 'cannot be read', 'not a JSON object', ' bytes, not valid JSON (', 'Cannot create save folder: ',
            'an unrecognized ROM']


def read(name):
    return (PORT / name).read_text(encoding='utf-8')


def literals(text):
    """The expressions assigned to an error, returned, or added to a check's errors or warnings, with their string
    literals."""
    out = []
    literal = r'"(?:[^"\\]|\\.)*"'
    for m in re.finditer(r'(?:\berror\s*=|\breturn|(?:errors|warnings)\.(?:push_back|emplace_back)\()\s*([^;]*);', text):
        expression = m.group(1)
        parts = re.findall(literal, expression)
        if not parts:
            continue
        out.append((expression, [p[1:-1].replace('\\"', '"') for p in parts]))
    return out


class LauncherTextTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(ROOT / 'translation/launcher.csv', encoding='utf-8', newline='') as f:
            cls.rows = list(csv.DictReader(f))
        cls.table = {row['id']: row for row in cls.rows}
        cls.launcher = read('launcher.cpp')

    def used(self):
        ids = set(re.findall(r'"([A-Z][A-Z0-9_]*[A-Z0-9])"', self.launcher))
        for key in re.findall(r'\{ "(\w+)" \}', read('cheats.cpp')):
            ids |= {f'CHEAT_{key}', f'CHEAT_{key}_HINT'}
        return ids

    def test_ids_are_unique_and_every_language_is_filled(self):
        self.assertEqual(len(self.rows), len(self.table))
        for row in self.rows:
            for language in LANGUAGES:
                self.assertTrue(row[language], f'{row["id"]}: no {language}')

    def test_the_rules_are_translated(self):
        """translation/rules.csv (tools/gen_rules.py keeps its rows in step with rules.json)"""
        with open(ROOT / 'translation/rules.csv', encoding='utf-8', newline='') as f:
            for row in csv.DictReader(f):
                for language in LANGUAGES:
                    self.assertTrue(row[language], f'{row["en"]}: no {language}')

    def test_every_id_the_launcher_asks_for_exists(self):
        asked = set(re.findall(r'\bTr\((?:[^()"]*\? )?"(\w+)"', self.launcher))
        asked |= set(re.findall(r'"((?:INPUT|SETUP|ENH|STATEXP|GRAPHICS|FILTER)_\w+)"', self.launcher))
        asked |= {i for i in self.used() if i.startswith('CHEAT_')}
        self.assertGreater(len(asked), 250)
        self.assertEqual(sorted(asked - set(self.table)), [])

    def test_every_row_is_used(self):
        unused = {i for i in self.table if not i.startswith('MSG_')} - self.used()
        self.assertEqual(sorted(unused), [])

    def test_messages_have_a_row(self):
        patterns = [re.sub(r'\\\{\d\\\}', '(.*)', re.escape(row['en'])) for i, row in self.table.items()
                    if i.startswith('MSG_')]
        for name in MESSAGE_SOURCES:
            for expression, parts in literals(read(name)):
                if not any(re.search(r'[a-z] [a-z]', p) for p in parts):  # (a key, an extension ...: not a message)
                    continue
                if parts[0] in LOG_ONLY:
                    continue
                found = any(re.fullmatch(p, ' '.join(parts)) or re.fullmatch(p, ''.join(parts)) or
                            re.fullmatch(p, 'x'.join(parts) + 'x') or re.fullmatch(p, 'x'.join(parts))
                            for p in patterns)
                with self.subTest(source=name, message=expression):
                    self.assertTrue(found, 'no MSG_ row in translation/launcher.csv')


if __name__ == '__main__':
    unittest.main()
