#!/usr/bin/env python3
"""Input storage, C day creation, and compatibility with standalone Go days."""

import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request


ROOT = Path(__file__).resolve().parents[1]
KEYS_ENV = ROOT.parent.parent / "config/keys.env"
MAX_INPUT = 32 * 1024 * 1024


def date_value(year, day):
    if not re.fullmatch(r"[0-9]{4}", year) or not 2015 <= int(year) <= 9999:
        raise ValueError("year must be between 2015 and 9999")
    if not re.fullmatch(r"[0-9]{1,2}", day) or not 1 <= int(day) <= 25:
        raise ValueError("day must be between 1 and 25")
    return int(year), int(day)


def cache_path(year, day, *, example=False):
    suffix = "_example" if example else ""
    return ROOT / "inputs" / str(year) / f"day{day:02}{suffix}.txt"


def legacy_path(year, day):
    return ROOT / "src" / str(year) / f"day{day}"


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise ValueError("input request redirected; check your AoC session")


def session_token():
    token = os.environ.get("AOC_SESSION")
    if token is None:
        if "AOC_SESSION_FILE" in os.environ:
            token = Path(os.environ["AOC_SESSION_FILE"]).read_text().strip()
        elif KEYS_ENV.is_file():
            for line in KEYS_ENV.read_text().splitlines():
                assignment = re.fullmatch(r"\s*(?:export\s+)?AOC_SESSION\s*=\s*(.*?)\s*", line)
                if assignment:
                    try:
                        values = shlex.split(assignment[1], comments=True)
                    except ValueError:
                        raise ValueError("invalid AOC_SESSION assignment in config/keys.env") from None
                    if len(values) != 1:
                        raise ValueError("AOC_SESSION in config/keys.env must contain one cookie value")
                    token = values[0]
    if token is None:
        raise ValueError("add AOC_SESSION=<session-cookie-value> to MergeSource config/keys.env")
    token = token.strip()
    if not re.fullmatch(r"[0-9a-fA-F]+", token):
        raise ValueError("AoC session must contain only the cookie's hexadecimal value")
    return token


def prepare_input(year, day, *, download=False):
    destination = cache_path(year, day)
    if destination.is_file():
        return destination
    destination.parent.mkdir(parents=True, exist_ok=True)
    lock = destination.with_suffix(".lock")
    try:
        descriptor = os.open(lock, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    except FileExistsError:
        raise ValueError(f"input retrieval already in progress; if interrupted remove {lock}") from None
    try:
        os.close(descriptor)
        if destination.is_file():
            return destination
        old_input = legacy_path(year, day) / "input.txt"
        if old_input.is_file() and not download:
            data = old_input.read_bytes()
        else:
            token = session_token()
            request = urllib.request.Request(
                f"https://adventofcode.com/{year}/day/{day}/input",
                headers={"Cookie": "session=" + token,
                         "User-Agent": "LordMartron94/Advent-of-Code-2 input downloader"},
            )
            try:
                with urllib.request.build_opener(NoRedirect).open(request, timeout=30) as response:
                    if response.status != 200 or response.headers.get_content_type() != "text/plain":
                        raise ValueError("AoC did not return puzzle input; check login and puzzle unlock")
                    data = response.read(MAX_INPUT + 1)
            except urllib.error.HTTPError as error:
                status = error.code
                error.close()
                raise ValueError(f"AoC returned HTTP {status}; check session and puzzle unlock") from None
            except urllib.error.URLError:
                raise ValueError("could not reach adventofcode.com; no input was cached") from None
        if not data or len(data) > MAX_INPUT or data.lstrip().lower().startswith((b"<!doctype html", b"<html")):
            raise ValueError("input is empty, HTML, or exceeds the 32 MiB limit")
        with tempfile.NamedTemporaryFile(dir=destination.parent, delete=False) as stream:
            temporary = Path(stream.name)
            try:
                stream.write(data)
                stream.flush()
                os.fsync(stream.fileno())
                stream.close()
                # Publish a complete file without replacing another process's input.
                os.link(temporary, destination)
            finally:
                temporary.unlink(missing_ok=True)
        return destination
    finally:
        lock.unlink(missing_ok=True)


def new_day(year, day):
    destination = ROOT / "solutions" / str(year) / f"day{day:02}" / f"a_y{year}_day{day:02}.c"
    destination.parent.mkdir(parents=True, exist_ok=True)
    template = (ROOT / "templates/a_day.c.in").read_text()
    with destination.open("x") as stream:
        stream.write(template.replace("@YEAR@", str(year)).replace("@DAY@", f"{day:02}"))
    subprocess.run(["clang-format", "-i", str(destination)], check=True)
    print(destination)
    print("Rebuild with make TARGET=aoc from MergeSource, then restart the REPL.")


def run_go(year, day, input_file):
    directory = legacy_path(year, day)
    if not (directory / "main.go").is_file():
        raise ValueError(f"no Go solution for {year} day {day}")
    source_input = Path(input_file).resolve() if input_file else prepare_input(year, day)
    if not source_input.is_file():
        raise ValueError(f"input file not found: {source_input}")
    cache = ROOT / ".cache"
    cache.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="go-", dir=cache) as temporary:
        working = Path(temporary)
        environment = go_workspace(directory, working, source_input)
        executable = working / ("solution.exe" if os.name == "nt" else "solution")
        # Only the compiler is throttled; the solution keeps the caller's GOMAXPROCS.
        result = subprocess.run(["go", "build", "-p=2", "-mod=readonly", "-o", str(executable), "."],
                                cwd=directory, env={"GOMAXPROCS": "2", **environment},
                                stdin=subprocess.DEVNULL, check=False)
        if result.returncode:
            return result.returncode
        return subprocess.run([str(executable)], cwd=directory, env=environment,
                              stdin=subprocess.DEVNULL, check=False).returncode


def go_workspace(directory, working, source_input):
    """A throwaway workspace for one day, so running it never depends on the editor's go.work."""
    modules = sorted((ROOT / "libs").glob("*/go.mod"))
    modules += [directory / "go.mod"]
    versions = []
    for module in modules:
        match = re.search(r"(?m)^go\s+(\d+)\.(\d+)(?:\.(\d+))?", module.read_text())
        if match:
            versions.append(tuple(int(part or 0) for part in match.groups()))
    version = max(versions, default=(1, 25, 0))
    environment = os.environ.copy()
    environment["GOTOOLCHAIN"] = "local"
    environment["AOC_INPUT_FILE"] = str(source_input)
    environment.setdefault("GOCACHE", str(ROOT / ".cache/go-build"))
    workspace = working / "go.work"
    workspace.write_text("go " + ".".join(map(str, version)) + "\nuse (\n" +
                         "".join('  "' + str(module.parent) + '"\n' for module in modules) + ")\n")
    environment["GOWORK"] = str(workspace)
    return environment


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["list-go", "new", "fetch", "prepare", "run-go"])
    parser.add_argument("year", nargs="?")
    parser.add_argument("day", nargs="?")
    parser.add_argument("input", nargs="?")
    args = parser.parse_args()
    try:
        if args.action == "list-go":
            days = []
            for main_file in (ROOT / "src").glob("[0-9][0-9][0-9][0-9]/day*/main.go"):
                try:
                    year, day = date_value(main_file.parent.parent.name, main_file.parent.name[3:])
                    days.append((year, day))
                except ValueError:
                    continue
            for year, day in sorted(days):
                print(f"{year} {day:02} go")
            return 0
        year, day = date_value(args.year or "", args.day or "")
        if args.action == "new":
            new_day(year, day)
        elif args.action == "run-go":
            return run_go(year, day, args.input)
        else:
            print(prepare_input(year, day, download=args.action == "fetch"))
        return 0
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        print(f"aoc: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
