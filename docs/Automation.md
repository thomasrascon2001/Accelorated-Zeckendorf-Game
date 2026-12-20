# The automatic solver: Automation.cpp and GraphColor.hpp

`GraphColor.hpp` is the automatic solver. It assumes a state is losing and searches for a contradiction, with guessing and backtracking. `Automation.cpp` runs it from the command line; the [GUI](GUI.md) runs the same solver and replays its steps.

Back to the [main README](../README.md).

## Building and running

```
g++ -O2 -std=c++17 -pthread -o automation Automation.cpp ZeckGame.cpp
./automation 30
```

The output is `Returned true` if the starting state is winning, meaning Player 1 has a winning strategy for n, and `Returned false` otherwise. This agrees with the paper: Player 1 wins for every n tested except n = 1, 3, 4, 5, and 9.

An unknown flag, or an n below 1, stops the program with a message. If a flag you just read about is reported as unknown, the program is an old build, so compile it again.

## How the solver works

It assumes that a state is losing and applies the following until nothing is left to deduce:

* the children and parents of a losing state are winning
* a winning state needs a losing child, so if it has exactly one uncolored child left, that child is losing
* a winning state with no uncolored children and no losing child is a contradiction
* a state with no moves is losing (optional: without it the solver has to guess to color the whole graph)

When nothing more can be deduced, the program guesses a state to be losing, then winning, and backtracks if a guess leads to a contradiction. The search returns true if the assumption leads to a contradiction, which means the state is winning, and false if the whole graph can be colored consistently with the state losing.

### Guess states

The solver keeps track of its guess states. The state that is assumed to be losing is the first guess state, and each guess the search makes while it is stuck is another one. A state stays a guess state until its guess leads to a contradiction. It is then known to be winning, so it is recolored green and is no longer a guess state. It only becomes a guess state again if the search later backtracks past it and guesses it again. Each time the number changes, a line like this is printed:

```
Guess: state (3, 1) [0,0,1,1,3] guessed purple. Guess states: 2
Contradiction: state (3, 1) [0,0,1,1,3] cannot be purple, so it is green and no longer a guess. Guess states: 1
```

## Flags

```
./automation [n] [--no-seed] [--infinite] [--quiet] [--progress] [--timeout SECONDS] [--no-timeout]
             [--guess-any] [--rank KEYS] [--m-first] [--borrow] [--all-states] [--threads N] [--search-threads N]
./automation --range FROM TO [the same flags]
```

### Output

Automation prints a line for every guess, and when it makes millions of them (infinite n at about n = 75) the console is flooded. Three flags change that:

| Flag | Meaning |
| --- | --- |
| `--progress` | One line a second instead of a line per guess: how long it has run, how many guess states stand now, the most that stood at once, and how many guesses were made. |
| `--quiet` | Prints only the result. |
| `--timeout SECONDS` | Gives up after that many seconds; 0 means never. The default is 60 with `--infinite` and never otherwise. `--no-timeout` is the same as `--timeout 0`. |

Unless `--quiet` is used, the guesses made and the most guess states at once are printed at the end. Printing a guess costs almost nothing, so the flags only keep the output readable.

```
./automation 75 --infinite --progress
```

### Seeding

By default every state with no moves is colored losing before the search, which lets the deductions color the whole graph without ever guessing: any n up to 88 takes a fraction of a second.

`--no-seed` leaves them undetermined, so the search has to guess like a person would:

```
./automation 40 --no-seed
```

Without seeding the solver is still correct, and from the start state it is quick up to about n = 60. From some other start states it can take minutes even for small n, because it makes so many guesses (the program does not stop on its own), so use `--no-seed` on the start state.

### Infinite n

`--infinite` treats n as an infinite pool of ones, so what is found does not depend on n. It prints `Stuck` when no contradiction can be derived, and gives up after 60 seconds unless `--timeout` says otherwise:

```
./automation 40 --infinite
```

The rules for infinite n are explained under Infinite n in the [GUI README](GUI.md#infinite-n). In short: a state with ones has infinitely many C1 children, so the solver can only guess from winning states whose count of uncolored children is finite, and it ends stuck when there is none. Stuck says nothing about who wins.

### Guessing more widely (only with `--infinite`)

| Flag | Meaning |
| --- | --- |
| `--guess-any` | Guesses the first uncolored state once nothing else is left to guess from, so the whole window gets colored. |
| `--rank KEYS` | Does the same and picks the state by up to three keys, compared one after the next. `a` is the number of its parents that are winning and have no losing child yet, `b` is M = ones − twos (the most C1 moves that keep ones ≥ twos is ⌊M / 3⌋, so comparing M needs no division and has fewer ties, and it is also defined when ones < twos), and `c` is its own number of uncolored children. `+` means highest first and `-` lowest first. |
| `--m-first` | Lets the highest M = ones − twos pick the guess first, even above the children of the winning states that need a losing child, which is where guesses normally come from. It implies `--guess-any` and, without `--rank`, ranks by `+b` alone. |

```
./automation 40 --infinite --guess-any
./automation 40 --infinite --rank +b+a
./automation 40 --infinite --m-first
```

All of these are sound and the search stays complete, so they only change the order of the guesses and so how many there are.

* In the ranking experiments, no ranking ever found a contradiction that the default misses: every run for n = 14 to 40 ended stuck whatever the keys. They only changed the number of guesses (`+b+a` made the fewest, about 3% below no ranking, and `-c` the most, about 12% above), and ranking is slower than plain `--guess-any` because every guess scans all uncolored states.
* `--m-first` from the start state: at n = 10, 20, 30 and 40 it made 5, 12, 42 and 135 guesses against 5, 18, 55 and 146 for plain `--guess-any`, but at n = 50 and 60 it gave up at the 30 s limit (over 700,000 guesses) where plain `--guess-any` is stuck in milliseconds, and with `--borrow` it did worse (153 and 7,430 guesses at n = 20 and 30, and it gave up at n = 40 and above). So it is a sweep to try, not an improvement to use by default.

### Borrowing ones (only with `--infinite`)

`--borrow` changes the graph the infinite solve runs on:

```
./automation 40 --infinite --borrow
```

In the game with an infinite pool of ones the only unbounded move is C1, which turns 2m ones into m twos. Every other move needs at most as many ones as there are twos (C2 needs a one for each of its copies, and is the only other move that uses ones), and a state with value v outside the ones has at most v / 2 twos. So n only has to be the cutoff for C1, and the moves other than C1 are made even when the state has no ones left, which lets the number of ones go negative.

The graph is the n graph plus the states reached that way: the number of ones never goes below −(n / 2) (for odd n the lowest is one higher), and the value outside the ones never goes above n + n / 2, so it is a combination of the n graph and the graph for n + n / 2, where C1 stops at n. Its states with ones ≥ 0 are exactly the states of the ordinary n graph, every state has all of its moves other than C1, and C1 children are only made while there are ones to make them with. The `ones >= twos` condition of the second finite count (a C1 child of a losing state) is then not needed, because no state is missing moves. At n = 80 the state with 40 twos and no ones has 20 children in the ordinary graph, and 60 with borrowing (the 40 C2 moves are added). The counts stay infinite for the C1 tail, so a state still only has a finite count if it has a losing child or is a C1 child of a losing state.

The graph is about two to three times as large. Solving is sound for every game with enough ones: Tests.cpp compares the colorings with the real labels of games with N = n + n / 2 and N = n + n / 2 + 5 ones. Measured from the start state for n = 10 to 50, borrowing also ends stuck, with or without `--guess-any`; at n = 60 the borrowing solve had not finished after 30 s (about 950,000 guesses), where the ordinary graph is stuck within milliseconds, so that one is undecided. It does remove the winning states that were only left without a losing child because they were missing moves: at n = 40, 161 winning states with ones ≥ 0 have no losing child in the stuck coloring, against 310 in the ordinary graph.

### A range of n

`--range FROM TO` solves n = FROM, FROM + 1, ... in turn, prints a line for each, and stops at the first n where a full contradiction is found (not stuck, not given up). If there is none it says so at the end. It prints no per-guess lines, and with `--quiet` only the last line:

```
./automation --range 10 80 --infinite --guess-any --progress
```

### Every start state, and threads

`--all-states` solves from every state instead of only the start state. The solves are independent, so they are spread over several threads (GraphBatch.hpp), one per core by default, or `--threads N`:

```
./automation 60 --all-states --infinite --timeout 5 --threads 4
```

It prints how many states were winning (a contradiction was found), how many were not, how many gave up, the guesses made, and the time. Measured on 8 cores for n = 60 with `--infinite` and `--timeout 5`: 31 s with 1 thread, 10.5 s with 4 and 5.7 s with 8 (the runs make slightly different numbers of guesses only for the states that hit the time limit). Without a time limit the result is the same whatever the number of threads.

The search inside one solve can also use several threads with `--search-threads N`, or just `--search-threads` (also `auto`, or 0) for one thread per core. Give n before the flag, because a number right after it is read as N:

```
./automation 30 --no-seed --search-threads
```

A contradiction needs both branches of every guess to fail, so each guess hands its green branch to a spare thread while the current thread tries purple, and a branch that colors the whole graph stops the rest. The answer is the same for any N. It helps when there is a lot to refute (n = 30 `--no-seed` from state (2,1), 1,446,491 guesses: 8.2 s on 1 thread, 6.8 s on 2, 4.2 s on 4, 2.8 s on 8), and not when the search finds a way out early (n = 60 `--infinite` from the start state: 10 ms on 1 thread, 14 ms on 8, with more guesses made because the green branches run speculatively).

With `--search-threads` the guess lines and the `--progress` lines are still printed. Guess lines are tagged with the branch that printed them (branch 0 is the main thread, and every other number is a copy made for a green branch), and "guess states" counts per branch. The progress line counts over all threads: how many are busy, the deepest guess, and the guesses so far. Without a contradiction no coloring is left in place.

Use `--threads` with `--all-states` for many start states and `--search-threads` for one hard one.

## In code

`GraphColor::findContradiction` takes a list of `Assumption` (a state and a color `'p'` or `'g'`) and returns whether they lead to a contradiction. It keeps its own colors, can record every step it takes (which is how the GUI replays a solve), and is reusable: nothing stays colored and no guess states stand after a solve, whatever happened.

## Limitations

* With infinite n the solver stops at the first guess that it cannot refute, instead of also trying to refute the alternatives as the paper does for k = 4 (Figure 3), so it ends stuck earlier than a person would. It does not find a proof for all n.
* Without seeding the solver can need an enormous number of guesses from some start states, and Automation has no limit unless `--timeout` is given.
