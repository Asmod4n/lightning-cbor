# Runs when the owner sends a message. Its output stands beside the message, where the session reads it: the goals
# of the owner, from the state. The owner keeps goals and no list of rules, because a session read the rules and
# broke them all the same; what a machine can check is a guard. A line "erlaubt <name>" in the message passes the
# guard of that name once; only this check, which runs on the words of the owner, records it.
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard, re

message = guard.the_event().get("prompt", "")
names = re.findall(r"(?im)^\s*erlaubt:?\s+([a-z]+)\s*$", message)
if names:
    open(guard.allowances(), "a").write("\n".join(names) + "\n")
    print("The owner passes these guards once: " + ", ".join(names))

print("The goals of the owner for this repository (state.sql on the branch state):")
print("\n".join(guard.the_goals()))
