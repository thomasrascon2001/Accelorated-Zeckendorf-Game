# The induction checker: Induction.cpp

`Induction.cpp` checks the steps of the induction behind Conjecture 1.7 of the paper. It uses the same solver as [Automation](Automation.md) (GraphColor.hpp), but with a different set of assumptions.

Back to the [main README](../README.md).

## What it checks

Conjecture 1.7 says that if Player 2 wins, every state (0, ..., 0, k, 0, n − 3k) (k threes, no twos, the rest ones) is losing. It is proved by contradiction and strong induction on k.

Step K assumes that

* every such state with i < K is losing (i = 0 is the start state, so this is the assumption that Player 2 wins), and
* the state with K threes is winning,

and looks for a contradiction. A contradiction means that step K holds given the earlier steps. For odd K that is Lemma 2.4 of the paper, and K = 2 and K = 4 are its Figures 2 and 3. The paper could not prove K = 6.

This is not the brute-force solve of Automation, which only assumes the start state is losing. The solver always treats n as an infinite pool of ones, so a contradiction does not depend on n, and stuck means the rules cannot decide it (it says nothing about who wins).

## Building and running

```
g++ -O2 -std=c++17 -pthread -o induction Induction.cpp ZeckGame.cpp
./induction 4
./induction --k-range 1 10 --n-range 18 50 --quiet
```

```
./induction K [options]
./induction --k-range FROM TO [options]
```

| Option | Meaning |
| --- | --- |
| `--n N` | The n to use. The default is 3K + 12. N has to be at least 3K. |
| `--n-range FROM TO` | Every n from FROM to TO, with a summary line for each K. n below 3K is skipped. |
| `--timeout SECONDS` | Gives up on one run after that long (default 60). `--no-timeout` never gives up. |
| `--progress` | Prints a line a second while a run goes on. `--quiet` prints only the summaries. |
| `--guess-any`, `--rank KEYS`, `--search-threads [N\|auto]` | Work as in [Automation](Automation.md). |

## Results

Measured for K = 1 to 10 and n from 18 to 50:

* K = 1, 3, 5, 7 and 9 give a contradiction for every n (Lemma 2.4 of the paper).
* K = 2 and K = 4 give one for every n tried (the paper's Figures 2 and 3, which are the proofs for Lemma 1.9; K = 2 from n = 9 and K = 4 from n = 12).
* K = 6, 8 and 10 end stuck for every n, also with `--guess-any`, whose search is complete.

So the infinite-n rules are consistent with the assumptions for K = 6, which is the case the paper could not prove, and stronger rules are needed.

## In code

`GraphColor::findContradiction` takes a list of `Assumption` (a state and a color `'p'` or `'g'`), and `inductionAssumptions(k)` builds the list above.
