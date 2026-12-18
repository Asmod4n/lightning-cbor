# Runs when a session wants to end its turn. Where the answer is not the short answer that the account names, it stops
# the end of the turn and gives the goals to the session again.
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

an_answer_is_short_with_its_question_last = guard.an_answer_is_short
event = guard.the_event()
if event.get("stop_hook_active"):
    sys.exit(0)
answer = event.get("last_assistant_message") or ""
most_characters_of_an_answer = 1800
most_columns_of_a_table = 3
findings = []
if len(answer) > most_characters_of_an_answer:
    findings.append((an_answer_is_short_with_its_question_last, "the answer has %d characters, and the owner reads it on one "
                     "phone screen of about %d" % (len(answer), most_characters_of_an_answer)))
widest = max((line.count("|") - 1 for line in answer.splitlines() if line.strip().startswith("|")), default=0)
if widest > most_columns_of_a_table:
    findings.append((an_answer_is_short_with_its_question_last, "a table of %d columns does not fit the width of a phone" % widest))
guard.send_back_to_the_goals(findings)
