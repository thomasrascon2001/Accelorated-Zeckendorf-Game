# The tests: Tests.cpp

`Tests.cpp` tests the graph builder and every solver in the repository. It has no framework: each test is a function, `CHECK` prints a line for every failing condition, and the program ends with `All tests passed` or the number of failed checks.

Back to the [main README](../README.md).

## Building and running

```
g++ -std=c++17 -pthread -o tests Tests.cpp ZeckGame.cpp
./tests
```

Add `-O2` after `g++` to make it faster. It takes a minute or two without it.

## What is checked

### The graph (ZeckGame.cpp)

* The n = 8 graph matches Figure 7 of the paper: 14 states, and the only state with no moves is the Zeckendorf decomposition of 8.
* Every move goes to a state with the same total value and at most as many terms, and parents and children are recorded in matching pairs.
* The accelerated (repeated) moves exist.
* Large n graphs are built with the right number of bins, and every state adds up to n with no negative bin.
* The borrowing graph has the expected shape: its states with ones ≥ 0 are exactly the ordinary n graph, the ones go down to −(n / 2), and every state has all of its non-C1 moves.

### The solvers (Merging.cpp and GraphColor.hpp)

* Both agree with a direct win/lose calculation from the definition for every state of several graphs, and give the paper's results for the start state.
* Guess states are counted correctly.
* The recorded steps that the GUI replays reproduce the solve exactly.
* Every reason the solver gives for a coloring is true of the graph at that moment.
* A solve that hits its time or step limit gives up cleanly, and the solver is reusable afterwards.
* A search on several threads reaches the same answer as one thread for every start state, in the exact and the infinite modes, with and without seeding, and `--all-states` batches match sequential solves.
* The ranked and `--guess-any` searches are sound.

### Infinite n

* The solver is sound: it only reports a contradiction for a state that is really winning, and every coloring made from a really losing state agrees with the true labels.
* Borrowing is sound for every game with enough ones (compared with the real labels of games with N = n + n / 2 and N = n + n / 2 + 5 ones).
* A reused solver gives the same steps as a new one.
* What is derived at one n is also derived at larger n.
* It finds the first three steps of the paper's Lemma 1.9.
* The induction assumptions give the expected results for small K.

### The backwards coloring (Retrograde.hpp)

* `solveBackwards` agrees with the definition of winning for every state, and with the guessing solver on the start state.
* `RowSolver` colors every state the same as `solveBackwards`: a state is losing exactly when its number of twos is the losing index of its row, the rows of the graph are exactly the rows the solver visits, the states covered equal the states in the graph and `countStates(n)`, and the solver is reusable.
* `RowSolver` reproduces the first winning move, row count and losing-row count archived by Tony Newton's `reverse.cpp` for n = 9, 20, 60, 88, 100 and 140.
