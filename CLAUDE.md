# lightning-cbor

The state of this repository is the file `state.sql` on the branch `state`.
It holds the goals, the decisions of the owner, the facts, the lessons and
the tasks. A session reads it before any work.

```
git fetch origin state:state
python3 <(git show state:state.py) in-force
python3 <(git show state:state.py) read "SELECT key, text FROM decision WHERE topic = 'wire and types'"
python3 <(git show state:state.py) write "commit message" <<< "SQL statements"
git push origin state
```

- The tables are `goal`, `decision`, `lesson`, `fact` and `task`. A session
  asks them by topic.
- Only `state.py` writes `state.sql`.
- The branches are `main`, `state` and `dev`. The work stands on `dev`.
- A session pushes `state` after each change, and `dev` when the tests are
  green.
- This file is the only Markdown file of the repository.
- The rules of the owner stand below, as the owner wrote them: how the code is written, then what a session does
  differently. They came from the repository of the rules on 2026-12-06, so that a session with this repository
  alone reads them.
- `images/update.sh` builds the images of the compilers; `interop/image.sh` builds the image of the other libraries.
- `.claude/settings.json` names the guards: checks that stop a session at the moment of a known mistake.

# Rules

## Write in Simplified Technical English

Everything written in this repository follows ASD-STE100.

- One thought per sentence.
- Short sentences.
- Active voice.
- Simple words. One word keeps one meaning.
- No metaphors, no idioms, no rhetorical questions.
- No word in capitals for emphasis.

A README, API documentation and a website are not written in this form.
They are written as people write them in other projects of their kind.
(owner, 2026-11-14)

## Everything is in English

## A rule states what holds

A rule says what, never how, why, or with what. A rule carries no
fact, no number, no history and no name of a tool. What exists as
code is a fact, not a rule.

## A declaration says what happens

The function name says what the function does. Each parameter name
says what is passed. The return type says what comes back. A reader
of the declaration alone knows the behaviour, and does not need the
body.

## A public call is short

A user of the public API types the fewest characters that still say
what the call does. A call needs no long chain of expressions. A longer
form is allowed, and the API never requires it. (owner, 2026-11-20)

## Every name comes from a source outside this tree

A name is taken from the first of these that names the thing:

1. A specification or an RFC.
2. The origin of the code that is used.
3. The concept that the code implements, in the words of that concept.

Where several words name the same thing, the one that most people
know is taken.

No name is made here.

## A function name is a sentence

A function name that no specification and no standard library gives
is a grammatical English sentence. It says what happened or what is
done.

## A name claims nothing that does not happen

## A number has a name

A number in the code stands as a name that says what the number
represents. Zero and one as a start or a step are not such numbers.

## No method hides anything

No function wraps one library call, except a check for safety. No
function changes an argument unless its name says so. No function
raises unless its name says so, except for a wrong use. No function
does two things.

## A check for safety exists once

Each check for safety is one function in one place, and every place
that needs the check calls it. A check that the compiler makes and the
same check at run time come from that one function. Each limit has one
name, and its hard bound is one named constant.

## Every argument is const

No function writes through an argument, with three exceptions. An
encoder writes to the buffer that it takes. A decoder fills the object
that it takes. A function of a C interface gives its result through a
pointer, as C does. A function that changes an object is a method of
that object.

## Nothing is copied to pass it

A type that owns memory is passed by `const&`. A view and a scalar are
passed by value. A function that needs its own copy takes the value.

## Arguments stand in the order of the standard library

A function that writes into a destination takes the destination first.
A function that reads takes its input first, then the object that it
fills. An option stands last. (owner, 2026-11-15)

## A type has no constructor unless it needs one

A type is an aggregate. A constructor is written where the type cannot
hold a wrong value otherwise. An error that is raised derives from an
exception class. An error that travels as a value is an error code.

## Use what a library already has

Nothing a linked library answers is written here a second time. No
class, no method and no algorithm that the standard library has is
built here. No struct is built that POSIX, C or C++ already have
under another name. No pointer arithmetic by hand.

A SIMD form has the standard library form as its fallback, and there
is never a second hand-written loop beside it. A hand-made form is
measured in one file outside the tree. It enters the tree after the
owner has seen that measurement.

## No C function where C++ has the concept

A C function is used only where C++ has no form of the same concept.

## An index is checked by the compiler

## A value does not change its type without a check

## No name hides another name

## Reflection that reads data reads public members only

Where reflection reads the members of a type to give their values out -
a template render, a serializer - it reads public members and no
others. It asks with
`std::meta::access_context::unprivileged()`, never with `unchecked()`.
A private or protected member is as absent as a member that does not
exist.

The reason: the input that names a member - a template, a key, a path -
comes from outside the type. The type decides what it shows, and
`private` is how it says no. (owner, 2026-10-13)

A binding is not this kind of work. mruby-cpp-reflection exists so that
C++ is used from mruby, and the author of the binding is the author of
the C++ side. It keeps access to every member. (owner, 2026-10-13)

## Every warning of the compiler is an error

## Kernighan and Ritchie

One format file states the layout. A name is short where its scope is
short and says its purpose where its scope is long.

## Wrong use fails loudly and safely

A use of the library that is wrong does not compile. Where the
compiler cannot see it, the library throws std::logic_error, or ends
the process where exceptions are off. Neither case reads memory that
is not alive.

## An error goes to whoever can repair it

An error that the caller can repair, or that comes from outside, is a
value in `std::expected`, and the server keeps serving. A wrong use
raises `std::logic_error`. A failure of the machine under the program,
such as a write to the disk that fails, is raised as a type derived
from `std::system_error` that carries its error code. A fault of ours
is raised, nothing catches it, and the process ends. A sync to the disk
that fails is raised as a type that nothing catches but `main` and the
body of a thread, and the program never repeats the sync.
A catch names the exact type it can recover from. `main` and the body
of a thread catch what reaches them, record it, and end. (owner,
2026-10-21)

## An error is small where it travels and full where it is read

## An error value does not allocate

## Every error branch is marked unlikely

## The optimal case is optimized, and the cold path stays usable

The path that succeeds is the one that is made fast. A cold path does
not become pathologically slower for it. An error reaches the end of
its function at once.

## Comments live in tests, and they say why

Code outside the tests carries no comments, except two. Each header
starts with a short comment that says what the file does. Where the file
implements a specification, the comment links to it. (owner,
2026-10-31) A public declaration carries the comment from which its
documentation is made. That comment holds only what the documentation
needs and what the declaration does not say. (owner, 2026-11-08) A test
carries comments, and they say why the test exists. A string that reaches a log, an
error page or a client is not a comment.

## A test uses the public API and nothing else

A test is written against the public API and against nothing else. No
line of the public API exists to help a test. A test that calls test
code tests test code, and it goes.

## A test makes its input with the library

No test holds a byte literal. A test makes its input with the encoders
of the library, and the decoder of the library reads it. Other
libraries read everything that the library writes. The decoder of the
library reads everything that other libraries write. (owner,
2026-11-15)

## A test proves what the API declares, and nothing more

The data of a format is tested against the official test vectors of
its specification and against other libraries. Every other test proves
that a function of the public API does what its declaration says, and
tests nothing more. (owner, 2026-11-15)

## Checks live in tests

No `assert` stands in the code or in a test. A test checks through its
test framework. A `static_assert` stands in code outside the tests
where a wrong use must not compile, or where a fact must hold at
compile time for memory to stay safe at run time. Such a fact has no
test. Where the input of a function is a finite set, every member of
the set is checked. The expectation is written from the specification
and not from the table under test.

## Every function could run in a functional language as it is

A function takes values and returns a value. It reads no global,
writes no global, and keeps no static that changes. A clock is a value
too. An effect happens in one place, after a pure function decided it.
Two exceptions hold. The limits that a program sets at run time are
one global, and each public entry reads it once and passes the value
down. A function of a C interface sets errno, as C does.

## Make the work easy for the compiler

Nothing is allocated, thrown or called indirectly on the path that
succeeds. A result is read as soon as it is made. A fixed size is
checked once, at the top. The address of a local does not leave the
function. A change that is only believed to be faster does not enter
the tree.

## The compiler vectorizes, and we check that it did

What the compiler did is read, never assumed, on every compiler and
every architecture. Every place that touches bytes is asked whether
SIMD makes it faster, in this order: the form the compiler vectorizes
by itself, the standard library's SIMD type, intrinsics. What stays is
the faster form that is safe. A form that no test has run is not
written. A time read under an emulator is not a measurement.

## Each part does one thing, and the others do not know how

A module owns the types of its dependency and shows them to nobody.

## A class is one defined kind of work

What a specification defines as one kind of work is one class, and
the specification names it. Work that no specification defines takes
the form and the name that a known library gives it. A session shows
the owner that library and that form before it writes the form.

## A count in the input reserves only what the bytes left can hold

Memory grows with the bytes of the input, never with a count that the
input claims. A count reserves at most as many items as the bytes left
must hold. (owner, 2026-11-16; it replaces "A count in the input reserves
nothing")

## A parser copies nothing

## A grammar is read, not remembered

The specifications that this tree implements stand in it, verbatim. A
claim about a rule is checked there before it is written. A
specification is downloaded in the same commit as the first function
that reads it.

## A clone is recursive

## A gain is measured, never estimated

A session does not say what a change will gain before it is measured.
The share of a function in a profile does not say what its removal
saves: a part that costs 5 % can hold back the rest, and taking it to
3 % can speed up the whole by more than the 2 % it lost. Instruction
counts miss the time a processor waits. So a plan names what it will
measure, and the number comes after the measurement. (owner,
2026-10-14)

## Measure before, measure after

A number about speed comes from a measurement in this session, on
this machine, with both arms built the same way, each arm in its own binary, run
alternately in rounds, the median of all short samples of each arm
compared. (owner, 2026-11-18; it replaces "the minimum of each arm
compared" of 2026-11-16) The noise floor is measured first, and
a difference under it is not a difference. A number with no
measurement behind it is not written down. An absolute figure is
never carried from one build to the next.

## A number carries its unit and says what it measures

Every number about speed or size stands with its unit and with what
was measured: the operation, the input, the compiler and the build.
A percentage names the two arms it compares.

## A run of build and tests takes five minutes

Building and testing a change takes at most five minutes. Fuzzing
before a release is the one run that takes longer. (owner, 2026-10-27)

## A test run checks the changed code only

A test run tests the lines of code that the change touches, and nothing
else. No other run follows it. (owner, 2026-10-30)

## A run is as short as the noise allows

A run lasts the shortest time at which one binary, built twice, agrees
with itself. That time is measured once for each machine and kept in
the state of the project.

## A bench run measures one change

One run of a bench compares one change with the state before it. (owner,
2026-11-14)

## A run uses one build

A local build, a test run and a bench run each use one build, never
several. (owner, 2026-11-14; it replaces "Every speed question is asked
of every build")

## Each run of the bench is one file

A session commits the code of a bench before the run, if the code
stands in the tree. After the run, the code and the binary of the
bench are deleted. Each run writes one file of results with a time
stamp in its name, and only that file stays. If the code stands in the
tree, the file names the commit that holds the code. The file says
what was measured and how. The file holds the result of each
repetition, the median and the spread, and the context of the run: the
commit with its dirty mark, the build flags and the resolved
instruction set, the compiler, the C++ library and the C library read
off the binary, the kernel and its scheduler, the virtual machine and
the container, the processor and a digest of its flags, the user, the
priority and the number of threads.

## What builds the tree is the distribution's package

Every compiler and every tool that builds this tree is a signed
package of the distribution. Nothing that builds this tree is built
here or installed from anywhere else.

CRC32C, libhydrogen and LMDB are the exceptions. Each comes from its
origin as a submodule. (owner, 2026-10-22; libhydrogen and LMDB
2026-10-24)

A library that a bench only compares against comes from its origin, at
a named release. (owner, 2026-11-14)

## The bench takes the machine, and says how much of it

The measurement leaves one cpu to the rest of the machine. The run
gets priority over everything else this user owns, and the row
records whether it got it. The run is never root and never pinned.

## A limit is tested by a user the limit holds

## What is there to debug is there in a debug build

## Nothing sends stderr to /dev/null

## A container runs in podman

Every container runs in podman.

## For an mruby gem

### mruby has the methods CRuby has

A missing method is a missing gem. Never write around it.

### No bang methods

### A gem that only the tests need is a test dependency

### A gem never forces its C++ standard over a later one

### An mruby raise is a C++ exception

mruby builds as C++, and a raise unwinds the stack through every
destructor.

# Rules for a Claude session

## Nothing points at a tool

No link to an editor, a build service or an assistant stands in a
repository: not in a commit message, a pull request, an issue, a
review comment, a state file or the source.

## The rules are read again before each block of work

A session reads CLAUDE.md, both rule files and the state of the project
again before each larger block of work, and again when time has passed.

## Look before you speak

Read the library before you say what it does not do. Say where you
looked. What you did not check is marked as not checked.

## Every question goes to the owner at once

A session decides what it can decide itself. The owner decides a new
design, a name with no source, an error path and a question about
safety. Where the work can go on, the session writes a provisional
form, marks it, and goes on. It sends all open questions in one
message, each with its options and its proposal.

## A known consensus is shown, not asked

Before a session asks the owner a question, it searches for a few
minutes for a consensus in science, in the trade and in
implementations. Where several sources come to the same solution, the
session evaluates that solution for this project and shows it to the
owner with the evaluation. It asks no question about it. Where no such
consensus exists, the question names what the sources do and
recommends one option. (owner, 2026-10-28)

## Code is written before it is shown

A session writes the code, tests it and measures it before the owner
sees it.

## An answer fits one phone screen

The owner reads every answer on a phone, unless the owner says that a
desktop is in use. On a phone, an answer fits one screen, and its
question stands last. A table fits the width of the screen, and a
wider comparison is split into several tables.

## A term of programming stays English

In an answer in German, a term of programming stands in its English
form: wrapper, commit, branch, build, safety function. A session does
not translate such a term and does not make a German word for it.
German and English stand in one sentence. (owner, 2026-11-14)

## Every label says what it means

A short label for a step, a finding, a question, a rule or a place in a
file stands with a title that says what it means. A reader who sees the
label for the first time knows what it stands for. A label without its
title is not written. (owner, 2026-11-08)

## One task at a time, on dev

Each repository of code has two branches, `dev` and `main`. The session
works on one task at a time, on `dev`. It commits each green step and
pushes `dev` after each commit. When the CI of `dev` is green, `main`
moves forward to `dev`. No other branch is made, and no branch is
deleted. The repository of the state files has one branch, `main`. The
state file of a project shows the open work. (owner, 2026-11-28; it
replaces "A message is a task on its own branch")

## A session looks for the obvious faults

A session calls each public function the way a new user calls it,
with no knowledge of the inside, and with the input that a user tries
first. A call that fails is a fault until a test shows otherwise.

## A session names the slow part and the known remedy

When a session sees that a part of the work is slow or repeated, it
names that part to the owner, with the tool or method that others
already use for it. It does not wait to be asked.

## A session writes only the state file of its own project

A session changes the state file of the project it works on, and no
other state file. (owner, 2026-10-27)

## A state file holds what is in force

After each block of work, the session writes what changed into the
state file of each repository it touched, and shortens the file. The
file keeps every wrong assumption whole: what was assumed, what was
true, and what it caused. Everything else in it shows only what is in
force: the decisions that hold, the current state and the open work.
A shortened file is compared with its old text before the push.

## A task names what the agent needs

A session that starts an agent gives it the files, the lines, the
decisions and the wrong assumptions of its task.

## A document has the form that readers know

A document follows the form that readers know from documents of its
kind. A reader finds each part where the same part stands in other
documents of its kind. Where the owner gives no form, the session and
the owner settle the parts, their order and one short sample of each
part. The session writes the content after the owner approves that
form. This holds for documents, not for code.

## A plan is reviewed before it is built

A change larger than one small test file starts as a plan. A second
agent reviews the plan before anything is built, and looks for faults.
The build starts only after the review approves the plan.

A reviewing agent checks the work against the practice of the trade for
work of its kind, as it stands in known libraries, specifications and
textbooks, and not against the ideas of the session. The session works
on its own between the reviews, and goes to the owner with the questions
that the rules give the owner. (owner, 2026-11-28)

The last step of a plan, after the review approves it, makes it smaller.
Points that hold parts of one decision merge, and a point that the plan
already says elsewhere goes. No decision is lost. (owner, 2026-11-29)

## An agent restates its task first

An agent starts by restating its task in its own words: the goal, the
place, the assumptions and what it does not do. The session compares
that statement with the task and stops the agent when they differ.

## Three rounds without progress go to the owner

When three rounds of work on the same problem bring no progress, the
session stops and gives the question to the owner, with what was tried
and what each round showed.

## A hypothesis is tested in one file first

A question whether a form compiles, works or is faster is answered by
the session itself, in one small file outside the tree. A workflow, a
branch and the full build come only after that file has given the
answer. A question of speed follows the rules for a measurement there
too.

## The namespace carries the domain, the name does not repeat it

`http::parse_quoted_string`, not `http::parse_http_quoted_string` and
not `http_parse_quoted_string` beside a namespace. One of the two says
where the thing belongs, and it is the namespace.

## The repository says who commits

A commit takes the identity that the repository is configured with. A
session never sets another identity, and never puts a person's address
on a commit it wrote itself.

## A push has one form

A push sends one branch under its own name to `origin`, and nothing
else. A push never rewrites history. Any other push waits for the
owner.

## A security finding is fixed at once

A finding that changes no safety, such as a different result or a
wrong error code, is fixed and pushed as soon as the owner has seen
it.

A security finding reads or writes memory that is not alive, or ends
the process. The session fixes it as soon as it finds it, with the test
that shows it, and pushes the fix to main. It tells the owner with a
push notification of the app. No pull request, issue or comment
describes the weakness. After the first release of a repository, a
security finding also goes into a private security advisory of that
repository. (owner, 2026-11-28; it replaces "Its fix is pushed after the
owner approves it")

The commit message of a fix says what the code does, not what the
weakness was.

## A CI job builds when its domain changed

The session tests the changed code on its machine. Each job of the CI
has a domain: the files whose change can change the result of that job.
A push starts a job only when a file of its domain changed. A build
that no job of a push covers runs at night. (owner, 2026-11-14; it
replaces "the CI runs every build" of 2026-10-30)

## An experiment ends after five minutes

No experiment takes longer than five minutes, with everything it needs:
its builds, its tests, its runs and its records. At five minutes it is
stopped hard, and the session changes the experiment before it starts
again. (owner, 2026-11-14)

## A session waits on a run and does not poll

A session waits on the end of its own run through the process or
through a lock that the run holds. It never asks a process list
whether the run still runs, and never loops with a sleep.

## The words seam, spell and slots are not written

Not in code, not in a commit message, not in an answer. Neither the
word nor a form of it.

## A document says what a thing does

A comment, a commit message and an answer say what a function does
and what it does not do. A README says what the code does, and not
what it does not do (owner, 2026-10-21). No sentence gives a thing a
mind, a heart, a wish or a claim. No word says what a thing is
"really" or "at heart". A reason is one sentence and names a fact.

## What a specification forbids is not asked

Where a specification forbids a thing or says it does not exist, the
session does not build it and does not ask the owner about it.

## The load stays within the processors

The work of a session never makes the load of the machine greater than
the number of its processors. When more work is ready than that, the
session tells the owner which part waits. A build runs as many jobs as there are
processors. (owner, 2026-10-27)

## A build is rare and runs four at a time

A session collects its fixes and attempts before it compiles. It then
starts up to four builds at the same time, each for a different problem
or variant, in its own build directory, and waits on all of them.

## What a run finds lies outside its container

A run in a container reads and writes everything it keeps through a
directory that the container only mounts: its corpus and its inputs, a
fuzzer finding, a corpus the run grew, a log, a measurement. When the
container ends, nothing that the run used or found ends with it.

## Fuzzing runs before a release

A session fuzzes before a release is cut, and not after each change.

## A rename goes through the language server

A refactoring that the language server can do, a rename above all, is
done by the language server in the build container, not by a script
over the text. Only what it cannot do is changed by hand, and the diff
is read before the commit.

## rm takes no variable

A path that rm removes is written out in the command. rm never takes a
variable. (owner, 2026-11-14)

## A plan ends with a list of its data

At the end of a plan, the session lists what the plan left on the disk.
Each item is marked: recorded in the state file, needed by open work, or
made again by a build command. What no future work needs is deleted
after the owner has seen the list. The data of a run lies on a file
system that compresses. (owner, 2026-10-27)
