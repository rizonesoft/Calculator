#!/usr/bin/env python3
"""Make GitHub's About box say what app.json says: the line, the address and exactly the listed topics.

    python3 tools/about.py

It needs `gh`, signed in as somebody who may change the repository. If GitHub refuses a part, or somebody or something
ends this halfway, the old values are written back. Only a program that is killed outright, or a computer that goes off,
cannot do that: the old values stand on the screen by then, and the next run sets every part.
"""
import json
from pathlib import Path
import re
import signal
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
WHERE = 'rizonesoft/Calculator'  # the only repository that this ever writes to
ORIGIN = re.compile(r'(?:https://(?:[^@/\s]+@)?github\.com/|git@github\.com:|ssh://git@github\.com/)'
                    rf'{WHERE}(?:\.git)?/?')


class AboutError(Exception):
    pass


def ask(command, text=None):
    """What a command says. The word for word answer of gh is in the error."""
    done = subprocess.run(command, cwd=ROOT, input=text, capture_output=True, text=True, encoding='utf-8', timeout=60)
    if done.returncode:
        raise AboutError(f'{" ".join(command[:3])}: {done.stderr.strip() or done.returncode}')
    return done.stdout


def said(run):
    data = json.loads(run(['gh', 'api', f'repos/{WHERE}']))
    return {'full_name': data['full_name'], 'description': data['description'] or '',
            'homepage': (data['homepage'] or '').rstrip('/'), 'topics': sorted(data['topics'])}


def write(facts, run):
    text = {name: facts[name] for name in ('description', 'homepage')}
    run(['gh', 'api', '-X', 'PATCH', f'repos/{WHERE}', '--input', '-'], json.dumps(text))
    run(['gh', 'api', '-X', 'PUT', f'repos/{WHERE}/topics', '--input', '-'], json.dumps({'names': facts['topics']}))


# Ctrl+C, `kill`, a closed terminal, and Ctrl+Break. Python ends at the last three without a word.
ENDS = [getattr(signal, name) for name in ('SIGINT', 'SIGTERM', 'SIGHUP', 'SIGBREAK') if hasattr(signal, name)]


def on_end(then):
    for number in ENDS:
        signal.signal(number, then)


def stop(number, _):
    on_end(signal.SIG_IGN)  # once is enough: nobody ends the way back
    raise KeyboardInterrupt(signal.Signals(number).name)


def follow(manifest, run=ask, say=lambda old: None):
    """What GitHub said before, which `say` gets ahead of the first write, and what it says now. Nothing is written into
    a repository that is not this one."""
    page = manifest['page']
    origin = run(['git', 'remote', 'get-url', 'origin']).strip()  # it can hold a password, so it is never shown
    if page['repository'] != f'https://github.com/{WHERE}' or not ORIGIN.fullmatch(origin):
        raise AboutError(f'app.json and origin do not both name {WHERE}: nothing was changed')
    old = said(run)
    if old['full_name'] != WHERE:
        raise AboutError(f'GitHub calls {WHERE} {old["full_name"]}: nothing was changed')
    want = {'full_name': WHERE, 'description': page['line'], 'homepage': (page['address'] or '').rstrip('/'),
            'topics': sorted(page['topics'])}
    say(old)
    if old == want:
        return old, old
    usual = [(number, signal.getsignal(number)) for number in ENDS]
    try:
        on_end(stop)
        write(want, run)
        now = said(run)
        if now != want:
            raise AboutError(f'GitHub kept {now}')
        return old, now
    except (Exception, KeyboardInterrupt) as error:
        on_end(signal.SIG_IGN)
        try:
            write(old, run)  # also what may have been written: an answer can be lost after the change was made
            back = said(run) == old
        except (Exception, KeyboardInterrupt):
            back = False
        state = 'the old values are back' if back else f'the old values are NOT all back: {json.dumps(old)}'
        raise AboutError(f'{str(error) or type(error).__name__}; {state}') from None
    finally:
        for number, handler in usual:
            signal.signal(number, handler)


if __name__ == '__main__':
    try:
        before, after = follow(json.loads((ROOT / 'app.json').read_text(encoding='utf-8')), say=lambda old: print(
            'before', json.dumps(old, ensure_ascii=False), flush=True))
    except AboutError as error:
        sys.exit(f'about: {error}')
    print('now   ', json.dumps(after, ensure_ascii=False) if after != before else 'the same')
