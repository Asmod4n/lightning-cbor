# Runs before each shell command of a session. A command that a guard finds goes to the owner, who allows it or
# refuses it; the session cannot pass the guard alone.
import re, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

command = guard.the_event().get("tool_input", {}).get("command", "")
findings = []
steps = re.split(r"&&|\|\||;|\n", command)

for step in steps:
    words = step.split()
    if words[:2] == ["git", "push"] or (len(words) > 3 and words[0] == "git" and words[1] == "-C" and words[3] == "push"):
        arguments = [w for w in words[words.index("push") + 1:] if w not in ("-q", "-u", "--quiet", "--set-upstream")]
        arguments = arguments[:arguments.index("2>&1")] if "2>&1" in arguments else arguments
        arguments = arguments[:arguments.index("|")] if "|" in arguments else arguments
        if arguments not in (["origin", "dev"], ["origin", "state"]):
            findings.append("a push has one form: `git push origin dev` or `git push origin state`. Every other push waits for "
                            "the owner (no push to main, no force, no other branch). This command has: git push " + " ".join(arguments))
        elif arguments == ["origin", "dev"]:
            changed = guard.git("diff", "--name-only", "origin/dev", "HEAD", "--", *guard.paths_that_the_tests_cover).strip()
            dirty = guard.git("status", "--porcelain", "--", *guard.paths_that_the_tests_cover).strip()
            if changed and dirty:
                findings.append("the working tree differs from the commit in files that the tests cover. Commit or take back first:\n" + dirty)
            elif changed and not os.path.exists(guard.stamp_of(guard.key_of_the_tested_files())):
                findings.append("only green goes to dev. No run of `timeout 300 test/run.sh` (g++-16 and clang++-23, no arguments) "
                                "passed for the files as they stand now. Run it, then push.")
    if re.search(r"\brm\b", step) and "$" in step:
        findings.append("rm takes no variable: write the path out in the command.")
    if words[:1] == ["docker"]:
        findings.append("a container runs in podman.")
    if re.search(r"(^|\s)sleep\s", step):
        findings.append("a session waits on a run and does not poll: wait on the process, or let the run end the turn. No sleep.")

if re.search(r"(2|&)>\s*/dev/null", command):
    findings.append("nothing sends stderr to /dev/null: let the error be seen, or send it to a file that is read.")
if re.search(r"\bgit\b.*\bcommit\b", command):
    if re.search(r"co-authored-by|claude\.ai|generated with|claude-session|anthropic", command, re.I):
        findings.append("nothing points at a tool: a commit message names no assistant, no session and no link to one.")
    found = [w for w in guard.words_that_are_not_written if re.search(r"\b%s\w*" % w, command, re.I)]
    if found:
        findings.append("these words are not written, also not in a commit message: " + ", ".join(found))
for runner in ("test/run.sh", "bench/function.sh", "interop/run.sh", "check.sh"):
    for step in steps:
        if runner in step and not re.search(r"\btimeout\s+\d+", step) and not re.search(r"\b(cat|sed|grep|head|tail|ls|git|chmod)\b", step.split(runner)[0]):
            findings.append("an experiment ends after five minutes: start %s as `timeout 300 %s ...`." % (runner, runner))
if re.search(r"\.claude\b", command) and not re.fullmatch(r"\s*(cat|ls|grep|head|tail|wc|sed -n)\b[^;&|>]*", command):
    findings.append("this command names .claude, where the guards stand. A change of a guard needs the word of the owner.")
if re.search(r"--no-verify|core\.hooksPath|\bgit\b.*\b(reset\s+--hard|rebase|filter-branch|commit\s+--amend)\b", command):
    findings.append("this command rewrites history or turns a check off.")
guard.ask_the_owner(findings)
