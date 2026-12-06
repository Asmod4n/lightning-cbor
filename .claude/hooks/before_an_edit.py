# Runs before each edit of a file. An edit that a guard finds is refused; the owner passes a guard once with the
# message "erlaubt <name>".
import re, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

event = guard.the_event()
tool_input = event.get("tool_input", {})
path = tool_input.get("file_path", "")
text = tool_input.get("content") or tool_input.get("new_string") or ""
relative = os.path.relpath(path, guard.repository) if path else ""
findings = []
if relative == ".claude" or relative.startswith(".claude/"):
    findings.append(("guards", "%s: the guards stand here" % relative))

if not relative.startswith(".."):
    found = [w for w in guard.words_that_are_not_written if re.search(r"\b%s\w*" % w, text, re.I)]
    if found and not relative.startswith(".claude"):
        findings.append(("words", "%s: these words are not written: %s" % (relative, ", ".join(found))))
    if relative.endswith(".md") and relative != "CLAUDE.md":
        findings.append(("markdown", "%s: CLAUDE.md is the only Markdown file of the repository" % relative))
    if relative.startswith("include/"):
        forms = (
            (r"\b(reinterpret_cast|const_cast)\b", "no cast between types: a value does not change its type without a check"),
            (r"\[\[maybe_unused\]\]", "no [[maybe_unused]]: declare the variable where it is used"),
            (r"#\s*pragma\b(?!\s+once)", "no pragma: a warning is repaired, never turned off"),
            (r"\bassert\s*\(", "no assert in the code: a wrong use does not compile or throws std::logic_error"),
            (r"\.at\(|\bsubstr\(", "no at() and no substr() in include/: the one bounds check is split_at"),
            (r"\b(memcpy|memmove|memset|memcmp|strlen|malloc|free|printf)\s*\(", "no C function where C++ has the concept"),
            (r"\bgoto\b", "goto counts as C"),
            (r"\bnew\b\s+\w|\bdelete\b\s+\w", "the library makes no heap allocation of its own"),
            (r"std::(simd|experimental::simd)", "std::simd forces SIMD where the compiler knows that it does not pay: it enters "
                                                "the tree only as a measured special form that the owner has seen"),
        )
        for pattern, rule in forms:
            if re.search(pattern, text):
                findings.append(("code", "%s: %s" % (relative, rule)))
        body = text.split("\n")
        comments = [l for l in body if re.match(r"\s*//(?!/)", l)]
        if comments and "#pragma once" not in text and not text.lstrip().startswith("//"):
            findings.append(("comment", "%s: code outside the tests carries no comment, except the first lines of a "
                             "header and the documentation comment (///) of a public declaration" % relative))
    if relative.startswith(("include/", "test/", "bench/", "interop/")) and re.search(r"\bstatic_cast<void>", text):
        findings.append(("code", "%s: no cast to void to hide a result" % relative))
guard.refuse_unless_the_owner_allowed(findings)
