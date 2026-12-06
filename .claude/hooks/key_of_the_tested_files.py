# Prints the path of the stamp that says: the tests passed for the files as they stand now. test/run.sh writes
# the stamp after a run of its two default builds that passed, and the guard before a push to dev looks for it.
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guard

print(guard.stamp_of(guard.key_of_the_tested_files()))
