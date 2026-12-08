# Runs before each edit of a file. Where the new text of a header does not keep a goal of the owner, it stops the
# edit and gives the goals to the session again.
import re, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

correct_by_construction = 2
what_the_standard_library_has_is_not_built = 7
a_special_optimisation_is_measured_and_decided = 8
guard_event = guard.the_event()
tool_input = guard_event.get("tool_input", {})
path = tool_input.get("file_path", "")
text = tool_input.get("content") or tool_input.get("new_string") or ""
relative = os.path.relpath(path, guard.repository) if path else ""
forms = (
    (correct_by_construction, r"\b(reinterpret_cast|const_cast)\b", "a cast between types: the compiler can no longer see a wrong use"),
    (correct_by_construction, r"#\s*pragma\b(?!\s+once)", "a pragma: it turns off what the compiler would say"),
    (correct_by_construction, r"\[\[maybe_unused\]\]", "[[maybe_unused]]: it turns off what the compiler would say"),
    (correct_by_construction, r"\bassert\s*\(", "an assert: a wrong use must not compile, or one function of the standard library checks it"),
    (correct_by_construction, r"\b(memcpy|memmove|memset|memcmp|strlen|malloc|free|printf)\s*\(|\bgoto\b", "a C function or goto written by hand"),
    (correct_by_construction, r"\.at\(|\bsubstr\(|\bdata\(\)\s*\+", "a bounds check or a pointer step written by hand, beside the one check that exists"),
    (what_the_standard_library_has_is_not_built, r"\bnew\b\s+\w|\bdelete\b\s+\w", "new or delete: the library has no heap of its own"),
    (a_special_optimisation_is_measured_and_decided, r"std::(simd|experimental::simd)", "std::simd: a form for one case enters the tree after its measurement and the word of the owner"),
)

# The form of the code stands in the state. A session forgets it, so the first edit of code in a session, and the
# first edit after two hours, is stopped once: the session reads the form and then makes the edit again.
code = ("include/", "test/", "bench/", "interop/", "cmake/")
two_hours = 2 * 3600
if relative.startswith(code) or relative == "CMakeLists.txt":
    import time
    stamp = guard.stamp_of_the_form(guard_event.get("session_id", ""))
    if not os.path.exists(stamp) or time.time() - os.path.getmtime(stamp) > two_hours:
        os.makedirs(os.path.dirname(stamp), exist_ok=True)
        open(stamp, "w").close()
        print("Before this edit, read the form that the owner asks of code. Then make the edit again; it will pass.",
              file=sys.stderr)
        for title, _ in guard.the_form("code"):
            print("- " + title, file=sys.stderr)
        print("The text of a rule: python3 .claude/hooks/form.py \"a word of its title\". The rules for the work of a "
              "session: python3 .claude/hooks/form.py session", file=sys.stderr)
        sys.exit(2)

findings = []
if relative.startswith("include/"):
    findings = [(goal, "%s gets %s" % (relative, what)) for goal, pattern, what in forms if re.search(pattern, text)]
guard.send_back_to_the_goals(findings)
