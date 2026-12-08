# What the guards share. The owner keeps goals and no rules. A guard says when an act of a session does not keep a
# goal, stops the act, and gives the goals to the session again.
import hashlib, json, os, subprocess, sys

repository = os.environ.get("CLAUDE_PROJECT_DIR") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
build_root = os.environ.get("CBOR_BUILD_ROOT", "/home/user/lightning-cbor-build")
paths_that_the_tests_cover = ("include", "test", "cmake", "CMakeLists.txt")


def the_event():
    return json.load(sys.stdin)


def send_back_to_the_goals(findings):
    """Each finding is a pair: the number of the goal that the act does not keep, and what the guard saw. Exit code 2
    stops the act and gives the text to the session: what it did, and the goals again, whole, so that the session
    reads them before it goes on."""
    if not findings:
        sys.exit(0)
    for number, text in findings:
        print("This does not keep goal %d: %s" % (number, text), file=sys.stderr)
    print("Read the goals again before the next step, and do the work in the way that they say. A goal that this act "
          "does not keep stands whole, each other goal with its first sentence (all of them: python3 .claude/hooks/goals.py):",
          file=sys.stderr)
    broken = {number for number, _ in findings}
    for number, text in the_numbered_goals():
        print("goal %d: %s" % (number, text if number in broken else first_sentence_of(text)), file=sys.stderr)
    sys.exit(2)


def first_sentence_of(text):
    end = text.find(". ")
    return text if end < 0 else text[:end + 1]


def git(*arguments):
    return subprocess.run(("git", "-C", repository) + arguments, capture_output=True, text=True).stdout


def key_of_the_tested_files():
    """One hash over the content of every file that the tests cover, as it stands in the working tree."""
    names = git("ls-files", "-co", "--exclude-standard", "--", *paths_that_the_tests_cover).splitlines()
    digest = hashlib.sha256()
    for name in sorted(names):
        path = os.path.join(repository, name)
        if os.path.isfile(path):
            digest.update(name.encode() + b"\0" + open(path, "rb").read() + b"\0")
    return digest.hexdigest()


def stamp_of(key):
    return os.path.join(build_root, "green", key)


def the_goals():
    """The goals of the owner, as the state holds them. The goals are what a session works towards; there is no
    list of rules beside them."""
    return ["goal %d: %s" % row for row in the_numbered_goals()]


def the_numbered_goals():
    return the_state().execute("SELECT number, text FROM goal ORDER BY number").fetchall()


def the_state():
    import sqlite3
    db = sqlite3.connect(":memory:")
    db.executescript(git("show", "state:state.sql"))
    return db


def the_form(part):
    """The rules of the owner for one part of the work, as the state holds them: (title, text) of each rule."""
    return the_state().execute("SELECT title, text FROM form WHERE part = ? ORDER BY number", (part,)).fetchall()


def stamp_of_the_form(session):
    return os.path.join(build_root, "form", session or "no-session")
