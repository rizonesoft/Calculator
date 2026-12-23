#!/usr/bin/env python3
"""Make GitHub's About box say what app.json says: the line, the address and exactly the listed topics.

    python3 tools/about.py

It needs `gh`, signed in as somebody who may change the repository.
"""
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


class AboutError(Exception):
    pass


def ask(command, text=None):
    """What a command says. The word for word answer of gh is in the error."""
    done = subprocess.run(command, cwd=ROOT, input=text, capture_output=True, text=True, encoding='utf-8', timeout=60)
    if done.returncode:
        raise AboutError(f'{" ".join(command[:3])}: {done.stderr.strip() or done.returncode}')
    return done.stdout


def said(where, run):
    data = json.loads(run(['gh', 'api', f'repos/{where}']))
    return {'full_name': data['full_name'], 'description': data['description'] or '',
            'homepage': data['homepage'] or '', 'topics': sorted(data['topics'])}


def write(where, facts, run):
    text = {name: facts[name] for name in ('description', 'homepage')}
    run(['gh', 'api', '-X', 'PATCH', f'repos/{where}', '--input', '-'], json.dumps(text))
    run(['gh', 'api', '-X', 'PUT', f'repos/{where}/topics', '--input', '-'], json.dumps({'names': facts['topics']}))


def follow(manifest, run=ask):
    """What GitHub said before, and what it says now. Nothing is written into a repository that is not this one."""
    page = manifest['page']
    where = (page['repository'] or '').removeprefix('https://github.com/')
    origin = re.sub(r'^(?:https://(?:[^@/]+@)?github\.com/|git@github\.com:)|(?:\.git)?/?$', '',
                    run(['git', 'remote', 'get-url', 'origin']).strip())
    if not where or where != origin or where.split('/')[-1] != manifest['name']:
        raise AboutError(f'app.json names {where or "no repository"} and origin is {origin}: nothing was changed')
    old = said(where, run)
    if old['full_name'] != where:
        raise AboutError(f'GitHub calls {where} {old["full_name"]}: nothing was changed')
    want = {'full_name': where, 'description': page['line'], 'homepage': page['address'] or '',
            'topics': sorted(page['topics'])}
    if old == want:
        return old, old
    try:
        write(where, want, run)
        now = said(where, run)
        if now != want:
            raise AboutError(f'GitHub kept {now}')
        return old, now
    except (AboutError, subprocess.TimeoutExpired, ValueError, KeyError) as error:
        try:
            write(where, old, run)
            back = said(where, run) == old
        except (AboutError, subprocess.TimeoutExpired, ValueError, KeyError):
            back = False
        state = 'the old values are back' if back else f'the old values are NOT all back: {json.dumps(old)}'
        raise AboutError(f'{error}; {state}') from None


if __name__ == '__main__':
    try:
        before, after = follow(json.loads((ROOT / 'app.json').read_text(encoding='utf-8')))
    except AboutError as error:
        sys.exit(f'about: {error}')
    print('before', json.dumps(before, ensure_ascii=False))
    print('now   ', json.dumps(after, ensure_ascii=False) if after != before else 'the same')
