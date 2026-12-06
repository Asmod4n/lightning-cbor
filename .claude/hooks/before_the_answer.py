# Runs when a session wants to end its turn. It checks the answer that the owner will read on a phone.
import re, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

event = guard.the_event()
if event.get("stop_hook_active"):
    sys.exit(0)
answer = event.get("last_assistant_message") or ""
most_characters_of_an_answer = 1800
most_columns_of_a_table = 3
findings = []
if len(answer) > most_characters_of_an_answer:
    findings.append(("length", "the answer has %d characters, and one phone screen holds about %d. Say it shorter, with the question last."
                    % (len(answer), most_characters_of_an_answer)))
widest = max((line.count("|") - 1 for line in answer.splitlines() if line.strip().startswith("|")), default=0)
if widest > most_columns_of_a_table:
    findings.append(("table", "a table of %d columns does not fit the width of a phone: split it into several tables" % widest))
found = [w for w in guard.words_that_are_not_written if re.search(r"\b%s\w*" % w, answer, re.I)]
if found:
    findings.append(("words", "these words are not written, also not in an answer: " + ", ".join(found)))
guard.stop_with(findings)
