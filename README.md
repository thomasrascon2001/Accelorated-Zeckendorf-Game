# The Accelerated Zeckendorf Game

This collection of programs builds the graph of an n-token accelerated Zeckendorf game, displays it, and searches it for winning strategies. The graph builders and solvers are C++ programs; the GUI is a Python program that loads them as a shared library.

The code accompanies the paper *The Accelerated Zeckendorf Game* by Diego Garcia-Fernandezsesma, Steven J. Miller, Thomas Rascon, Risa Vandegrift, and Ajmain Yamin (The Fibonacci Quarterly).

## Contents

* [The game](#the-game)
* [The programs](#the-programs)
* [Files](#files)
* [Setup](#setup)
* [Results](#results)
* [Limitations](#limitations)

Each program has its own README in [docs/](docs):

| Program | README | What it does |
| --- | --- | --- |
| GraphColoring.py | [docs/GUI.md](docs/GUI.md) | Draws the graph, lets you color it by hand, and replays the automatic solver step by step. |
| Automation.cpp, GraphColor.hpp | [docs/Automation.md](docs/Automation.md) | The automatic solver: assumes a state is losing and searches for a contradiction, with infinite n, borrowing, ranking and threads. |
| Induction.cpp | [docs/Induction.md](docs/Induction.md) | Checks the steps of the induction behind Conjecture 1.7 with the same solver. |
| Retrograde.cpp, Retrograde.hpp | [docs/Retrograde.md](docs/Retrograde.md) | The backwards coloring: who wins for a fixed n, with no guessing, by row compression (Tony Newton) or state by state. |
| Merging.cpp | [docs/Merging.md](docs/Merging.md) | The first, standalone guessing solver. |
| Tests.cpp | [docs/Tests.md](docs/Tests.md) | Tests for the graph and every solver. |

## The game

The game starts with n copies of the Fibonacci number F1 = 1 (with F2 = 2, F3 = 3, F4 = 5, ...). Two players take turns, and on each turn a player picks one type of move and may repeat it as many times as is valid:

| Move | Effect |
| --- | --- |
| m · C1 | combine 2m copies of F1 into m copies of F2 |
| m · Ci | combine m copies each of F(i−1) and F(i) into m copies of F(i+1) |
| m · S2 | split 2m copies of F2 into m copies of F1 and m copies of F3 |
| m · Si (i ≥ 3) | split 2m copies of F(i) into m copies of F(i−2) and m copies of F(i+1) |

The game ends when no move is possible, and the player who makes the last move wins. A state of the game is written as the number of copies of each Fibonacci number, largest first. For example, (0,0,0,0,8) is the starting state for n = 8.

A state is **losing** if the player to move has no winning strategy, and **winning** otherwise. The final state is losing, every move from a losing state leads to a winning state, and every winning state has at least one move to a losing state.

The paper conjectures that Player 1 has a winning strategy for every n > 9 (Conjecture 1.6). The programs here attack that in two ways:

* The **guessing solvers** ([Automation](docs/Automation.md), the [GUI](docs/GUI.md), [Induction](docs/Induction.md)) assume the starting state is losing and search for a contradiction. With infinite n, what they derive does not depend on n, so a contradiction would be a proof for all large n. They find the first steps of the paper's proof and then end stuck.
* The **backwards coloring** ([Retrograde](docs/Retrograde.md)) says who wins for a fixed n exactly, with no guessing. With row compression it reaches far beyond what fits in a graph, and confirms the conjecture for every n it can reach.

## The programs

### The graph

`ZeckGame.hpp` and `ZeckGame.cpp` build the graph of every state and move for a given n. States are grouped into columns by how many Fibonacci terms they have, which is how many moves have been made so far. The states that differ only in their ones and twos (joined by C1 moves) form a row. The graph builder can also borrow ones, for the infinite-n solvers.

### The GUI

[GraphColoring.py](docs/GUI.md) draws the graph with columns left to right and rows bottom to top. You can color states winning (green) and losing (purple) by hand and watch the consequences, or run the automatic solver and watch it color the graph step by step, with a panel that explains every step.

### The automatic solver

[GraphColor.hpp](docs/Automation.md), run by Automation.cpp or from the GUI, applies the rules of winning and losing until it is stuck, then guesses and backtracks. Its flags treat n as an infinite pool of ones, borrow ones so that no state is missing moves, change the order of the guesses, solve from every state at once, and spread one search over several threads.

### The induction checker

[Induction.cpp](docs/Induction.md) runs the same solver with the assumptions of step K of the induction behind Conjecture 1.7. It reproduces the paper's proofs for K = 1 to 5 and ends stuck at K = 6, the case the paper could not prove.

### The backwards coloring

[Retrograde.cpp](docs/Retrograde.md) colors the game from the end back to the start. By default it uses Tony Newton's row compression with reverse marking, which never builds the graph: every row has at most one losing state, and a sweep over the rows from the end finds it. n = 265 (32 million states) takes under a second, the whole range n = 1 to 265 takes 25 s on 4 threads, and n = 500 (3.2 billion states, none of them visited) finished in 1.6 GB. `--graph` builds the graph and colors every state instead, which is the older, slower way and stops at about n = 144.

## Files

| File | Purpose |
| --- | --- |
| ZeckGame.hpp, ZeckGame.cpp | Builds the graph of every state and move for a given n. |
| GraphStructure.cpp | Exposes the graph and the automatic solver to Python as the shared library clibrary.so. |
| GraphColoring.py | The GUI. |
| GraphColor.hpp | The automatic solver. It keeps its own colors, can record every step it takes, and is used by Automation.cpp, Induction.cpp and the GUI. |
| GraphBatch.hpp | Runs the solver from many start states on several threads (`--all-states`). |
| CommandLine.hpp | Command line parsing shared by Automation.cpp and Induction.cpp. |
| Automation.cpp | Command line program that runs GraphColor.hpp for a given n. |
| Induction.cpp | Command line program for the induction steps of Conjecture 1.7. |
| Retrograde.hpp, Retrograde.cpp | The backwards coloring: RowSolver (row compression) and solveBackwards (state by state). |
| Merging.cpp | A second, standalone guessing solver that stores colors in the graph itself. |
| Tests.cpp | Tests for the graph and every solver. |
| Dockerfile, compileProgram.bat, runProgram.bat | Run the GUI in Docker on Windows. |

## Setup

### Mac and Linux

Make sure git, Python 3 and g++ are installed, then clone the repository:

```
git clone https://github.com/thomasrascon2001/Accelorated-Zeckendorf-Game.git
cd Accelorated-Zeckendorf-Game
```

Build the shared library for the GUI (only needed once, and again after changing a C++ file), then run the GUI:

```
g++ -shared -o clibrary.so -fPIC -std=c++17 -pthread GraphStructure.cpp ZeckGame.cpp
python3 GraphColoring.py 20
```

Each command line program is built on its own:

```
g++ -O2 -std=c++17 -pthread -o automation Automation.cpp ZeckGame.cpp
g++ -O2 -std=c++17 -pthread -o induction Induction.cpp ZeckGame.cpp
g++ -O2 -std=c++17 -pthread -o retrograde Retrograde.cpp ZeckGame.cpp
g++ -std=c++17 -o merging Merging.cpp ZeckGame.cpp
g++ -std=c++17 -pthread -o tests Tests.cpp ZeckGame.cpp
```

### Windows

Install git and [Docker Desktop](https://docs.docker.com/desktop/install/windows-install/), then clone the repository:

```
git clone https://github.com/thomasrascon2001/Accelorated-Zeckendorf-Game.git
```

Open Docker Desktop to start Docker, go to the cloned folder, and run `compileProgram.bat` followed by `runProgram.bat`. To run the GUI again without changing anything, run `runProgram.bat` alone. After changing any parameter, run `compileProgram.bat` again. After a restart, start Docker Desktop and run `runProgram.bat`.

## Results

* **Who wins.** Player 1 wins for every n from 1 to 265 except n = 1, 3, 4, 5 and 9, as the paper says, by the exact backwards coloring, and also for n = 400 (first move C1 × 59) and n = 500. For each winning n the one winning first move is a C1 batch of a definite size, which `./retrograde n` prints.
* **The paper's steps.** With infinite n, the guessing solver finds that (1, 0, n−3) is losing, refutes a guess to find (2, 0, n−6) as in Figure 2 of the paper, and finds (3, 0, n−9), then ends stuck for every n checked. The induction checker reproduces Lemma 2.4 (odd K) and Figures 2 and 3 (K = 2 and 4) and ends stuck at K = 6, 8 and 10 whatever the search order, so stronger rules are needed for the case the paper could not prove.
* **Sweeps that did not help.** Ranking the guesses, guessing the highest M = ones − twos first, and borrowing ones all change the number of guesses but never found a contradiction that the default search misses.

## Limitations

* The count of each Fibonacci number in a state is a 16-bit integer (`Bin` in ZeckGame.hpp), so n can be at most 32,767. Building the graph takes about 7 s and 700 MB at n = 144, so the graph-based programs stop around there. The row solver has no graph: n = 500 (3.2 billion states) finished in 1.6 GB on an 8 GB machine, n = 600 (13.4 billion) did not fit, and its masks allow n up to 1023 (1.24 trillion states) given the memory.
* The GUI becomes slow for large n, especially with "All arrows" on.
* With infinite n the guessing solver stops at the first guess that it cannot refute, instead of also trying to refute the alternatives as the paper does for k = 4, so it ends stuck earlier than a person would. It does not find a proof for all n.
* Without seeding the guessing solver can need an enormous number of guesses from some start states. The GUI gives up on those after a few seconds; Automation only stops if given a timeout.
