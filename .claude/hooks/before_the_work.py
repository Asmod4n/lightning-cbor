# Runs when the owner sends a message. Its output stands beside the message, where the session reads it: the goals
# of the owner, from the state. The owner keeps goals and no list of rules, because a session read the rules and
# broke them all the same; what a machine can check is a guard.
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

print("The goals of the owner for this repository (state.sql on the branch state):")
print("\n".join(guard.the_goals()))
