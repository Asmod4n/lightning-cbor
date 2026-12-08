#!/usr/bin/env python3
import sqlite3
import subprocess
import sys

BRANCH = "state"
FILE = "state.sql"
LINE_FEED = "\n"


def git(*arguments, text_in=None, may_fail=False):
    done = subprocess.run(["git", *arguments], input=text_in, stdout=subprocess.PIPE, text=True)
    if done.returncode != 0:
        if may_fail:
            return None
        raise SystemExit(f"git {' '.join(arguments)} failed with {done.returncode}")
    return done.stdout.strip()


def quote(value):
    if value is None:
        return "NULL"
    if isinstance(value, (int, float)):
        return repr(value)
    if LINE_FEED in str(value):
        raise SystemExit(f"a value holds a line feed: {str(value)[:60]!r}")
    return "'" + str(value).replace("'", "''") + "'"


def dump(db):
    out = ["PRAGMA foreign_keys=ON;", "BEGIN;"]
    tables = db.execute(
        "SELECT name, sql FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name"
    ).fetchall()
    for name, sql in tables:
        out.append(" ".join(sql.split()) + ";")
    for name, _ in tables:
        for row in db.execute(f'SELECT * FROM "{name}" ORDER BY 1'):
            out.append(f'INSERT INTO "{name}" VALUES(' + ",".join(quote(v) for v in row) + ");")
    out.append("COMMIT;")
    return LINE_FEED.join(out) + LINE_FEED


def load(text):
    db = sqlite3.connect(":memory:")
    db.executescript(text)
    return db


def tip():
    return git("rev-parse", "--verify", "-q", f"refs/heads/{BRANCH}", may_fail=True) or git(
        "rev-parse", "--verify", "-q", f"refs/remotes/origin/{BRANCH}", may_fail=True
    )


def load_newest_version_that_loads():
    start = tip()
    if start is None:
        raise SystemExit(f"no branch {BRANCH} exists")
    for commit in git("rev-list", start).split():
        text = git("show", f"{commit}:{FILE}", may_fail=True)
        if text is None:
            continue
        try:
            return load(text)
        except sqlite3.Error as error:
            print(f"{commit} does not load: {error}", file=sys.stderr)
    raise SystemExit("no version loads")


def commit_dump_to_branch(db, message):
    blob = git("hash-object", "-w", "--stdin", text_in=dump(db))
    parent = tip()
    kept = [] if parent is None else [e for e in git("ls-tree", parent).splitlines() if not e.endswith(f"\t{FILE}")]
    tree = git("mktree", text_in=LINE_FEED.join([*kept, f"100644 blob {blob}\t{FILE}"]) + LINE_FEED)
    if parent is not None and git("rev-parse", f"{parent}^{{tree}}") == tree:
        print("nothing changed")
        return
    parents = [] if parent is None else ["-p", parent]
    commit = git("commit-tree", tree, *parents, "-m", message)
    git("update-ref", f"refs/heads/{BRANCH}", commit)
    print(commit)


def print_rows(db, sql):
    for row in db.execute(sql):
        print(" | ".join("" if v is None else str(v) for v in row))


def main(arguments):
    match arguments:
        case ["import", path, message]:
            with open(path, encoding="utf-8") as file:
                commit_dump_to_branch(load(file.read()), message)
        case ["write", message]:
            db = load_newest_version_that_loads()
            db.executescript(sys.stdin.read())
            commit_dump_to_branch(db, message)
        case ["read", sql]:
            print_rows(load_newest_version_that_loads(), sql)
        case ["in-force"]:
            db = load_newest_version_that_loads()
            print_rows(db, "SELECT 'goal ' || number, text FROM goal ORDER BY number")
            print_rows(db, "SELECT text FROM task WHERE state = 'START'")
            print_rows(
                db,
                "SELECT 'topic ' || key, topic, substr(text, 1, instr(text || ' -- ', ' -- ') - 1) FROM decision ORDER BY key",
            )
            print_rows(db, "SELECT 'task ' || number, state, name FROM task WHERE state NOT IN ('DONE', 'START') ORDER BY number")
        case _:
            raise SystemExit("usage: state.py import FILE MESSAGE | write MESSAGE < SQL | read SQL | in-force")


main(sys.argv[1:])
