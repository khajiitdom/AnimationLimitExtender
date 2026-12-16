"""Simulate MO2's single-file execution. Does not need Skyrim, Qt, or MO2."""
import sys
import unittest
from pathlib import Path
from types import ModuleType
from unittest.mock import Mock, patch

PLUGIN = Path(__file__).resolve().parents[1] / "ALE_Pandora_5000.py"


class StartupTests(unittest.TestCase):
    def test_embedded_execution(self):
        # MO2 inherits the name __main__ and may have arbitrary host arguments.
        for argv in ([], ["ModOrganizer.exe"], ["ModOrganizer.exe", "--instance", "Skyrim"]):
            with self.subTest(argv=argv), patch.object(sys, "argv", argv):
                ns = {"__name__": "__main__", "__file__": str(PLUGIN)}
                with patch("argparse.ArgumentParser.parse_args", side_effect=AssertionError("unexpected CLI")):
                    exec(compile(PLUGIN.read_bytes(), str(PLUGIN), "exec"), ns)
                self.assertTrue(callable(ns["createPlugin"]))
                self.assertNotIn("main", ns)

    def test_factory_and_cancel(self):
        mo = ModuleType("mobase")
        mo.IPluginTool = type("IPluginTool", (), {"_parentWidget": lambda self: None})
        mo.VersionInfo = lambda *values: values
        widgets = Mock()
        widgets.QFileDialog.getExistingDirectory.return_value = ""
        modules = {"mobase": mo, "PyQt6": ModuleType("PyQt6"), "PyQt6.QtGui": Mock(),
                   "PyQt6.QtCore": Mock(), "PyQt6.QtWidgets": widgets}
        ns = {"__name__": "__main__", "mobase": mo}
        with patch.dict(sys.modules, modules):
            exec(compile(PLUGIN.read_bytes(), str(PLUGIN), "exec"), ns)
            plugin = ns["createPlugin"]()
            organizer = Mock()
            self.assertTrue(plugin.init(organizer))
            self.assertEqual(plugin.name(), "ALE Pandora 5000")
            self.assertEqual(plugin.version(), (0, 1, 1))
            widgets.QFileDialog.getExistingDirectory.assert_not_called()
            plugin.display()
            widgets.QFileDialog.getExistingDirectory.assert_called_once()
            self.assertEqual(organizer.mock_calls, [])


if __name__ == "__main__":
    unittest.main()
