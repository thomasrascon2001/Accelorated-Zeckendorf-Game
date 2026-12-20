# The GUI: GraphColoring.py

The GUI draws the graph of the n-token game and lets you color it by hand, or watch the automatic solver color it step by step. It is a Python program that loads the C++ graph builder and solver from the shared library `clibrary.so`.

Back to the [main README](../README.md).

## Building and running

Compile the shared library once (and again after changing any C++ file):

```
g++ -shared -o clibrary.so -fPIC -std=c++17 -pthread GraphStructure.cpp ZeckGame.cpp
```

Then run the GUI:

```
python3 GraphColoring.py            # n = 10
python3 GraphColoring.py 20
python3 GraphColoring.py 20 --borrow
python3 GraphColoring.py --help
```

On Windows the two batch files `compileProgram.bat` and `runProgram.bat` do this inside Docker (see Setup in the main README).

## Command line arguments

Only two things are command line arguments:

| Argument | Meaning |
| --- | --- |
| `n` | The number of tokens in the first bin of the initial state. Default 10. Any n works, but the number of states grows quickly (about 720,000 at n = 144), so the GUI is only practical for modest n. |
| `--borrow` | Builds the graph that borrows ones (see [Automation](Automation.md) for `--borrow`). Every move other than C1 can then be made without having the ones, so a state can have a negative number of ones, shown as a negative number in its button (for example `0,0,3,-2` is three 3s and minus two ones), and n is only the cutoff for C1. That graph has about two to three times as many states, and it is only solved with infinite n, so the "Infinite n" checkbox is switched on and disabled. |

## Settings in the file

The rest of the settings are in the box at the top of `GraphColoring.py`:

| Setting | Meaning |
| --- | --- |
| `r` | Circle radius for the base of arrows. |
| `buttonWidth` | Width of buttons in pixels. 100 fits a state with its effective connections up to about n = 40, so use more for larger n. |
| `buttonHeight` | Height of buttons in pixels. |
| `grid_x`, `grid_y` | Distance between buttons in pixels, in x and y. |
| `windowWidth`, `windowHeight` | Size of the window in pixels. |
| `fontSize` | Font size in the buttons. |
| `showAllArrowsOnStart` | Whether every arrow is drawn when the GUI opens. False by default, because drawing all of them makes scrolling very slow for large n. Arrows are drawn when a button is clicked instead. |
| `autoSeedTerminalStates` | Whether the automatic solver starts with every state that has no moves colored losing. False by default so that the solver has to guess, which is what you want to watch. Without it some start states need so many guesses that the solver gives up, so set it to True for larger n. It has no effect with infinite n. |
| `autoExhaustiveSearch` | Whether the automatic solver starts with the exhaustive search on, which only matters with infinite n. It also guesses states that no winning state is waiting on, so the whole graph is searched instead of ending stuck as soon as there is nothing targeted left to guess (the same as `--guess-any` in Automation). False by default; the "Exhaustive search" checkbox changes it. When the solver ends stuck every state is then colored (at n = 20 the ordinary graph goes from 115 of 134 states colored to all 134). It can need many more guesses, so it may give up after a few seconds. |
| `autoInfiniteN` | Whether the automatic solver starts with n treated as an infinite pool of ones (see Infinite n below). True by default; the "Infinite n" checkbox changes it. |
| `arrowColor` | The color of arrows that are not selected. "white" by default. Selected arrows are always blue. |

## Layout

The x position of a state is its column, which is its number of moves made so far.

A C1 move turns 2m ones into m twos and changes nothing else, so the states joined by C1 moves have the same bins above the twos. Each such group is a **row**, so C1 moves stay in their row and their arrows go straight to the right.

The rows are ordered by the sum of the squares of the Fibonacci numbers in those higher bins, so the row of the start state, which has none, is at the bottom. Every split and every combine increases that sum (a split of F(i) makes F(i+1) and a smaller one, and F(i+1)² > 2 F(i)²; a combine makes F(i+1), and F(i+1)² > F(i)² + F(i-1)²), and a C1 move leaves it alone, so every move goes up or stays in its row and no arrow points down. Ordering the rows by the plain value of the higher bins is not enough, because a split such as two 3s into a 5 and a 1 lowers it.

A C1 move that skips over other states of its row is a straight arrow like every other (it passes behind the buttons in between), and every other move leaves the row. At n = 20 there are 35 rows for 134 states, and 88 rows for 305 states with `--borrow`.

These rows are the same rows that the [backwards coloring](Retrograde.md) compresses.

## Keyboard controls

| Key | Action |
| --- | --- |
| `e` | Color the selected state green (winning) |
| `q` | Color the selected state purple (losing) |
| `w` | Toggle guess |
| `s` | Turn the "Keep arrows" checkbox on or off |
| `a` | Turn the "All arrows" checkbox on or off (slow for large n) |
| `z` | Undo the previous coloring |
| `c` | Go to the next display of winning states in the automatic solver: state + connections, connections only, state only |

## Arrows

Arrows point along moves. Clicking a button draws its arrows in blue, and the arrows of buttons you clicked before stay on screen in the arrow color (white by default). The arrows of the selected button are always drawn over the others, also when they are all shown. Two checkboxes at the bottom of the window change this:

* **All arrows** draws every arrow at once, and removes them again when turned off. Nothing is removed by clicking while it is on.
* **Keep arrows** is on by default. When it is turned off, clicking a button erases the arrows of the other buttons first, so that only the clicked button's arrows are shown.

The graph is centered in the window when it is smaller than the window, and scrolls when it is larger.

## Coloring by hand

Each button is a state of the game. Clicking a button selects it and shows its arrows. Green means the state is winning, and purple means it is losing.

Coloring a button purple automatically colors all of its children and parents green, because a state next to a losing state is winning. If a coloring is impossible, the button turns red and the reason is printed in the terminal.

A typical use is to guess that the starting state is purple, and keep coloring until a contradiction appears.

## Watching the automatic solver

The controls at the bottom of the window run the solver (GraphColor.hpp, the same one [Automation](Automation.md) uses) on the graph that is on screen and color it step by step, slowly enough to follow:

* **Play** starts the solver, assuming that the selected state is losing, or the start state if no state is selected. It then pauses and resumes.
* **Step** shows one step at a time.
* **Restart** plays the same solve again from the beginning.
* **Reset** stops the solver and clears the colors, so that you can color by hand again. Coloring by hand is disabled until then.
* The **speed slider** goes from 1 step per second to 1000 steps per second, and can be changed at any time, including while it plays.
* The **Show** buttons, or the `c` key, choose what a winning state shows. "State + connections" is the default and shows the state followed by its effective connections in brackets, such as `0,2,1,18 [3]` (or `[∞]`). "Connections only" shows just the number, and "State only" just the state. States that are not winning always show their state, because their effective connections do not mean anything yet. Coloring by hand still shows the number alone.
* The state that was just colored has a thick **black ring** around its button, and the state that made the solver color it (the reason in the panel) has a thick **orange** one. They move with every step and are cleared when the solver backtracks. A contradiction has them too, around the red state and its cause. If the colored state is outside the window, the view scrolls to it.
* The **Infinite n** checkbox switches between treating n as an infinite pool of ones and solving the graph that is on screen exactly (see below). Changing it resets the solver, and the next Play uses it. It is switched on and disabled when the graph borrows ones (`--borrow`).
* The **Exhaustive search** checkbox (only with infinite n) makes the solver also guess states that no winning state is waiting on, so that it searches the whole graph, and every state is colored when it ends stuck. It is the setting `autoExhaustiveSearch`. Changing it resets the solver, and the next Play uses it.
* The **panel on the right** says why each state was colored (see Reasons panel below).

If the solver would need too many guesses from the selected state, it stops after a few seconds and the bottom of the window says that it gave up. Select another state, or set `autoSeedTerminalStates` to True.

### Guess states

The state that is assumed to be losing is the first guess state, and each guess the search makes while it is stuck is another one. A state stays a guess state until its guess leads to a contradiction. It is then known to be winning, so it is recolored green and is no longer a guess state. Each time the number changes, a line like this is printed to the terminal:

```
Guess: state (3, 1) [0,0,1,1,3] guessed purple. Guess states: 2
Contradiction: state (3, 1) [0,0,1,1,3] cannot be purple, so it is green and no longer a guess. Guess states: 1
```

## Infinite n

Every graph here is for one n, but the question is about all large n. With "Infinite n" on (the default), the solver treats n as an infinite pool of ones, so that what it derives does not depend on n.

A state with a lot of ones has a C1 move for every number of pairs of ones that it could combine, which is infinitely many children, so its number of effective connections is infinite, and shown as ∞. Coloring one of those children does not lower an infinite number. The number is only finite in two cases:

1. The state has a losing (purple) child. It already has the losing child that a winning state needs, so the number is 0.
2. The state is reached from a losing state P by a C1 move, and has at least as many ones as twos. Every C1 move from it then gives a state that P can also move to directly, which is winning, so all of its infinitely many C1 children are winning. Only its other children are left, which is a finite list that does not depend on n. The number is how many of them are not winning yet. A state with fewer ones than twos is left out, because some of its children are missing from the graph.

The numbers follow the colors, so when the solver backtracks they go back to infinity. With infinite n the solver also does not assume that the states with no moves are losing, and does not conclude that a state is losing because all of its children are winning, because with infinite n an uncolored state always has infinitely many C1 children. A winning state with a finite number of 1 still has to make its last child losing, and one with 0 and no losing child is a contradiction.

The solver can only guess from winning states with a finite number, so it can end **stuck** with no contradiction. That does not show that the state is losing, only that these rules cannot refute it. The blue guess states at the end are the open guesses. A contradiction with infinite n is a contradiction for the infinite pool of ones, and what the solver derives from the assumption at one n was also derived at every larger n that was checked (4, 10 and 25 more ones, from several n). That is checked by the tests rather than proved.

For the start state this solver finds the first of the steps that the paper does by hand. With the start state assumed to be losing it finds that (1, 0, n-3) is losing, and finds (2, 0, n-6) by refuting a guess, as in Figure 2 of the paper, and (3, 0, n-9). It does not find the next ones without a guess standing, and it ends stuck for every n that was checked. That is expected, because a contradiction here would prove Conjecture 1.6 for all large n, which is open.

## Reasons panel

Every time the solver colors a state, a numbered line is added to the panel on the right, naming the state by its bins and saying why it has that color: for example that it is a child of a losing state, that it has a move to a losing state, that it is the only child left that a winning state can use as its losing child, that every move from it leads to a winning state, that it has no moves, that it was guessed, or that its guess led to a contradiction. A contradiction is shown in red after the entries and says what went wrong. Clicking an entry selects its state and shows its arrows.

The panel is a list of the states that are colored right now, in the order they were colored. When the solver backtracks, the entries for the colorings it reverts are removed, so the next entry takes the number of the first one that was removed.

### Colors

* **Green** states are winning.
* **Purple** states are losing.
* **Blue** states are guess states, which are losing like purple states, but are blue so that they stand out.
* **Red** marks a contradiction.

A winning state shows its number of effective connections in place of its bins: the number of its children that are not winning yet, which becomes 0 as soon as one of its children is losing. The numbers update as the children are colored, and a winning state with exactly 1 left has to make that last child losing. A winning state that reaches 0 without a losing child is a contradiction. When a guess leads to a contradiction, the contradiction is shown in red, the colors since the guess are reverted at once, and the guessed state turns green. When the solve is over, the last contradiction is left in red, and the bottom of the window says whether the assumed state is winning or losing.

## Limitations

* The number of states grows quickly with n, so the GUI becomes slow for large n, especially with "All arrows" on.
* The GUI keeps a single-threaded search so that it can replay the steps in order.
* Without seeding the solver can need an enormous number of guesses from some start states. The GUI gives up on those after a few seconds.
