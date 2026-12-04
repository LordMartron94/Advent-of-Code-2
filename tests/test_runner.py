#!/usr/bin/env python3
"""Focused offline checks for the runner, input transactions, and legacy dispatch."""

from email.message import Message
import importlib.util
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch, Mock
import urllib.error


BINARY = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else None
FIXTURE = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else None
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("aoc_tools", ROOT / "tools/aoc.py")
helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(helper)


class InputTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="aoc-input-")
        self.root = Path(self.temporary.name)
        self.root_patch = patch.object(helper, "ROOT", self.root)
        self.root_patch.start()
        self.environment = patch.dict(os.environ, {"AOC_SESSION": "a" * 128})
        self.environment.start()

    def tearDown(self):
        self.environment.stop()
        self.root_patch.stop()
        self.temporary.cleanup()

    def response(self, data=b"  synthetic data\n\n", content_type="text/plain", status=200):
        response = io.BytesIO(data)
        response.status = status
        response.headers = Message()
        response.headers["Content-Type"] = content_type
        return response

    def test_download_is_exact_private_and_cached(self):
        opener = Mock()
        opener.open.return_value = self.response()
        with patch.object(helper.urllib.request, "build_opener", return_value=opener):
            result = helper.prepare_input(2024, 25, download=True)
            self.assertEqual(result.read_bytes(), b"  synthetic data\n\n")
            self.assertEqual(result.stat().st_mode & 0o777, 0o600)
            self.assertEqual(helper.prepare_input(2024, 25, download=True), result)
        self.assertEqual(opener.open.call_count, 1)
        request = opener.open.call_args.args[0]
        self.assertEqual(request.full_url, "https://adventofcode.com/2024/day/25/input")
        self.assertEqual(request.get_header("Cookie"), "session=" + "a" * 128)

    def test_legacy_input_is_reused_without_network_or_cookie(self):
        source = helper.legacy_path(2025, 1) / "input.txt"
        source.parent.mkdir(parents=True)
        source.write_bytes(b" keep spaces \n")
        with patch.object(helper, "session_token", side_effect=AssertionError("unexpected authentication")):
            result = helper.prepare_input(2025, 1)
        self.assertEqual(result.read_bytes(), source.read_bytes())

    def test_bad_responses_never_publish_or_leave_lock(self):
        for data, content_type, status in [(b"", "text/plain", 200),
                                            (b"<html>login", "text/plain", 200),
                                            (b"login", "text/html", 200),
                                            (b"unavailable", "text/plain", 404)]:
            with self.subTest(data=data):
                opener = Mock()
                opener.open.return_value = self.response(data, content_type, status)
                with patch.object(helper.urllib.request, "build_opener", return_value=opener):
                    with self.assertRaises(ValueError):
                        helper.prepare_input(2024, 1, download=True)
                self.assertFalse(helper.cache_path(2024, 1).exists())
                self.assertFalse(helper.cache_path(2024, 1).with_suffix(".lock").exists())

    def test_http_failure_hides_server_body_and_cookie(self):
        opener = Mock()
        opener.open.side_effect = urllib.error.HTTPError("https://adventofcode.com", 403, "secret", {}, None)
        with patch.object(helper.urllib.request, "build_opener", return_value=opener):
            with self.assertRaisesRegex(ValueError, "HTTP 403"):
                helper.prepare_input(2026, 1, download=True)
        self.assertFalse(helper.cache_path(2026, 1).exists())

    def test_redirects_are_rejected(self):
        with self.assertRaises(ValueError):
            helper.NoRedirect().redirect_request(None, None, 302, "", {}, "https://example.com/")

    def test_input_limit_is_enforced(self):
        opener = Mock()
        opener.open.return_value = self.response(b"123456")
        with patch.object(helper, "MAX_INPUT", 5), patch.object(helper.urllib.request, "build_opener", return_value=opener):
            with self.assertRaises(ValueError):
                helper.prepare_input(2024, 1, download=True)
        self.assertFalse(helper.cache_path(2024, 1).exists())

    def test_lock_prevents_parallel_download(self):
        destination = helper.cache_path(2024, 1)
        destination.parent.mkdir(parents=True)
        destination.with_suffix(".lock").touch()
        with self.assertRaisesRegex(ValueError, "already in progress"):
            helper.prepare_input(2024, 1, download=True)

    def test_session_file_and_invalid_session(self):
        session = self.root / "session"
        session.write_text("abc123\n")
        with patch.dict(os.environ, {"AOC_SESSION_FILE": str(session)}):
            os.environ.pop("AOC_SESSION", None)
            self.assertEqual(helper.session_token(), "abc123")
        with patch.dict(os.environ, {"AOC_SESSION": "bad\r\nCookie: injected"}):
            with self.assertRaises(ValueError):
                helper.session_token()

    def test_mergesource_keys_env_is_parsed_without_execution(self):
        keys = self.root / "keys.env"
        marker = self.root / "must-not-exist"
        keys.write_text(f'UNRELATED=$(touch {marker})\nexport AOC_SESSION="abc123" # private\n')
        os.environ.pop("AOC_SESSION", None)
        with patch.object(helper, "KEYS_ENV", keys), patch.dict(os.environ):
            os.environ.pop("AOC_SESSION_FILE", None)
            self.assertEqual(helper.session_token(), "abc123")
            self.assertFalse(marker.exists())
            os.environ["AOC_SESSION"] = "def456"
            self.assertEqual(helper.session_token(), "def456")

    def test_malformed_keys_env_never_exposes_secrets(self):
        keys = self.root / "keys.env"
        keys.write_text('AOC_SESSION="secret unfinished\n')
        os.environ.pop("AOC_SESSION", None)
        with patch.object(helper, "KEYS_ENV", keys), patch.dict(os.environ):
            os.environ.pop("AOC_SESSION_FILE", None)
            with self.assertRaisesRegex(ValueError, "invalid AOC_SESSION assignment") as error:
                helper.session_token()
        self.assertNotIn("secret unfinished", str(error.exception))

    def test_scaffold_does_not_overwrite(self):
        (self.root / "templates").mkdir()
        shutil.copyfile(ROOT / "templates/a_day.c.in", self.root / "templates/a_day.c.in")
        with patch("sys.stdout", new_callable=io.StringIO):
            helper.new_day(2024, 25)
        source = self.root / "solutions/2024/day25/a_y2024_day25.c"
        self.assertIn("aoc_y2024_day25_solve", source.read_text())
        self.assertIn("aoc_runtime_create()", source.read_text())
        self.assertNotIn("@YEAR@", source.read_text())
        self.assertNotIn("@DAY@", source.read_text())
        with self.assertRaises(FileExistsError):
            helper.new_day(2024, 25)

    def test_date_boundaries(self):
        self.assertEqual(helper.date_value("2024", "25"), (2024, 25))
        for year, day in [("2014", "1"), ("2024", "26"), ("2026", "0"), ("../../", "1"), ("2024", "-1")]:
            with self.assertRaises(ValueError):
                helper.date_value(year, day)


@unittest.skipUnless(BINARY, "pass the aoc binary path to test CLI/REPL")
class RunnerTests(unittest.TestCase):
    def invoke(self, *arguments, text=None, binary=None):
        result = subprocess.run([str(binary or BINARY), *arguments], input=text, capture_output=True,
                                text=True, cwd=tempfile.gettempdir(), timeout=60)
        self.assertGreaterEqual(result.returncode, 0, result.stderr)
        return result

    def test_list_includes_years_and_legacy_go(self):
        result = self.invoke("list")
        self.assertEqual(result.returncode, 0, result.stderr)
        for entry in ["2024 01 c", "2026 01 c", "2025 01 go", "2025 12 go"]:
            self.assertIn(entry, result.stdout)

    @unittest.skipUnless(FIXTURE, "pass the fixture runner path to test the starting template")
    def test_starting_template_reports_automatic_day_and_cleans_up(self):
        with tempfile.TemporaryDirectory(prefix="aoc-template-") as temporary:
            source = Path(temporary) / "input.txt"
            source.write_text("example input\n")
            command = f'run 2099 8 --input="{source}"'
            result = self.invoke(text=f'{command}\n{command}\nlist\nquit\n', binary=FIXTURE)
            self.assertEqual(result.returncode, 0, result.stderr)
            for part in (1, 2):
                self.assertEqual(result.stdout.count(f"Day 08 | Part {part} | Result: 0"), 2)
            for label in ("Input Parsing", "Part 1", "Part 2", "Total execution"):
                self.assertIn(label, result.stdout)
            self.assertEqual(result.stderr.count("2099 day 08 is not implemented yet"), 2)
            self.assertIn("2099 25 c", result.stdout)

            result = self.invoke("run", "2099", "8", f"--input={source}", binary=FIXTURE)
            self.assertEqual(result.returncode, 1)
            self.assertIn("2099 day 08 is not implemented yet", result.stderr)

    @unittest.skipUnless(FIXTURE, "pass the fixture runner path to test native dispatch")
    def test_native_failure_and_quoted_path(self):
        # The fixture day keeps this independent of which real puzzle days are still unfinished.
        with tempfile.TemporaryDirectory(prefix="aoc runner ") as temporary:
            source = Path(temporary) / "input with spaces.txt"
            source.write_bytes(b"! synthetic \n\n")
            result = self.invoke("run", "2099", "25", "--lang=c", f"--input={source}", binary=FIXTURE)
            self.assertEqual(result.returncode, 1)
            self.assertIn("fixture failure requested", result.stderr)
            result = self.invoke(text=f'run 2099 25 --input="{source}"\nlist\nquit\n', binary=FIXTURE)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("fixture failure requested", result.stderr)
            self.assertIn("2025 12 go", result.stdout)

    def test_bad_commands_are_recoverable(self):
        result = self.invoke(text="run 2014 1\nrun 2024 26\nrun 2024 1 --lang=rust\nlist\nhelp\nquit\n")
        self.assertEqual(result.returncode, 0)
        self.assertIn("2026 01 c", result.stdout)
        self.assertIn("fetch YEAR DAY", result.stdout)
        self.assertIn("Language must be c or go", result.stderr)

    def test_cli_rejects_invalid_options_and_missing_days(self):
        for arguments in [("run", "2024", "25", "--lang=c"), ("run", "2024", "25", "--lang=go"),
                          ("run", "2024", "1", "--lang=rust"), ("list", "--input=x"),
                          ("run", "2024", "1", "--lang=c", "--lang=go"),
                          ("run", "2024", "1", "--unknown=x"), ("run", "2024", "0"),
                          ("run", "2024", "1", "--lang=c", "--input=/nonexistent/aoc-file")]:
            with self.subTest(arguments=arguments):
                result = self.invoke(*arguments)
                self.assertEqual(result.returncode, 1)
                self.assertTrue(result.stderr)

    @unittest.skipUnless(shutil.which("go"), "Go toolchain unavailable")
    def test_real_legacy_solution_and_repl_stdin_ownership(self):
        with tempfile.TemporaryDirectory(prefix="aoc-go-") as temporary:
            source = Path(temporary) / "rotations.txt"
            source.write_text("L50\nR1\n")
            result = self.invoke(text=f'run 2025 1 --lang=go --input="{source}"\nlist\nquit\n')
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("Answer Part 1: 1", result.stdout)
            self.assertIn("Answer Part 2: 1", result.stdout)
            self.assertIn("2025 12 go", result.stdout)
            self.assertNotIn("AoC helper failed", result.stderr)


if __name__ == "__main__":
    unittest.main()
