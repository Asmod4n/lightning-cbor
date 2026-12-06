# What the guards share. A guard is a check that stops a session at the moment of a mistake that a session made
# before. Each guard names the rule that it keeps, so the session reads the rule where it breaks it.
import hashlib, json, os, subprocess, sys

repository = os.environ.get("CLAUDE_PROJECT_DIR") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
build_root = os.environ.get("CBOR_BUILD_ROOT", "/home/user/lightning-cbor-build")
paths_that_the_tests_cover = ("include", "test", "cmake", "CMakeLists.txt")
words_that_are_not_written = ("seam", "spell", "slots")


def the_event():
    return json.load(sys.stdin)


def allowances():
    return os.path.join(repository, ".git", "allowed-by-the-owner")


def allowed_names():
    try:
        return open(allowances()).read().split()
    except OSError:
        return []


def refuse_unless_the_owner_allowed(findings):
    """For an event before a tool runs. Each finding is a pair of the name of its guard and its text. The call is
    refused, and the owner is not asked: the session takes a way that no guard finds. A session that needs the
    exception asks the owner in its answer, and the owner writes "erlaubt <name>" in a message; the guard at the
    message of the owner records that word, and it passes the guard of that name once."""
    names = allowed_names()
    left = []
    for name, text in findings:
        if name in names:
            names.remove(name)
        else:
            left.append("guard %s: %s" % (name, text))
    if len(names) != len(allowed_names()):
        open(allowances(), "w").write("\n".join(names))
    if left:
        left.append("A guard is not passed by another spelling of the same act. Take a way that no guard finds. Where "
                    "the work needs the exception, ask the owner in the answer; the owner passes a guard once with "
                    "the message: erlaubt <name of the guard>")
        print("\n".join(left), file=sys.stderr)
        sys.exit(2)
    sys.exit(0)


def stop_with(findings):
    """For an event that has no question to the owner. Exit code 2 gives the findings to the session, and the
    session cannot end its turn before it has repaired them."""
    if findings:
        print("\n".join("guard %s: %s" % f for f in findings), file=sys.stderr)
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
