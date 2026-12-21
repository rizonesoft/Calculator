#!/usr/bin/env python3
"""Whether Impossible SDK has what a Need of the plan waits for: exit 0 when it has.

    python3 tools/sdk_ready.py caption    the probe of that Need in todo/plan.json
    python3 tools/sdk_ready.py --pinned caption    whether the SDK this program is built with has it

tools/sdk_needs.json lists what is needed. It is looked for in one commit, the SDK's main on GitHub, never in its
working files, where a run may be in the middle of something, or with --pinned in the commit of sdk.json. Main is fetched when the last look is ten minutes old;
without a network the last one fetched is used. What is missing is printed.
"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("IMPOSSIBLE_SDK_REPO", ROOT.parent / "SDK"))


MARK = ROOT / "build/sdk-fetched"


def git(*arguments, seconds=3):
    clean = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    try:
        done = subprocess.run(["git", "-C", str(SDK), *arguments], capture_output=True, text=True, encoding="utf-8",
                              timeout=seconds, stdin=subprocess.DEVNULL, env={**clean, "GIT_TERMINAL_PROMPT": "0"})
    except (OSError, subprocess.TimeoutExpired):
        return None
    return done.stdout if done.returncode == 0 else None


def newest():
    """A reader of files in the commit that is the SDK's main now. The probe has ten seconds in all."""
    if not MARK.is_file() or time.time() - MARK.stat().st_mtime > 600:
        if git("fetch", "--porcelain", "origin", "main", seconds=5) is not None:
            MARK.parent.mkdir(exist_ok=True)
            MARK.touch()
    return at((git("rev-parse", "origin/main") or "").strip())


def at(commit):
    return lambda path: (git("show", f"{commit}:{path}") if commit else None) or ""


def missing(need, read):
    """The sections of the SDK's plan that `need` waits for and that are not stamped."""
    plan = read("todo/implementation-plan.md")
    if not plan:
        return [f"no Impossible SDK to ask in {SDK}"]
    return [section for section in need["sections"] if not re.search(rf"^\| \[x\] +\| {section} +\|", plan, re.M)]


def request_ready(receipt, green):
    commits = receipt.get('landed')
    return (receipt.get('state') == 'done' and receipt.get('taker') == 'impossible/apps'
            and isinstance(commits, list) and bool(commits) and bool(re.fullmatch('[0-9a-f]{40}', green))
            and all(isinstance(c, str) and re.fullmatch('[0-9a-f]{7,40}', c)
                    and git('merge-base', '--is-ancestor', c, green) is not None for c in commits))


REQUESTS = {
    'restore': ('1797845163806663-0f8da3',),
    'clipboard': ('1797878640076239-0ef456', '1797879218750426-e55bba'),
}


def delivered(need, pinned):
    try:
        receipts = []
        for request in REQUESTS[need]:
            receipt = json.loads(subprocess.check_output(
                ['helio', '--as', 'impossible/calculator', 'show', request, '--keep', '--json'],
                cwd=ROOT, timeout=4))
            if receipt.get('state') != 'done':
                return False
            receipts.append(receipt)
        if pinned:
            commit = json.loads((ROOT / 'sdk.json').read_text(encoding='utf-8'))['commit']
        else:
            newest()
            commit = subprocess.check_output(
                ['gh', 'run', 'list', '--workflow', 'build.yml', '--branch', 'main', '--status', 'success',
                 '--limit', '1', '--json', 'headSha', '--jq', '.[0].headSha'], cwd=SDK, text=True, timeout=5).strip()
        sections = ['D05 T01 §27'] if need == 'restore' else ['D05 T01 §12']
        return all(request_ready(r, commit) for r in receipts) and not missing({'sections': sections}, at(commit))
    except (OSError, ValueError, subprocess.SubprocessError):
        return False


def main(arguments):
    needs = json.loads((ROOT / "tools/sdk_needs.json").read_text(encoding="utf-8"))
    pinned = arguments[:1] == ["--pinned"]
    arguments = arguments[pinned:]
    if len(arguments) == 1 and arguments[0] in REQUESTS:
        ready = delivered(arguments[0], pinned)
        print('ready' if ready else f'missing: SDK {arguments[0]} delivery and stamp')
        return not ready
    if len(arguments) != 1 or arguments[0] not in needs:
        raise SystemExit(f"usage: sdk_ready.py [--pinned] {'|'.join(needs)}")
    lacks = missing(needs[arguments[0]], at(json.loads((ROOT / "sdk.json").read_text(encoding="utf-8"))["commit"]) if pinned else newest())
    print("\n".join(f"missing: {what}" for what in lacks) or "ready")
    return bool(lacks)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
