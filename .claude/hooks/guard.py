# What the guards share. A guard is a check that stops a session at the moment of a mistake that a session made
# before. Each guard names the rule that it keeps, so the session reads the rule where it breaks it.
import hashlib, json, os, subprocess, sys

repository = os.environ.get("CLAUDE_PROJECT_DIR") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
build_root = os.environ.get("CBOR_BUILD_ROOT", "/home/user/lightning-cbor-build")
paths_that_the_tests_cover = ("include", "test", "cmake", "CMakeLists.txt")
words_that_are_not_written = ("seam", "spell", "slots")


def the_event():
    return json.load(sys.stdin)


def ask_the_owner(findings):
    """For an event before a tool runs. The owner sees each finding and allows the call or refuses it, so a session
    cannot pass a guard without the word of the owner."""
    if findings:
        print(json.dumps({"hookSpecificOutput": {"hookEventName": "PreToolUse", "permissionDecision": "ask",
                                                 "permissionDecisionReason": "\n".join("guard: " + f for f in findings)}}))
    sys.exit(0)


def stop_with(findings):
    """For an event that has no question to the owner. Exit code 2 gives the findings to the session, and the
    session cannot end its turn before it has repaired them."""
    if findings:
        print("\n".join("guard: " + f for f in findings), file=sys.stderr)
        sys.exit(2)
    sys.exit(0)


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
    import sqlite3
    db = sqlite3.connect(":memory:")
    db.executescript(git("show", "state:state.sql"))
    return ["goal %d: %s" % row for row in db.execute("SELECT number, text FROM goal ORDER BY number")]
