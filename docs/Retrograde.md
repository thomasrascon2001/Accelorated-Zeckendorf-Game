# The backwards coloring: Retrograde.cpp and Retrograde.hpp

`Retrograde.cpp` is separate from the guessing solvers. It colors the game from the end back to the start, with no assumption and no guessing, and so says who wins for a fixed n in one pass. A state with no moves is losing, and any other state is winning exactly when some move leads to a losing state.

`Retrograde.hpp` has two ways of doing it:

* **Row compression with reverse marking** (`RowSolver`, the default), from Tony Newton. It never builds the graph.
* **The state-by-state sweep** (`solveBackwards`, with `--graph`). It builds the whole graph and colors every state.

Back to the [main README](../README.md).

## Building and running

```
g++ -O2 -std=c++17 -pthread -o retrograde Retrograde.cpp ZeckGame.cpp
./retrograde 60
./retrograde 60 --graph
```

```
./retrograde [n] [--graph]
./retrograde --range FROM TO [--only-player2] [--threads N] [--graph]
```

| Option | Meaning |
| --- | --- |
| `n` | The game to solve. Default 30. |
| `--graph` | Build the graph and color it state by state instead of using rows. |
| `--range FROM TO` | Solve every n from FROM to TO, print a line for each, and then list the n where Player 2 wins (the paper's Conjecture 1.6 says they stop after n = 9). |
| `--only-player2` | With `--range`, print only the lines where Player 2 wins. |
| `--threads N` | With `--range`, solve the values of n on N threads, one n per thread. The lines are still printed in order of n. The default (and `--threads 0`) is half the logical cores. |

### Output

Row mode prints who wins, the winning first move when there is one (a C1 batch of that size is the one winning first move), and how many rows there are, how many states they cover, how many rows have a losing state, and how many predecessors were marked:

```
$ ./retrograde 240
n = 240: Player 1 wins
The winning first move is C1 made 34 times
892498 rows covering 16726060 states: 626365 rows with a losing state, 266133 without, 26783256 markings (solved in 0.58 s)
```

`--graph` prints how many states are winning and losing:

```
$ ./retrograde 60 --graph
n = 60: Player 1 wins
8171 states: 7334 winning, 837 losing (colored in 0.000 s)
```

Every losing state is alone in its row, so the losing rows in the first form are the losing states in the second (837 at n = 60 either way).

## Row compression

### The rows

A C1 batch turns 2m ones into m twos and changes nothing else. So fix every bin from the threes up, u = (a₂, a₃, ...). The mass that is left, N = n − Σ aᵢ Fᵢ, has to sit in ones and twos, and the only choice is the number of twos b, from 0 to ⌊N / 2⌋. Those ⌊N / 2⌋ + 1 states are a **row** (the same rows the [GUI](GUI.md#layout) draws).

Two facts make the rows useful:

1. **A row holds at most one losing state.** A C1 batch takes a state to any larger b in its row. If b is losing, every smaller b wins by moving to it, and every larger b is one of its children, so it is winning too.
2. **Every other move leaves the row for a bigger one.** A split or a combine raises some bin from the threes up, so it goes to a row whose u is larger when the highest bin that differs is compared. Going through the rows from the largest u down, every row is solved after every row its states can move to.

### The row recurrence

Let B(u) be the set of b in row u that have a non-C1 move to a losing state (which is in a row already solved). If every b is in B(u), the row has no losing state. Otherwise the losing state is the **largest b not in B(u)**: it has no move to a losing state (the larger b are all winning, and it has no non-C1 move to one), so it is losing, and then all the smaller b win by C1.

For the start row u = 0, b = 0 is the all-ones start state, which has no non-C1 move, so that row always has a losing state. If it is b = 0, Player 2 wins. Otherwise b is the one winning first move: a C1 batch of that size.

### Reverse marking

Finding B(u) by trying the moves of every state would visit every state again. Instead, when a row's losing state is found, the solver marks the states that reach it by one non-C1 batch: undoing m copies of each split or combine, for every m that keeps the bins non-negative. Those states are all in rows not yet solved, so their b is set in a bit mask kept for that row. When a row comes up, its mask is B(u), and it is freed. Memory is only the masks of the rows that are marked but not yet solved, and no state is ever stored.

A row is named by its key, the mixed-radix number of (a₂, a₃, ...) with bin i having n / Fᵢ + 1 digits, so a larger u in the order above is a larger key, and the start row is key 0. Each marking is checked to land on a smaller key with a b in range, and the solve checks at the end that every marked row was solved.

### Measurements

On an Apple M2 with 8 GB of memory, one thread:

| n | States | Rows | Losing rows | Time | Peak memory |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 60 | 8,171 | 1,146 | 837 | < 1 ms | |
| 240 | 16,726,060 | 892,498 | 626,365 | 0.4 s | 21 MB |
| 265 | 32,290,387 | 1,600,678 | 1,123,488 | 0.8 s | 39 MB |
| 400 | 587,609,977 | 21,324,654 | 15,035,117 | 21 s | 456 MB |
| 500 | 3,175,402,700 | 96,996,512 | 68,611,537 | 592 s | 1.6 GB |
| 600 | 13,391,121,953 | | | did not finish | |

n = 500 is the largest that finished on this machine. Its 592 s were mostly swapping (206 s of user time, 330 s of system time), because 1.6 GB of live masks did not fit next to everything else in 8 GB; with free memory it would be a few minutes. n = 600 was cut off after 5 minutes: its resident memory had passed 1.3 GB and was being paged out while swap use kept growing, and from the growth of the rows (about 4.5× from 400 to 500) it would need around 6 to 7 GB, so it needs a machine with more memory rather than more time. Before row compression the limit was the graph: n = 144 (720,000 states) took 7 s and 700 MB to build, and the states grow about 4.5× per 100 n after that.

n = 265 is the largest n in Tony Newton's archive, and the row and losing-row counts agree with it (and with the 16,726,060 inventories at n = 240 in his note). None of these states is visited: the solver only ever touches rows, and the states column is the number they stand for.

The whole range n = 1 to 265 takes 25 s on 4 threads:

```
$ ./retrograde --range 1 265 --threads 4 --only-player2
n = 1: Player 2 wins (first move C1 x 0, 1 rows, 1 states, 1 losing rows, 0.000 s)
n = 3: Player 2 wins (first move C1 x 0, 2 rows, 3 states, 2 losing rows, 0.000 s)
n = 4: Player 2 wins (first move C1 x 0, 2 rows, 4 states, 2 losing rows, 0.000 s)
n = 5: Player 2 wins (first move C1 x 0, 3 rows, 6 states, 3 losing rows, 0.000 s)
n = 9: Player 2 wins (first move C1 x 0, 7 rows, 17 states, 6 losing rows, 0.000 s)
Player 2 wins for n = 1 3 4 5 9 (from 1 to 265).
```

### The limit

The bit masks hold 512 values of b, and b goes up to n / 2, so row mode handles n up to 1023 (`RowSolver::MAX_N`). Above that the program stops and says how many states the game has, which `RowSolver::countStates` works out without solving anything (it is the number of ways to write n as a sum of Fibonacci numbers, and every one of them is a state of the game):

```
$ ./retrograde 1024
Row compression handles n up to 1023. Use --graph for larger n (it will need a lot of memory).
n = 1024 has 1252552383064 states.
```

That is 1.25 trillion states. In practice memory runs out long before n = 1023 (see the table), and raising `MASK_WORDS` is all it takes to allow a larger n if memory allows it. The row keys are 64-bit and overflow is checked.

The in-between n are easy to work out: n = 700 has 47,196,487,923 states and n = 1023 has 1,241,661,099,726, from `RowSolver::countStates`.

## The state-by-state sweep (`--graph`)

`solveBackwards` is the older, slower way. It builds the graph with ZeckGame.cpp and uses its layout: moves only go to the same or a later column, and inside a column to a lower row, so going from the last column to the first and from the first row to the last inside a column colors every state after all of its children. It stops with an error if that ever fails.

Building the graph is most of the time and allocates heavily, so `--threads` defaults to half the logical cores: for n = 120 to 135 on a machine with 4 performance and 4 efficiency cores it took 112 s on 1 thread, 50 s on 4 and 146 s on 8, with peak memory 0.6, 1.7 and 1.9 GB. The output is the same for any number of threads. n = 88 takes about 10 ms once the graph is built; the graph at n = 144 is 720,000 states, 7 s and 700 MB.

It is kept because it colors every state individually, which the tests use to check the row solver, and because it is the same idea as the coloring loop in the basic-game WinningPaths.java.

## In code

```cpp
RowSolver solver(n);
solver.solve();          // or solver.solve(true) to keep every row's losing b in solver.losers
solver.startLoser;       // b of the losing state in the start row: the winning first C1 batch, 0 when Player 2 wins
solver.rows, solver.losingRows, solver.states, solver.markings;
solver.key(bins);        // the row key of a state, for solver.losers
RowSolver::twos(bins);   // its b
RowSolver::countStates(n);
```

`solveBackwards(columns)` returns `winning[col][row]` for a built graph.

## Tests

Tests.cpp checks `solveBackwards` against the definition of winning for every state, and `RowSolver` against `solveBackwards` for every state (a state is losing exactly when its b is its row's losing index), checks that the rows and states it counts are exactly those of the graph, and checks its first move, row and losing-row counts against the archived results of Tony's `reverse.cpp` for n = 9, 20, 60, 88, 100 and 140.
