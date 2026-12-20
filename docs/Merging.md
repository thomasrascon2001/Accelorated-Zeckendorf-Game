# The merging solver: Merging.cpp

`Merging.cpp` is a second, standalone solver that searches for a contradiction automatically. It was the first solver written, and it stores its colors in the graph itself (`GameState::color`, `effectiveConnections` and `losingChildren` in ZeckGame.hpp), where [GraphColor.hpp](Automation.md) keeps its own.

Back to the [main README](../README.md).

## Building and running

```
g++ -std=c++17 -o merging Merging.cpp ZeckGame.cpp
./merging 20
```

The default n is 20. The output is `Returned true` if the starting state is winning, meaning Player 1 has a winning strategy for n, and `Returned false` otherwise. This agrees with the paper: Player 1 wins for every n tested except n = 1, 3, 4, 5, and 9.

## How it works

It uses the same deductions as the [automatic solver](Automation.md#how-the-solver-works): it assumes the start state is losing, colors the children and parents of losing states winning, makes the last uncolored child of a winning state losing, and treats a winning state with no uncolored children and no losing child as a contradiction. When nothing more can be deduced it guesses a state to be losing, then winning, and backtracks on a contradiction.

It has none of the flags of Automation (no infinite n, no threads, no borrowing). Tests.cpp checks it against the definition of winning for every state of several graphs, next to GraphColor.hpp.
