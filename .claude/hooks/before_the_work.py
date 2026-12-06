# Runs when the owner sends a message. Its output stands beside the message, where the session reads it. It holds the
# rules about judgement that no machine can check and that a session broke more than once.
print("""Facts about this repository, for the turn that starts now:
- The message of the owner is the next task. Work that runs now stops for it, unless the message says otherwise. A session that went on with its own plan after an answer of the owner did the wrong work for hours.
- The state of the project is the file state.sql on the branch state, one entry for each of six topics. A session reads the entry of its topic before a block of work and changes that entry after it; it adds no row.
- A change larger than one small test file starts as a plan that a second agent reviews. A question of speed is answered by a measurement of this session, never by an estimate.
- The owner reads on a phone: an answer is short, in German with the programming terms in English, with its one question last.
- The work stands on dev. Each green step is committed and pushed. Nothing goes to main without the word of the owner.""")
