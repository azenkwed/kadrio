from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


class TranslationTests(unittest.TestCase):
    def test_catalogues_preserve_placeholders_in_each_language(self):
        sources = set()
        for folder in ("desktop", "features/convert"):
            directory = ROOT / folder
            if not directory.exists():
                continue
            table = directory / "i18n" / ("player.tsv" if folder == "desktop" else "convert.tsv")
            header, *rows = table.read_text(encoding="utf-8").splitlines()
            languages = header.split("\t")
            self.assertEqual(languages, ["en", "es", "zh_CN", "zh_HK", "ja", "pt", "it", "ru", "nl", "de", "fr"])
            self.assertTrue(rows)
            for number, row in enumerate(rows, 2):
                fields = row.split("\t")
                with self.subTest(table=table.name, line=number):
                    self.assertEqual(len(fields), len(languages))
                    self.assertNotIn(fields[0], sources)
                    sources.add(fields[0])
                    for language, text in zip(languages, fields):
                        self.assertTrue(text.strip(), language)
                        self.assertCountEqual(re.findall(r"%L?\d+|%n", fields[0]),
                                              re.findall(r"%L?\d+|%n", text), language)

    def test_translatable_literals_have_catalogue_entries(self):
        sources = set()
        for directory in (ROOT / "desktop", ROOT / "features/convert"):
            for table in (directory / "i18n").glob("*.tsv"):
                rows = table.read_text(encoding="utf-8").splitlines()[1:]
                sources.update(row.split("\t", 1)[0] for row in rows)
            for path in directory.rglob("*"):
                if path.suffix not in (".qml", ".cpp", ".h"):
                    continue
                text = path.read_text(encoding="utf-8")
                for label in re.findall(r'\b(?:qsTr|tr)\("((?:[^"\\]|\\.)*)"', text):
                    self.assertIn(label, sources, f"Missing translation for {label!r} in {path}")
