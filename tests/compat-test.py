#!/usr/bin/env python3
"""Regression checks for the compatibility oracle itself."""
import contextlib
import io
import os
import unittest
from unittest.mock import patch

from compat import check, environment, require_value


class HarnessTests(unittest.TestCase):
    def test_environment(self):
        with patch.dict(os.environ, {"KINIT": "must-not-load.k", "KONA_NO_IR": "1"}):
            self.assertNotIn("KINIT", environment(False))
            self.assertNotIn("KONA_NO_IR", environment(False))
            self.assertNotIn("KINIT", environment(True))
            self.assertEqual(environment(True)["KONA_NO_IR"], "1")

    def test_value_guard(self):
        for output in (b"", b"\n", b"value error\nfoo\n^\n\n",
                       b"type error\r\n"):
            with self.subTest(output=output), self.assertRaises(ValueError):
                require_value(output)
        for output in (b'"type error"\n', b'(1\n "type")\n', b'""\n',
                       b'!0\n', b'\x60"error"\n'):
            self.assertEqual(require_value(output), output)

    def test_invalid_oracle_never_passes(self):
        with patch("compat.run", side_effect=ValueError("invalid expected")) as mocked:
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(check("k", [("bad", "bad", "bad")], "test"), 1)
            mocked.assert_called_once_with("k", "bad", True)

    def test_checks_both_modes_not_only_parity(self):
        for values in ((b"1\n", b"2\n", b"2\n"),
                       (b"1\n", b"1\n", b"2\n"),
                       (b"1\n", b"2\n", b"1\n")):
            with patch("compat.run", side_effect=values) as mocked:
                with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(check("k", [("bad", "source", "expected")], "test"), 1)
                self.assertEqual([c.args for c in mocked.call_args_list],
                                 [("k", "expected", True), ("k", "source", False),
                                  ("k", "source", True)])

    def test_exact_string_whitespace(self):
        with patch("compat.run", side_effect=(b'" a "\n', b'" a"\n', b'" a "\n')):
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(check("k", [("space", "source", "expected")], "test"), 1)


if __name__ == "__main__":
    unittest.main()
