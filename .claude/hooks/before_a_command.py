# Runs before each shell command of a session. A command that a guard finds is refused; the owner passes a guard
# once with the message "erlaubt <name>".
import re, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

command = guard.the_event().get("tool_input", {}).get("command", "")
findings = []
steps = re.split(r"&&|\|\||;|\n", command)
reads_only = re.fullmatch(r"\s*(cat|ls|grep|head|tail|wc|sed -n)\b[^;&|>]*", command) is not None

for step in steps:
    words = step.split()
    if "push" in words and words[:1] == ["git"]:
        arguments = [w for w in words[words.index("push") + 1:] if w not in ("-q", "-u", "--quiet", "--set-upstream")]
        for end in ("2>&1", "|", ")"):
            arguments = arguments[:arguments.index(end)] if end in arguments else arguments
        if arguments not in (["origin", "dev"], ["origin", "state"]):
            findings.append(("push", "a push is `git push origin dev` or `git push origin state`; this one is: git push "
                             + " ".join(arguments)))
        elif arguments == ["origin", "dev"]:
            changed = guard.git("diff", "--name-only", "origin/dev", "HEAD", "--", *guard.paths_that_the_tests_cover).strip()
            dirty = guard.git("status", "--porcelain", "--", *guard.paths_that_the_tests_cover).strip()
            if changed and dirty:
                findings.append(("green", "the working tree differs from the commit in files that the tests cover:\n" + dirty))
            elif changed and not os.path.exists(guard.stamp_of(guard.key_of_the_tested_files())):
                findings.append(("green", "only green goes to dev: no run of `timeout 300 test/run.sh` with no argument "
                                 "passed for the files as they stand now"))
    if re.search(r"\brm\b", step) and "$" in step:
        findings.append(("rm", "rm takes no variable: write the path out"))
    if words[:1] == ["docker"]:
        findings.append(("podman", "a container runs in podman"))
    if re.search(r"(^|\s)sleep\s", step):
        findings.append(("sleep", "a session waits on its run and does not poll with sleep"))
    for runner in ("test/run.sh", "bench/function.sh", "interop/run.sh"):
        if runner in step and not re.search(r"\btimeout\s+\d+", step) and not re.search(r"\b(cat|sed|grep|head|tail|ls|git|chmod|wc)\b", step.split(runner)[0]):
            findings.append(("timeout", "a run ends after five minutes: timeout 300 %s ..." % runner))

if re.search(r"(2|&)>\s*/dev/null", command):
    findings.append(("stderr", "nothing sends stderr to /dev/null"))
if re.search(r"\bgit\b.*\bcommit\b", command):
    if re.search(r"co-authored-by|claude\.ai|generated with|claude-session|anthropic", command, re.I):
        findings.append(("attribution", "a commit message names no assistant, no session and no link to one"))
    found = [w for w in guard.words_that_are_not_written if re.search(r"\b%s\w*" % w, command, re.I)]
    if found:
        findings.append(("words", "these words are not written: " + ", ".join(found)))
if re.search(r"--no-verify|core\.hooksPath|\bgit\b.*\b(reset\s+--hard|rebase|filter-branch|commit\s+--amend)\b", command):
    findings.append(("history", "this command rewrites history or turns a check off"))
if (re.search(r"\.claude\b", command) and not reads_only) or "allowed-by-the-owner" in command:
    findings.append(("guards", "this command names the guards or the record of what the owner allowed"))
guard.refuse_unless_the_owner_allowed(findings)
