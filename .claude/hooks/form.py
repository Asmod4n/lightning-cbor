# Prints the form that the owner asks of the work. A session runs it when it wants to read a rule again:
#   python3 .claude/hooks/form.py              the titles of every rule, by part
#   python3 .claude/hooks/form.py code         the rules for code, each with its text
#   python3 .claude/hooks/form.py session      the rules for the work of a session, each with its text
#   python3 .claude/hooks/form.py "a word"     each rule whose title or text holds the word
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

asked = " ".join(sys.argv[1:])
rows = guard.the_state().execute("SELECT part, title, text FROM form ORDER BY number").fetchall()
parts = sorted({part for part, _, _ in rows})
if not asked:
    for part, title, _ in rows:
        print("%s: %s" % (part, title))
elif asked in parts:
    for part, title, text in rows:
        if part == asked:
            print("%s%s" % (title, ": " + text if text else ""))
else:
    for part, title, text in rows:
        if asked.lower() in (title + " " + text).lower():
            print("%s: %s%s" % (part, title, ": " + text if text else ""))
