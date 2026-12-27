# Runs before each shell command of a session. Where a command does not keep a goal of the owner, it stops the
# command and gives the goals to the session again.
import re, os, subprocess, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

owner_decides_and_green_steps_are_saved = guard.the_owner_decides_and_green_steps_are_saved
measure_and_say_what_was_checked = guard.measure_do_not_guess
the_branches_of_this_repository = 12
command = guard.the_event().get("tool_input", {}).get("command", "")
findings = []
paths_that_clang_tidy_reads = ("include", "src", "test/install", "test/clang_tidy.sh", ".clang-tidy")


def take_no_finding_of_clang_tidy(*changed):
    """clang-tidy reads the whole library in some seconds. It runs where the step saves or pushes a change of it."""
    if not guard.git("diff", "--name-only", *changed, "--", *paths_that_clang_tidy_reads).strip():
        return
    lint = subprocess.run([os.path.join(guard.repository, "test", "clang_tidy.sh")], capture_output=True, text=True)
    if lint.returncode != 0:
        findings.append((guard.correct_by_construction,
                         "clang-tidy has findings in the library, and no step is saved or pushed with one "
                         "(test/clang_tidy.sh). Repair each one, or prove that it is no fault:\n" +
                         "\n".join((lint.stdout + lint.stderr).splitlines()[-20:])))


for step in re.split(r"&&|\|\||;|\n", command):
    words = step.split()
    if words[:2] == ["git", "commit"]:
        take_no_finding_of_clang_tidy("HEAD")
    if "push" in words and words[:1] == ["git"]:
        arguments = [w for w in words[words.index("push") + 1:] if w not in ("-q", "-u", "--quiet", "--set-upstream")]
        for end in ("2>&1", "|", ")"):
            arguments = arguments[:arguments.index(end)] if end in arguments else arguments
        if arguments not in (["origin", "dev"], ["origin", "state"]):
            findings.append((the_branches_of_this_repository,
                             "the session pushes dev and state; every other push is a decision of the owner. This one is: "
                             "git push " + " ".join(arguments)))
            if arguments[-1:] and arguments[-1].split(":")[-1] in ("main", "refs/heads/main"):
                tree_of_no_file = guard.git("hash-object", "-t", "tree", "/dev/null").strip()
                take_no_finding_of_clang_tidy(tree_of_no_file)
        elif arguments == ["origin", "dev"]:
            read_by_clang_tidy = guard.git("diff", "--name-only", "origin/dev", "HEAD", "--", *paths_that_clang_tidy_reads).strip()
            if read_by_clang_tidy and not os.path.exists(guard.stamp_of(guard.key_of_the_tested_files()) + "-clang-tidy"):
                findings.append((guard.correct_by_construction,
                                 "no run of `test/clang_tidy.sh all` passed for the files as they stand in this commit"))
            changed = guard.git("diff", "--name-only", "origin/dev", "HEAD", "--", *guard.paths_that_the_tests_cover).strip()
            dirty = guard.git("status", "--porcelain", "--", *guard.paths_that_the_tests_cover).strip()
            if changed and (dirty or not os.path.exists(guard.stamp_of(guard.key_of_the_tested_files()))):
                findings.append((owner_decides_and_green_steps_are_saved,
                                 "a step is pushed when it is green, and no run of `test/run.sh` passed "
                                 "for the files as they stand in this commit"))
    if re.search(r"\brm\b", step) and "$" in step:
        findings.append((owner_decides_and_green_steps_are_saved,
                         "the session does its work alone, and rm with a variable is not possible here: it gives the "
                         "owner a question or the session an error. Write the path out in the command"))
if re.search(r"--no-verify|\bgit\b.*\b(reset\s+--hard|rebase|filter-branch|commit\s+--amend|push\s+.*--force)\b", command):
    findings.append((owner_decides_and_green_steps_are_saved, "a saved step is not rewritten or thrown away without the owner"))
sources = r"(include|test|bench|interop)/"
writes_by_a_script = (re.search(r"\b(sed\s+(-[a-zA-Z]*\s+)*-[a-zA-Z]*i|perl\s+-[a-zA-Z]*i)", command) or
                      (re.search(r"\bpython3?\b", command) and re.search(r"open\([^)]*['\"]w['\"]\)|\.write_text\(", command)))
if writes_by_a_script and re.search(sources, command):
    findings.append((owner_decides_and_green_steps_are_saved,
                     "a script in the shell rewrites source files. The guard of an edit does not see such a change. Change "
                     "a file with the Edit tool; a rename or a change of many files goes through clangd, clang-tidy or a "
                     "tool on the AST in the build image, and the session says which tool before the run"))
if re.search(r"(2|&)>\s*/dev/null", command):
    findings.append((measure_and_say_what_was_checked,
                     "an error that goes to /dev/null is not seen, so the session cannot say what was checked"))
guard.send_back_to_the_goals(findings)
