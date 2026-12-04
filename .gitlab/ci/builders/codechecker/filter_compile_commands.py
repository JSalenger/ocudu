#!/usr/bin/env python3

# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

"""Reduce a compilation database to the translation units affected by a change set.

A translation unit is kept when the preprocessor reports that it depends on a changed file, when its compile command
differs from the one in the base database, or when its dependencies cannot be computed. No object files are produced.
"""

import argparse
import json
import os
import re
import shlex
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

# Flags that select or redirect compiler output, followed by the number of arguments they consume.
_OUTPUT_FLAGS = {"-o": 1, "-c": 0, "-MD": 0, "-MMD": 0, "-MF": 1, "-MT": 1, "-MQ": 1, "-MP": 0}


def _entry_args(entry):
    if "arguments" in entry:
        return list(entry["arguments"])
    return shlex.split(entry["command"])


def _entry_key(entry):
    return os.path.realpath(os.path.join(entry["directory"], entry["file"]))


def _deps_command(args):
    out = []
    skip = 0
    for arg in args:
        if skip:
            skip -= 1
            continue
        if arg in _OUTPUT_FLAGS:
            skip = _OUTPUT_FLAGS[arg]
            continue
        # Joined forms such as -o<file> or -MF<file>.
        if any(arg.startswith(f) and len(arg) > len(f) for f in ("-o", "-MF", "-MT", "-MQ")):
            continue
        out.append(arg)
    # -M rather than -MM: headers reached through -isystem directories must not be dropped.
    return out + ["-M", "-w"]


def _parse_make_rule(text, directory):
    # Make rules continue lines with a trailing backslash and escape spaces in paths.
    body = text.replace("\\\n", " ")
    _, _, prereqs = body.partition(": ")
    paths = [p.replace("\\ ", " ") for p in re.split(r"(?<!\\)\s+", prereqs.strip()) if p]
    return {os.path.realpath(os.path.join(directory, p)) for p in paths}


def _dependencies(entry):
    """Returns the set of files the translation unit reads, or None when the preprocessor fails."""
    proc = subprocess.run(
        _deps_command(_entry_args(entry)), cwd=entry["directory"], capture_output=True, text=True, check=False
    )
    if proc.returncode != 0:
        return None, proc.stderr
    return _parse_make_rule(proc.stdout, entry["directory"]), ""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database", help="Compilation database of the changed revision")
    parser.add_argument("output", help="Path of the reduced compilation database")
    parser.add_argument("--root", required=True, help="Repository root the changed file paths are relative to")
    parser.add_argument("--changed", required=True, help="File listing one changed path per line")
    parser.add_argument("--base", help="Compilation database of the base revision")
    parser.add_argument("--jobs", type=int, default=os.cpu_count())
    args = parser.parse_args()

    with open(args.database, encoding="utf-8") as f:
        entries = json.load(f)
    if not entries:
        print(f"ERROR: {args.database} holds no translation units", file=sys.stderr)
        return 1

    root = os.path.realpath(args.root)
    with open(args.changed, encoding="utf-8") as f:
        changed = {os.path.realpath(os.path.join(root, line.strip())) for line in f if line.strip()}

    base_commands = {}
    if args.base:
        with open(args.base, encoding="utf-8") as f:
            # A source compiled by several targets has one entry per target.
            for e in json.load(f):
                base_commands.setdefault(_entry_key(e), set()).add(tuple(_entry_args(e)))

    keep = [False] * len(entries)
    pending = []
    n_cmd_changed = 0
    for i, entry in enumerate(entries):
        key = _entry_key(entry)
        if key in changed:
            keep[i] = True
        elif args.base is not None and tuple(_entry_args(entry)) not in base_commands.get(key, ()):
            keep[i] = True
            n_cmd_changed += 1
        else:
            pending.append(i)

    n_failed = 0
    if changed:
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results = pool.map(lambda i: (i, _dependencies(entries[i])), pending)
            for i, (deps, err) in results:
                if deps is None:
                    # Unknown dependencies: analyse it rather than risk missing an affected unit.
                    keep[i] = True
                    n_failed += 1
                    print(f"WARNING: dependency scan failed for {entries[i]['file']}:\n{err}", file=sys.stderr)
                elif deps & changed:
                    keep[i] = True

    reduced = [e for e, k in zip(entries, keep) if k]
    with open(args.output, "w", encoding="utf-8") as f:
        json.dump(reduced, f, indent=2)

    print(
        f"Kept {len(reduced)}/{len(entries)} translation units "
        f"(scanned={len(pending) if changed else 0}, command changed={n_cmd_changed}, scan failed={n_failed})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
