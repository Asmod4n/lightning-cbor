# Prints the goals of the owner. A session runs it when it wants to read them again: python3 .claude/hooks/goals.py
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

print(guard.where_the_goals_of_the_account_stand)
print("\n".join(guard.the_goals()))
