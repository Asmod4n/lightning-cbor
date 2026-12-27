# Runs after each tool call of a session. It adds one to the counter of each path that the call names, in a SQLite
# database outside the repository. It sees the paths in the call, and not the files that a program opens by itself.
# The most used paths: python3 .claude/hooks/after_a_file_access.py
import contextlib, datetime, json, os, re, sqlite3, sys

database = os.environ.get("FILE_ACCESS_DATABASE", "/home/user/file-accesses.sqlite")
seconds_to_wait_for_a_lock = 5
rows_of_the_report = 40


def paths_named_by(event):
    call = event.get("tool_input", {})
    directory = event.get("cwd", "/")
    named = [call[key] for key in ("file_path", "path", "notebook_path") if isinstance(call.get(key), str)]
    words = re.split(r"[\s;|&<>()'\"=:,]+", call.get("command", "")) if event.get("tool_name") == "Bash" else []
    found = {os.path.normpath(os.path.join(directory, word)) for word in named + [w for w in words if "/" in w or "." in w]}
    return sorted(path for path in found if len(path) > 1 and os.path.exists(path))


with contextlib.closing(sqlite3.connect(database, timeout=seconds_to_wait_for_a_lock)) as connection, connection:
    connection.execute("CREATE TABLE IF NOT EXISTS access(path TEXT PRIMARY KEY, count INTEGER NOT NULL, last TEXT NOT NULL)")
    if sys.stdin.isatty() or not (text := sys.stdin.read().strip()):
        for row in connection.execute("SELECT count, last, path FROM access ORDER BY count DESC LIMIT ?", (rows_of_the_report,)):
            print(*row)
    else:
        now = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
        connection.executemany("INSERT INTO access VALUES(?, 1, ?) ON CONFLICT(path) DO UPDATE SET count = count + 1, last = excluded.last",
                               [(path, now) for path in paths_named_by(json.loads(text))])
