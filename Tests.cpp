// Tests for the graph construction and for the two solvers: Merging.cpp, and GraphColor.hpp,
// which is the solver used by Automation.cpp and by the GUI.
//
// Build and run:
//   g++ -std=c++17 -pthread -o tests Tests.cpp ZeckGame.cpp && ./tests

#include <functional>
#include <map>
#include <set>

// Merging.cpp has its own main, so rename it out of the way.
#define main merging_main
#include "Merging.cpp"
#undef main
#include "GraphColor.hpp"
#include "GraphBatch.hpp"
#include "Retrograde.hpp"

using namespace std;

static int failures = 0;

#define CHECK(condition, ...)                                   \
    do {                                                        \
        if(!(condition)){                                       \
            ++failures;                                         \
            printf("FAILED %s:%d: ", __FILE__, __LINE__);       \
            printf(__VA_ARGS__);                                \
            printf("\n");                                       \
        }                                                       \
    } while(0)


// Winning (true) or losing (false) for the player to move, computed straight from the
// definition: a state is winning exactly when some move leads to a losing state.
// This does not use either solver.
static bool isWinning(vector<vector<GameState*>>& cols, map<pair<int, int>, bool>& memo, Loc loc) {
    auto key = make_pair(loc.col, loc.row);
    auto found = memo.find(key);
    if(found != memo.end()){
        return found->second;
    }
    bool winning = false;
    for(Loc childLoc : cols[loc.col][loc.row]->children){
        if(!isWinning(cols, memo, childLoc)){
            winning = true;
            break;
        }
    }
    return memo[key] = winning;
}


// The graph for n = 8 is drawn in Figure 7 of the paper: 14 states, and the only state with
// no moves is the Zeckendorf decomposition of 8.
static void testGraphMatchesPaper() {
    ZeckGraph g(8, 10000);
    g.build();
    auto& cols = g.getColumns();

    int states = 0, terminal = 0;
    for(auto& col : cols){
        for(GameState* state : col){
            ++states;
            if(state->children.empty()){
                ++terminal;
                CHECK(state->bins.back() == 1, "terminal state should be a single F5");
            }
        }
    }
    CHECK(states == 14, "n = 8 has %d states, expected 14", states);
    CHECK(terminal == 1, "n = 8 has %d terminal states, expected 1", terminal);
}


// Every move must go to a state with the same total value and at most as many terms,
// and parents and children must be recorded in matching pairs.
static void testGraphIsConsistent() {
    int fibs[] = {1, 2, 3, 5, 8, 13, 21, 34, 55, 89};
    for(int n : {1, 2, 7, 13, 20, 30}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();

        for(auto& col : cols){
            for(GameState* state : col){
                int value = 0;
                for(size_t i = 0; i < state->bins.size(); ++i){
                    value += state->bins[i] * fibs[i];
                }
                CHECK(value == n, "n = %d: state has value %d", n, value);

                for(Loc childLoc : state->children){
                    CHECK(childLoc.col >= state->location.col, "n = %d: move goes to an earlier column", n);
                    bool listed = false;
                    for(Loc parentLoc : cols[childLoc.col][childLoc.row]->parents){
                        if(parentLoc.col == state->location.col && parentLoc.row == state->location.row){
                            listed = true;
                        }
                    }
                    CHECK(listed, "n = %d: child does not list its parent", n);
                }
            }
        }
    }
}


// Accelerated moves must be present. From (0,0,0,0,8) the first move 3 * C1 turns six ones
// into three F2's, which is not reachable with a single move.
static void testAcceleratedMovesExist() {
    ZeckGraph g(8, 10000);
    g.build();
    GameState* start = g.getColumns()[0][0];

    set<vector<Bin>> childBins;
    for(Loc childLoc : start->children){
        childBins.insert(g.getColumns()[childLoc.col][childLoc.row]->bins);
    }
    // bins are stored from F1 upward: {F1, F2, F3, F4, F5}
    CHECK(childBins.count(vector<Bin>{6, 1, 0, 0, 0}), "missing 1 * C1");
    CHECK(childBins.count(vector<Bin>{2, 3, 0, 0, 0}), "missing 3 * C1");
    CHECK(childBins.count(vector<Bin>{0, 4, 0, 0, 0}), "missing 4 * C1");
    CHECK(childBins.size() == 4, "the start state has %zu moves, expected 4", childBins.size());
}


// The paper found by computer that Player 1 wins exactly when n is not 1, 3, 4, 5 or 9
// (Conjecture 1.6 and the remark after Theorem 1.8). A contradiction means Player 1 wins.
static void testStartStateMatchesPaper() {
    set<int> player2Wins = {1, 3, 4, 5, 9};
    for(int n = 1; n <= 30; ++n){
        bool player1Wins = player2Wins.count(n) == 0;

        graph = new ZeckGraph(n, 10000);
        graph->build();
        columns = graph->getColumns();
        Merging merging;
        CHECK(merging.startGame(Loc{0, 0}) == player1Wins, "Merging, n = %d", n);
        delete graph;

        GraphColor graphColor(n);
        graphColor.printGuesses = false;
        CHECK(graphColor.findContradiction(0, 0) == player1Wins, "Automation, n = %d", n);

        // Without the states that have no moves seeded as losing, the solver has to guess
        graphColor.seedTerminalStates = false;
        CHECK(graphColor.findContradiction(0, 0) == player1Wins, "Automation without seeding, n = %d", n);
    }
}


// A solver must classify every state, not just the start state, in agreement with the
// definition. This also exercises the backtracking, because the solvers are reused across
// all of the states of a graph.
static void testEveryStateMatchesDefinition() {
    for(int n : {1, 5, 9, 12, 17, 22}){
        graph = new ZeckGraph(n, 10000);
        graph->build();
        columns = graph->getColumns();
        GraphColor graphColor(n);
        graphColor.printGuesses = false;
        Merging merging;
        map<pair<int, int>, bool> memo;

        for(int col = 0; col < (int)columns.size(); ++col){
            for(int row = 0; row < (int)columns[col].size(); ++row){
                bool winning = isWinning(columns, memo, Loc{col, row});
                CHECK(merging.startGame(Loc{col, row}) == winning,
                      "Merging, n = %d, state (%d, %d)", n, col, row);
                for(bool seed : {true, false}){
                    graphColor.seedTerminalStates = seed;
                    CHECK(graphColor.findContradiction(col, row) == winning,
                          "Automation (seeded: %d), n = %d, state (%d, %d)", seed, n, col, row);
                }
            }
        }
        delete graph;
    }
}


// A guess state stops being one when its guess leads to a contradiction, so after a
// contradiction no guess states are left, and otherwise the assumption itself still stands.
// The count saved with each step has to follow the guess and end-of-guess steps. Without
// seeding, the n = 40 solve needs guesses of its own, so this also covers guesses that nest.
static void testGuessStatesAreTracked() {
    for(int n : {9, 10, 25, 40}){
        GraphColor graphColor(n);
        graphColor.printGuesses = false;
        graphColor.recordEvents = true;
        graphColor.seedTerminalStates = false;
        bool contradiction = graphColor.findContradiction(0, 0);

        int count = 0;
        for(const GraphColorEvent& event : graphColor.events){
            if(event.type == EVENT_GUESS){
                ++count;
            }
            else if(event.type == EVENT_END_GUESS){
                --count;
            }
            CHECK(event.guesses == count, "n = %d: step says %d guess states, expected %d", n, event.guesses, count);
            CHECK(count >= 0, "n = %d: negative number of guess states", n);
        }

        CHECK(count == graphColor.guessStates(), "n = %d: recorded %d guess states, solver has %d", n, count, graphColor.guessStates());
        if(contradiction){
            CHECK(graphColor.guessStates() == 0, "n = %d: %d guess states left after a contradiction", n, graphColor.guessStates());
        }
        else{
            CHECK(graphColor.guessStates() >= 1, "n = %d: the assumption should still be a guess state", n);
        }
    }

    GraphColor graphColor(40);
    graphColor.printGuesses = false;
    graphColor.recordEvents = true;
    graphColor.seedTerminalStates = false;
    graphColor.findContradiction(0, 0);
    int deepest = 0;
    for(const GraphColorEvent& event : graphColor.events){
        deepest = max(deepest, event.guesses);
    }
    CHECK(deepest >= 2, "n = 40 without seeding should need guesses of its own, deepest was %d", deepest);
}


// The GUI shows nothing but the recorded steps, so replaying them has to reproduce the solve:
// no step colors a state that is already colored or reverts one that is not, the result step
// comes last and matches, and the colors that remain are the solver's final colors.
static void testRecordedStepsReplayTheSolve() {
    for(bool seed : {true, false}){
        for(int n : {9, 12, 17, 22}){
            ZeckGraph g(n, 10000);
            g.build();
            auto& cols = g.getColumns();
            GraphColor graphColor(n);
            graphColor.printGuesses = false;
            graphColor.recordEvents = true;
            graphColor.seedTerminalStates = seed;

            for(int col = 0; col < (int)cols.size(); ++col){
                for(int row = 0; row < (int)cols[col].size(); ++row){
                    bool contradiction = graphColor.findContradiction(col, row);

                    map<pair<int, int>, char> shown;
                    for(const GraphColorEvent& event : graphColor.events){
                        auto key = make_pair(event.col, event.row);
                        if(event.type == EVENT_COLOR){
                            CHECK(!shown.count(key), "n = %d: step colors a state that is already colored", n);
                            shown[key] = event.color;
                        }
                        else if(event.type == EVENT_UNCOLOR){
                            CHECK(shown.count(key), "n = %d: step reverts a state that is not colored", n);
                            shown.erase(key);
                        }
                    }

                    CHECK(!graphColor.events.empty() && graphColor.events.back().type == EVENT_RESULT,
                          "n = %d: the last step should be the result", n);
                    CHECK(graphColor.events.back().color == (contradiction ? 1 : 0), "n = %d: result step disagrees", n);

                    for(int c = 0; c < (int)cols.size(); ++c){
                        for(int r = 0; r < (int)cols[c].size(); ++r){
                            auto key = make_pair(c, r);
                            char replayed = shown.count(key) ? shown[key] : 'u';
                            CHECK(replayed == graphColor.colorAt(c, r),
                                  "n = %d, start (%d, %d): replay colors (%d, %d) %c, solver has %c",
                                  n, col, row, c, r, replayed, graphColor.colorAt(c, r));
                        }
                    }
                }
            }
        }
    }
}


// Every reason recorded for a coloring has to be true of the graph at that moment, since the GUI
// shows them. This replays the steps and checks each reason against the colors so far. Reverts
// must also undo the latest coloring first, which the GUI's numbered log relies on.
static void testReasonsAreTrue() {
    for(bool seed : {true, false}){
        for(int n : {12, 17, 22}){
            ZeckGraph g(n, 10000);
            g.build();
            auto& cols = g.getColumns();
            GraphColor graphColor(n);
            graphColor.printGuesses = false;
            graphColor.recordEvents = true;
            graphColor.seedTerminalStates = seed;

            // Every start state of these graphs, which includes the ones that need many guesses
            for(int col = 0; col < (int)cols.size(); ++col){
                for(int row = 0; row < (int)cols[col].size(); ++row){
                    graphColor.findContradiction(col, row);
                    map<pair<int, int>, char> shown;
                    vector<pair<int, int>> stack;
                    auto colorOf = [&](Loc loc) { return shown.count({loc.col, loc.row}) ? shown[{loc.col, loc.row}] : 'u'; };
                    auto state = [&](int c, int r) { return cols[c][r]; };

                    const auto& events = graphColor.events;
                    for(size_t i = 0; i < events.size(); ++i){
                        const GraphColorEvent& e = events[i];
                        Loc loc = Loc{e.col, e.row};
                        Loc cause = Loc{e.causeCol, e.causeRow};
                        bool hasCause = cause.col != -1;

                        if(e.type == EVENT_GUESS){
                            CHECK(i + 1 < events.size() && events[i + 1].type == EVENT_COLOR &&
                                  events[i + 1].col == e.col && events[i + 1].row == e.row && events[i + 1].color == 'p',
                                  "n = %d: a guess should be followed by the coloring that makes it", n);
                        }
                        else if(e.type == EVENT_COLOR){
                            GameState* s = state(e.col, e.row);
                            bool isChildOfCause = false, isParentOfCause = false;
                            if(hasCause){
                                for(Loc c : state(cause.col, cause.row)->children){
                                    isChildOfCause |= c.col == e.col && c.row == e.row;
                                }
                                for(Loc c : s->children){
                                    isParentOfCause |= c.col == cause.col && c.row == cause.row;
                                }
                            }
                            switch(e.reason){
                                case REASON_ASSUMPTION:
                                    CHECK(e.color == 'p' && e.col == col && e.row == row, "n = %d: bad assumption step", n);
                                    break;
                                case REASON_GUESS:
                                    CHECK(e.color == 'p', "n = %d: a guess is losing", n);
                                    if(hasCause){
                                        bool needsLosingChild = colorOf(cause) == 'g';
                                        for(Loc c : state(cause.col, cause.row)->children){
                                            needsLosingChild &= colorOf(c) != 'p';
                                        }
                                        CHECK(isChildOfCause && needsLosingChild,
                                              "n = %d: a guess should be a child of a winning state without a losing child", n);
                                    }
                                    break;
                                case REASON_GUESS_REFUTED:
                                    CHECK(e.color == 'g', "n = %d: a refuted guess is winning", n);
                                    break;
                                case REASON_NO_MOVES:
                                    CHECK(e.color == 'p' && s->children.empty(), "n = %d: only a state with no moves is losing for that reason", n);
                                    break;
                                case REASON_CHILD_OF_LOSING:
                                    CHECK(e.color == 'g' && hasCause && colorOf(cause) == 'p' && isChildOfCause,
                                          "n = %d: not a child of a losing state", n);
                                    break;
                                case REASON_PARENT_OF_LOSING:
                                    CHECK(e.color == 'g' && hasCause && colorOf(cause) == 'p' && isParentOfCause,
                                          "n = %d: not a parent of a losing state", n);
                                    break;
                                case REASON_ONLY_CHILD_LEFT: {
                                    bool othersWinning = true;
                                    if(hasCause){
                                        for(Loc c : state(cause.col, cause.row)->children){
                                            if(!(c.col == e.col && c.row == e.row)){
                                                othersWinning &= colorOf(c) == 'g';
                                            }
                                        }
                                    }
                                    CHECK(e.color == 'p' && hasCause && colorOf(cause) == 'g' && isChildOfCause && othersWinning,
                                          "n = %d: not the only child left of a winning state", n);
                                    break;
                                }
                                case REASON_ALL_CHILDREN_WINNING: {
                                    bool allWinning = true;
                                    for(Loc c : s->children){
                                        allWinning &= colorOf(c) == 'g';
                                    }
                                    CHECK(e.color == 'p' && allWinning, "n = %d: not every child is winning", n);
                                    break;
                                }
                                default:
                                    CHECK(false, "n = %d: coloring with reason %d", n, e.reason);
                            }
                            shown[{e.col, e.row}] = e.color;
                            stack.push_back({e.col, e.row});
                        }
                        else if(e.type == EVENT_UNCOLOR){
                            CHECK(!stack.empty() && stack.back() == make_pair(e.col, e.row),
                                  "n = %d: a revert should undo the latest coloring", n);
                            if(!stack.empty()){
                                stack.pop_back();
                            }
                            shown.erase({e.col, e.row});
                        }
                        else if(e.type == EVENT_CONFLICT){
                            if(e.reason == REASON_NO_LOSING_CHILD){
                                bool lonely = colorOf(loc) == 'g';
                                for(Loc c : state(e.col, e.row)->children){
                                    lonely &= colorOf(c) == 'g';
                                }
                                CHECK(lonely, "n = %d: a winning state with a losing or uncolored child is not a contradiction", n);
                            }
                            else{
                                CHECK(colorOf(loc) != 'u' && colorOf(loc) != e.color && e.reason != REASON_NONE,
                                      "n = %d: a conflicting coloring should differ from the current color", n);
                            }
                        }
                    }
                }
            }
        }
    }
}


// Some start states need so many guesses without seeding that the solve would freeze the GUI
// (from state (2, 1) at n = 30 it runs for minutes), so a solve can be given limits. When one is
// reached the solve has to be undone and reported as given up, with nothing left behind that
// would change the next solve.
static void testSolveGivesUpAtItsLimits() {
    GraphColor graphColor(30);
    graphColor.printGuesses = false;
    graphColor.recordEvents = true;
    graphColor.seedTerminalStates = false;

    // The time limit, on the start state that is too slow
    graphColor.timeLimitMs = 50;
    CHECK(!graphColor.findContradiction(2, 1), "a solve that gave up does not report a contradiction");
    CHECK(graphColor.gaveUp, "a solve over its time limit should give up");
    CHECK(graphColor.events.size() == 1 && graphColor.events[0].type == EVENT_RESULT && graphColor.events[0].color == 2,
          "a solve that gave up records only a result step saying so");
    CHECK(graphColor.guessStates() == 0, "no guess states are left after giving up");

    // The limit on recorded steps
    graphColor.timeLimitMs = 0;
    graphColor.eventLimit = 10;
    graphColor.findContradiction(0, 0);
    CHECK(graphColor.gaveUp && graphColor.events.size() == 1 && graphColor.events[0].color == 2,
          "a solve over its step limit should give up");

    // Giving up leaves nothing behind: the same solver then solves correctly without limits
    graphColor.eventLimit = 0;
    bool contradiction = graphColor.findContradiction(0, 0);
    CHECK(!graphColor.gaveUp && contradiction, "n = 30 is a win for Player 1");
    ZeckGraph g(30, 10000);
    g.build();
    map<pair<int, int>, bool> memo;
    for(int col = 0; col < (int)g.getColumns().size(); ++col){
        for(int row = 0; row < (int)g.getColumns()[col].size(); ++row){
            graphColor.seedTerminalStates = true;
            CHECK(graphColor.findContradiction(col, row) == isWinning(g.getColumns(), memo, Loc{col, row}),
                  "after giving up, state (%d, %d) is solved correctly", col, row);
        }
    }
}


// The graph that borrows ones: every move other than C1 is made without needing the ones, so the
// number of ones can go negative. Its states with ones >= 0 are exactly the states of the ordinary
// graph, the ones never go below -(n / 2) and the non-ones value never goes above n + n / 2, and a
// state with ones >= 0 has exactly the moves other than C1 that it has in a game with enough ones.
static vector<Bin> padded(const vector<Bin>& bins, size_t size) {
    vector<Bin> out = bins;
    out.resize(size, 0);
    return out;
}

static void testBorrowingGraphShape() {
    for(int n : {8, 9, 12, 16, 17, 20, 24}){
        ZeckGraph ordinary(n, 10000);
        ordinary.build();
        ZeckGraph borrowing(n, 10000, true);
        borrowing.build();
        int reserve = n / 2;

        //A game with enough ones that nothing is missing: N = n + n / 2 and up
        ZeckGraph big(n + reserve, 10000);
        big.build();
        map<vector<Bin>, Loc> bigStates;
        for(auto& col : big.getColumns()){
            for(GameState* state : col){
                bigStates[state->bins] = state->location;
            }
        }

        set<vector<Bin>> core;
        size_t size = borrowing.getColumns()[0][0]->bins.size();
        int lowest = 0;
        for(auto& col : borrowing.getColumns()){
            for(GameState* state : col){
                long value = 0;
                long a = 1, b = 2;
                for(size_t i = 0; i < state->bins.size(); ++i){
                    value += state->bins[i] * a;
                    long next = a + b;
                    a = b;
                    b = next;
                }
                CHECK(value == n, "n = %d: a borrowing state adds up to %ld", n, value);
                lowest = min(lowest, (int)state->bins[0]);
                CHECK(state->bins[0] >= -reserve, "n = %d: a state has %d ones, below -%d", n, (int)state->bins[0], reserve);
                CHECK(n - state->bins[0] <= n + reserve, "n = %d: a state has a non-ones value above n + n / 2", n);
                if(state->bins[0] >= 0){
                    core.insert(state->bins);
                }
            }
        }
        //For even n the state with n / 2 twos has no ones, and borrowing for each of them goes down to
        //-(n / 2). For odd n that state still has a one, so the lowest is one higher.
        int expectedLowest = -(reserve - n % 2);
        CHECK(lowest == expectedLowest, "n = %d: the lowest number of ones is %d, expected %d", n, lowest, expectedLowest);

        set<vector<Bin>> expected;
        for(auto& col : ordinary.getColumns()){
            for(GameState* state : col){
                expected.insert(padded(state->bins, size));
            }
        }
        CHECK(core == expected, "n = %d: the states with ones >= 0 are not the ordinary graph (%zu against %zu)", n, core.size(), expected.size());

        //Moves other than C1, for the states that have ones >= 0 and so are complete in the big game too
        for(auto& col : borrowing.getColumns()){
            for(GameState* state : col){
                if(state->bins[0] < 0){
                    continue;
                }
                vector<Bin> shifted = state->bins;
                shifted[0] += reserve;
                auto found = bigStates.find(shifted);
                CHECK(found != bigStates.end(), "n = %d: a state is missing from the big game", n);
                if(found == bigStates.end()){
                    continue;
                }
                auto nonC1 = [](const vector<Bin>& from, const vector<Bin>& to, int shift) {
                    if(to.size() < 2){
                        return true;
                    }
                    int twos = to[1] - from[1];
                    int ones = (to[0] - shift) - from[0];
                    if(twos <= 0 || ones != -2 * twos){
                        return true;
                    }
                    for(size_t i = 2; i < from.size(); ++i){
                        if(from[i] != to[i]){
                            return true;
                        }
                    }
                    return false;
                };
                set<vector<Bin>> mine, theirs;
                for(Loc child : state->children){
                    vector<Bin> bins = borrowing.getColumns()[child.col][child.row]->bins;
                    if(nonC1(state->bins, bins, 0)){
                        mine.insert(bins);
                    }
                }
                GameState* bigState = big.getColumns()[found->second.col][found->second.row];
                for(Loc child : bigState->children){
                    vector<Bin> bins = big.getColumns()[child.col][child.row]->bins;
                    bins.resize(size, 0);
                    bins[0] -= reserve;
                    if(nonC1(state->bins, bins, 0)){
                        theirs.insert(bins);
                    }
                }
                CHECK(mine == theirs, "n = %d: a state does not have the same moves other than C1 as in the big game", n);
            }
        }
    }

    //The example of a state with n / 2 twos and no ones: n / 2 C2 moves that borrow, n / 4 splits and no C1 move
    for(int n : {12, 20}){
        ZeckGraph borrowing(n, 10000, true);
        borrowing.build();
        size_t size = borrowing.getColumns()[0][0]->bins.size();
        vector<Bin> wanted(size, 0);
        wanted[1] = n / 2;
        GraphColor solver(borrowing.getColumns());
        Loc loc = solver.locate(wanted);
        CHECK(loc.col != -1, "n = %d: the state with n / 2 twos is missing", n);
        if(loc.col != -1){
            CHECK((int)borrowing.getColumns()[loc.col][loc.row]->children.size() == n / 2 + n / 4,
                  "n = %d: %zu children, expected %d", n, borrowing.getColumns()[loc.col][loc.row]->children.size(), n / 2 + n / 4);
        }
    }
}


// Solving on the graph that borrows ones has to stay sound for every game with enough ones: for
// each state, when it really is losing in a game with N ones (N at least n + n / 2, so that the
// state exists there), the solver must not find a contradiction, and every coloring made while
// nothing but the assumption stands must agree with the real labels of that game.
static void testBorrowingIsSound() {
    for(int n : {10, 14, 17}){
        ZeckGraph borrowing(n, 10000, true);
        borrowing.build();
        auto& cols = borrowing.getColumns();

        for(int extra : {0, 5}){
            int N = n + n / 2 + extra;
            ZeckGraph big(N, 10000);
            big.build();
            auto& bigCols = big.getColumns();
            auto labels = solveBackwards(bigCols);
            size_t bigSize = bigCols[0][0]->bins.size();
            map<vector<Bin>, Loc> bigStates;
            for(auto& col : bigCols){
                for(GameState* state : col){
                    bigStates[state->bins] = state->location;
                }
            }
            auto imageOf = [&](Loc loc) {
                vector<Bin> bins = padded(cols[loc.col][loc.row]->bins, bigSize);
                bins[0] += N - n;
                return bigStates.at(bins);
            };

            GraphColor solver(cols);
            solver.printGuesses = false;
            solver.recordEvents = true;
            solver.infiniteN = true;
            for(int col = 0; col < (int)cols.size(); ++col){
                for(int row = 0; row < (int)cols[col].size(); ++row){
                    Loc image = imageOf(Loc{col, row});
                    bool winning = labels[image.col][image.row];
                    bool contradiction = solver.findContradiction(col, row);
                    CHECK(!solver.gaveUp, "n = %d, N = %d: gave up", n, N);
                    CHECK(!contradiction || winning, "n = %d, N = %d: contradiction for the losing state (%d, %d)", n, N, col, row);
                    if(!winning){
                        for(const GraphColorEvent& event : solver.events){
                            if(event.type == EVENT_COLOR && event.guesses <= 1){
                                Loc other = imageOf(Loc{event.col, event.row});
                                CHECK((event.color == 'g') == (bool)labels[other.col][other.row],
                                      "n = %d, N = %d, assumed (%d, %d): state (%d, %d) colored %c against the real labels",
                                      n, N, col, row, event.col, event.row, event.color);
                            }
                        }
                    }
                }
            }
        }
    }
    //A graph that borrows ones is only meaningful with infinite n, so a solver that was not asked for
    //infinite n must still solve it that way
    ZeckGraph borrowing(14, 10000, true);
    borrowing.build();
    GraphColor asked(borrowing.getColumns());
    asked.printGuesses = false;
    asked.recordEvents = true;
    asked.infiniteN = true;
    GraphColor notAsked(borrowing.getColumns());
    notAsked.printGuesses = false;
    notAsked.recordEvents = true;
    for(Loc loc : {Loc{0, 0}, Loc{3, 1}, Loc{6, 0}}){
        bool a = asked.findContradiction(loc.col, loc.row);
        bool b = notAsked.findContradiction(loc.col, loc.row);
        CHECK(a == b && asked.stuck == notAsked.stuck && asked.events.size() == notAsked.events.size(),
              "a borrowing graph is not solved the same with and without infiniteN at (%d, %d)", loc.col, loc.row);
        CHECK(notAsked.stuck == !b, "a borrowing graph solved without infiniteN should report stuck exactly when there is no contradiction");
    }
}


// With infinite n the solver treats n as an infinite pool of ones, so it is a different, weaker
// solver, and it has to stay sound: a contradiction is only reported for a state that really is
// winning, and when the assumed state really is losing, every coloring made while nothing but
// the assumption stands agrees with the true win/lose labels.
static void testInfiniteModeIsSound() {
    for(int n : {12, 17, 22}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;
        GraphColor graphColor(cols);
        graphColor.printGuesses = false;
        graphColor.recordEvents = true;
        graphColor.infiniteN = true;

        for(int col = 0; col < (int)cols.size(); ++col){
            for(int row = 0; row < (int)cols[col].size(); ++row){
                bool winning = isWinning(cols, memo, Loc{col, row});
                bool contradiction = graphColor.findContradiction(col, row);
                CHECK(!graphColor.gaveUp, "n = %d, state (%d, %d): infinite mode gave up", n, col, row);
                CHECK(!contradiction || winning, "n = %d: contradiction for a losing state (%d, %d)", n, col, row);
                CHECK(graphColor.stuck == !contradiction, "n = %d: stuck should be set exactly when there is no contradiction", n);
                CHECK(graphColor.events.back().color == (contradiction ? 1 : 3), "n = %d: result step disagrees", n);

                if(!winning){
                    for(const GraphColorEvent& event : graphColor.events){
                        if(event.type == EVENT_COLOR && event.guesses <= 1){
                            bool coloredWinning = event.color == 'g';
                            CHECK(coloredWinning == isWinning(cols, memo, Loc{event.col, event.row}),
                                  "n = %d, assumed (%d, %d): state (%d, %d) colored %c against the true labels",
                                  n, col, row, event.col, event.row, event.color);
                        }
                    }
                }
            }
        }
    }
}


// A batch spread over threads must give exactly what one solver gets state by state, whatever the
// number of threads, and in exact mode it has to agree with the definition of winning.
static void testBatchMatchesSequential() {
    for(int n : {12, 17, 22}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;

        for(bool infinite : {false, true}){
            BatchSettings settings;
            settings.infiniteN = infinite;
            settings.seedTerminalStates = !infinite;
            vector<BatchResult> single = solveAllStates(cols, settings, 1);
            vector<BatchResult> many = solveAllStates(cols, settings, 4);
            CHECK(single.size() == many.size(), "n = %d: batch sizes differ", n);

            GraphColor solver(cols);
            solver.printGuesses = false;
            solver.infiniteN = infinite;
            solver.seedTerminalStates = !infinite;
            size_t i = 0;
            for(int col = 0; col < (int)cols.size(); ++col){
                for(int row = 0; row < (int)cols[col].size(); ++row, ++i){
                    bool contradiction = solver.findContradiction(col, row);
                    CHECK(single[i].contradiction == contradiction && single[i].guesses == solver.totalGuesses,
                          "n = %d, state (%d, %d): batch differs from solving it alone", n, col, row);
                    CHECK(many[i].contradiction == single[i].contradiction && many[i].stuck == single[i].stuck &&
                          many[i].guesses == single[i].guesses,
                          "n = %d, state (%d, %d): threads changed the result", n, col, row);
                    if(!infinite){
                        CHECK(many[i].contradiction == isWinning(cols, memo, Loc{col, row}),
                              "n = %d, state (%d, %d): batch disagrees with the definition", n, col, row);
                    }
                }
            }
        }
    }
}


// The search recurses once per guess, so a parallel search can be thousands of levels deep on a
// thread other than the main one, where the default stack is small (512 KB on macOS) and an
// overflow crashes the program ("bus error"). Threads for the search have to have a big stack.
static long deepRecursion(int depth) {
    volatile char frame[256];
    frame[0] = (char)depth;
    return depth == 0 ? 0 : deepRecursion(depth - 1) + frame[0] % 2 + 1;
}

static void testSearchThreadsHaveABigStack() {
    long result = -1;
    BigStackThread thread;
    thread.start([&result]() { result = deepRecursion(100000); });
    CHECK(thread.joinable(), "a started thread is joinable");
    thread.join();
    CHECK(!thread.joinable(), "a joined thread is not joinable");
    CHECK(result > 0, "100,000 levels of recursion should fit on a BigStackThread");
}


// A bin has to hold n, the number of ones at the start, and the number of bins has to follow the
// Fibonacci numbers up to n. A char bin (at most 127) made every n from 128 on collapse into one
// state, and a fixed list of 10 Fibonacci numbers was read past its end for n >= 89.
static void testLargeNGraphsAreBuilt() {
    for(int n : {89, 128}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        size_t states = 0;
        for(auto& col : cols){
            states += col.size();
        }
        CHECK(states > 50000, "n = %d: only %zu states were built", n, states);

        const GameState* start = cols[0][0];
        CHECK(start->bins[0] == n, "n = %d: the start state has %d ones", n, (int)start->bins[0]);

        //Bins follow the Fibonacci numbers 1, 2, 3, 5, ... up to the largest one that is at most n
        int bins = 0;
        for(long a = 1, b = 2; a <= n; ++bins){
            long next = a + b;
            a = b;
            b = next;
        }
        CHECK((int)start->bins.size() == bins, "n = %d: %zu bins, expected %d", n, start->bins.size(), bins);

        //Every state still adds up to n
        long fibs[32];
        fibs[0] = 1;
        fibs[1] = 2;
        for(int i = 2; i < 32; ++i){
            fibs[i] = fibs[i - 1] + fibs[i - 2];
        }
        bool allSumToN = true, nonNegative = true;
        for(auto& col : cols){
            for(GameState* state : col){
                long value = 0;
                for(size_t i = 0; i < state->bins.size(); ++i){
                    value += state->bins[i] * fibs[i];
                    nonNegative = nonNegative && state->bins[i] >= 0;
                }
                allSumToN = allSumToN && value == n;
            }
        }
        CHECK(allSumToN, "n = %d: a state does not add up to n", n);
        CHECK(nonNegative, "n = %d: a bin went negative", n);

        auto winning = solveBackwards(cols);
        CHECK(winning[0][0], "n = %d: Player 1 should win", n);
    }
}


// The backwards sweep must agree with the definition of winning for every state, and with the
// guessing solver on the start state, and it must give the paper's results for the start state.
static void testBackwardsSweepMatchesDefinition() {
    for(int n : {1, 3, 8, 9, 10, 17, 22, 30}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;
        auto winning = solveBackwards(cols);

        for(int col = 0; col < (int)cols.size(); ++col){
            for(int row = 0; row < (int)cols[col].size(); ++row){
                CHECK((bool)winning[col][row] == isWinning(cols, memo, Loc{col, row}),
                      "n = %d, state (%d, %d): the backwards sweep disagrees with the definition", n, col, row);
            }
        }

        GraphColor graphColor(cols);
        graphColor.printGuesses = false;
        CHECK(graphColor.findContradiction(0, 0) == (bool)winning[0][0], "n = %d: sweep and solver disagree on the start state", n);
        bool player1Wins = !(n == 1 || n == 3 || n == 4 || n == 5 || n == 9);
        if(n != 4 && n != 5){
            CHECK((bool)winning[0][0] == player1Wins, "n = %d: start state should be %s for Player 1", n, player1Wins ? "winning" : "losing");
        }
    }
}


// Row compression must color every state the same as the state-by-state sweep: a state is losing
// exactly when its b (twos) is the losing index of its row. Every state of mass n is reachable,
// so the graph has every row and the rows cover every state. It must also agree with the archived
// results of Tony Newton's reverse.cpp (the first winning move, rows and losing rows).
static void testRowSolverMatchesSweep() {
    for(int n : {1, 2, 3, 4, 5, 8, 9, 20, 30, 45}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        auto winning = solveBackwards(cols);

        RowSolver solver(n);
        solver.solve(true);
        CHECK((solver.startLoser > 0) == (bool)winning[0][0], "n = %d: rows and sweep disagree on the start state", n);
        CHECK(solver.rows == (long)solver.losers.size(), "n = %d: %ld rows but %zu kept", n, solver.rows, solver.losers.size());

        set<uint64_t> keys;
        long states = 0, losing = 0;
        for(int col = 0; col < (int)cols.size(); ++col){
            for(int row = 0; row < (int)cols[col].size(); ++row){
                const vector<Bin>& bins = cols[col][row]->bins;
                uint64_t key = solver.key(bins);
                keys.insert(key);
                ++states;
                auto found = solver.losers.find(key);
                CHECK(found != solver.losers.end(), "n = %d, state (%d, %d): its row was never solved", n, col, row);
                bool rowSaysLosing = found != solver.losers.end() && found->second == RowSolver::twos(bins);
                CHECK(rowSaysLosing == !winning[col][row], "n = %d, state (%d, %d): rows and sweep disagree", n, col, row);
                losing += !winning[col][row];
            }
        }
        CHECK((long)keys.size() == solver.rows, "n = %d: the graph has %zu rows, the solver %ld", n, keys.size(), solver.rows);
        CHECK(states == solver.states, "n = %d: the graph has %ld states, the rows cover %lld", n, states, solver.states);
        CHECK((unsigned __int128)states == RowSolver::countStates(n), "n = %d: countStates disagrees with the graph", n);
        CHECK(losing == solver.losingRows, "n = %d: %ld losing states but %ld losing rows", n, losing, solver.losingRows);

        //Without keeping the rows the counts must be the same, and the solver must be reusable
        solver.solve();
        CHECK(solver.losers.empty() && (long)keys.size() == solver.rows && losing == solver.losingRows,
              "n = %d: solving again without keeping rows changed the counts", n);
    }

    //n, winning first C1 batch (0 when Player 2 wins), rows, losing rows, from reverse_results.csv
    struct Archived { int n, firstMove; long rows, losingRows; };
    for(Archived a : {Archived{9, 0, 7, 6}, Archived{20, 9, 35, 26}, Archived{60, 9, 1146, 837},
                      Archived{88, 14, 5482, 3920}, Archived{100, 17, 9692, 6845}, Archived{140, 55, 48241, 33872}}){
        RowSolver solver(a.n);
        solver.solve();
        CHECK(solver.startLoser == a.firstMove, "n = %d: first move %d, archived %d", a.n, solver.startLoser, a.firstMove);
        CHECK(solver.rows == a.rows, "n = %d: %ld rows, archived %ld", a.n, solver.rows, a.rows);
        CHECK(solver.losingRows == a.losingRows, "n = %d: %ld losing rows, archived %ld", a.n, solver.losingRows, a.losingRows);
    }
}


// A search on several threads must reach the same answer as one thread for every start state, in
// the exact and the infinite modes, with and without seeding, and a solver has to be reusable
// afterwards (nothing stays colored, no guess states stand) whatever happened, including giving up.
static void testParallelSearchMatchesSequential() {
    for(int n : {12, 17, 22}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;

        for(int mode = 0; mode < 4; ++mode){
            bool infinite = mode >= 2;
            bool seed = mode == 0;
            GraphColor sequential(cols);
            sequential.printGuesses = false;
            sequential.infiniteN = infinite;
            sequential.seedTerminalStates = seed;
            sequential.guessAny = mode == 3;
            GraphColor parallel(cols);
            parallel.printGuesses = false;
            parallel.infiniteN = infinite;
            parallel.seedTerminalStates = seed;
            parallel.guessAny = mode == 3;
            parallel.searchThreads = 4;

            for(int col = 0; col < (int)cols.size(); ++col){
                for(int row = 0; row < (int)cols[col].size(); ++row){
                    bool expected = sequential.findContradiction(col, row);
                    bool result = parallel.findContradiction(col, row);
                    CHECK(result == expected, "n = %d, mode %d, state (%d, %d): %d threads said %d, one said %d",
                          n, mode, col, row, 4, result, expected);
                    CHECK(parallel.stuck == sequential.stuck, "n = %d, mode %d, state (%d, %d): stuck differs", n, mode, col, row);
                    CHECK(parallel.guessStates() == 0, "n = %d, state (%d, %d): %d guess states stand", n, col, row, parallel.guessStates());
                    if(!infinite){
                        CHECK(result == isWinning(cols, memo, Loc{col, row}), "n = %d, state (%d, %d): parallel disagrees with the definition", n, col, row);
                    }
                    if(!result){
                        bool anyColored = false;
                        for(int c = 0; c < (int)cols.size(); ++c){
                            for(int r = 0; r < (int)cols[c].size(); ++r){
                                anyColored = anyColored || parallel.colorAt(c, r) != 'u';
                            }
                        }
                        CHECK(!anyColored, "n = %d, state (%d, %d): colors left behind without a contradiction", n, col, row);
                    }
                }
            }
        }
    }

    //Giving up in the middle of a parallel search must stop every thread and leave the solver usable
    ZeckGraph g(30, 10000);
    g.build();
    GraphColor solver(g.getColumns());
    solver.printGuesses = false;
    solver.seedTerminalStates = false;
    solver.searchThreads = 4;
    solver.timeLimitMs = 50;
    solver.findContradiction(2, 1);
    CHECK(solver.gaveUp, "a parallel search over its time limit should give up");
    CHECK(solver.guessStates() == 0, "no guess states stand after giving up");
    solver.timeLimitMs = 0;
    solver.searchThreads = 1;
    CHECK(solver.findContradiction(0, 0), "the solver still works after giving up in a parallel search");
    solver.searchThreads = 0;
    CHECK(threadsFor(0) >= 1 && threadsFor(3) == 3, "threadsFor picks a number of threads");
    CHECK(solver.findContradiction(0, 0), "searchThreads of 0 (one per core) gives the same answer");
}


// Several assumptions at once. In exact mode with the states with no moves seeded, the coloring of
// the whole graph is unique (it is the real win/lose labeling), so a set of assumed colors leads to
// a contradiction exactly when one of them disagrees with the real labels. That is checked both
// ways for random sets, and with infinite n a set of real labels must never lead to a contradiction.
// The assumptions of step k of the induction are checked for their shape, and for the paper's
// Lemma 1.9: with infinite n, k = 1 to 5 lead to a contradiction.
static void testSeveralAssumptions() {
    unsigned seed = 12345;
    auto next = [&seed](unsigned bound) {
        seed = seed * 1103515245u + 12345u;
        return (seed >> 8) % bound;
    };

    for(int n : {10, 14, 19}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;
        vector<Loc> all;
        for(int col = 0; col < (int)cols.size(); ++col){
            for(int row = 0; row < (int)cols[col].size(); ++row){
                all.push_back(Loc{col, row});
            }
        }

        GraphColor exact(cols);
        exact.printGuesses = false;
        GraphColor infinite(cols);
        infinite.printGuesses = false;
        infinite.infiniteN = true;

        for(int trial = 0; trial < 300; ++trial){
            vector<Assumption> assumptions, realLabels;
            bool allReal = true;
            int size = 1 + next(4);
            for(int i = 0; i < size; ++i){
                Loc loc = all[next(all.size())];
                char real = isWinning(cols, memo, loc) ? 'g' : 'p';
                char given = next(3) == 0 ? (real == 'g' ? 'p' : 'g') : real;
                allReal = allReal && given == real;
                assumptions.push_back(Assumption{loc, given});
                realLabels.push_back(Assumption{loc, real});
            }
            //The same state can be assumed twice with different colors, which is a contradiction too
            for(size_t i = 0; i < assumptions.size(); ++i){
                for(size_t j = 0; j < i; ++j){
                    if(assumptions[i].loc.col == assumptions[j].loc.col && assumptions[i].loc.row == assumptions[j].loc.row &&
                       assumptions[i].color != assumptions[j].color){
                        allReal = false;
                    }
                }
            }

            bool contradiction = exact.findContradiction(assumptions);
            CHECK(contradiction == !allReal, "n = %d: %zu assumptions, contradiction is %d but the assumptions %s the real labels",
                  n, assumptions.size(), contradiction, allReal ? "match" : "do not match");
            CHECK(!infinite.findContradiction(realLabels), "n = %d: infinite n found a contradiction in real labels", n);
            CHECK(exact.guessStates() == 0 || !contradiction, "n = %d: guess states left after a contradiction", n);
        }
    }

    for(int n : {10, 17}){
        ZeckGraph g(n, 10000);
        g.build();
        GraphColor solver(g.getColumns());
        solver.printGuesses = false;
        for(int k = 0; 3 * k <= n; ++k){
            vector<Assumption> assumptions = solver.inductionAssumptions(k);
            CHECK((int)assumptions.size() == k + 1, "n = %d, k = %d: %zu assumptions, expected %d", n, k, assumptions.size(), k + 1);
            for(int i = 0; i < (int)assumptions.size(); ++i){
                const GameState* state = g.getColumns()[assumptions[i].loc.col][assumptions[i].loc.row];
                CHECK(state->bins[0] == n - 3 * i && state->bins[1] == 0 && state->bins[2] == i,
                      "n = %d, k = %d: assumption %d is not (%d threes, no twos)", n, k, i, i);
                CHECK(assumptions[i].color == (i < k ? 'p' : 'g'), "n = %d, k = %d: assumption %d has the wrong color", n, k, i);
            }
        }
        CHECK(solver.inductionAssumptions(n / 3 + 1).empty(), "n = %d: states with more threes than fit should not exist", n);
    }

    //Lemma 1.9 of the paper: each of k = 1 to 5 leads to a contradiction, for every n at once
    ZeckGraph g(30, 10000);
    g.build();
    GraphColor solver(g.getColumns());
    solver.printGuesses = false;
    solver.infiniteN = true;
    for(int k = 1; k <= 5; ++k){
        CHECK(solver.findContradiction(solver.inductionAssumptions(k)), "k = %d should lead to a contradiction with infinite n", k);
    }
}


// rankFirst lets the ranking pick the state to guess ahead of the targeted guesses. It has to stay
// sound and leave nothing uncolored when stuck, and the first guess it makes has to be the uncolored
// state with the highest ones - twos (not floor((ones - twos) / 3), which has ties).
static void testRankFirstGuessesHighestM() {
    for(int n : {12, 17}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;

        GraphColor solver(cols);
        solver.printGuesses = false;
        solver.recordEvents = true;
        solver.infiniteN = true;
        solver.guessAny = true;
        solver.rankFirst = true;
        solver.rankKeys = {RANK_C1_MOVES};

        for(int col = 0; col < (int)cols.size(); ++col){
            for(int row = 0; row < (int)cols[col].size(); ++row){
                bool contradiction = solver.findContradiction(col, row);
                CHECK(!solver.gaveUp, "n = %d: rankFirst gave up", n);
                CHECK(!contradiction || isWinning(cols, memo, Loc{col, row}),
                      "n = %d: rankFirst found a contradiction for a losing state (%d, %d)", n, col, row);
                if(!contradiction){
                    for(int c = 0; c < (int)cols.size(); ++c){
                        for(int r = 0; r < (int)cols[c].size(); ++r){
                            CHECK(solver.colorAt(c, r) != 'u', "n = %d: rankFirst ended stuck with an uncolored state", n);
                        }
                    }
                }

                //Replay up to the second guess (the first is the assumption) and compare
                map<pair<int, int>, char> colors;
                int guesses = 0;
                for(const GraphColorEvent& event : solver.events){
                    if(event.type == EVENT_COLOR){
                        colors[{event.col, event.row}] = (char)event.color;
                    }
                    else if(event.type == EVENT_GUESS && ++guesses == 2){
                        long best = -1000000;
                        for(int c = 0; c < (int)cols.size(); ++c){
                            for(int r = 0; r < (int)cols[c].size(); ++r){
                                if(!colors.count({c, r})){
                                    best = max(best, (long)cols[c][r]->bins[0] - cols[c][r]->bins[1]);
                                }
                            }
                        }
                        const GameState* guessed = cols[event.col][event.row];
                        CHECK((long)guessed->bins[0] - guessed->bins[1] == best,
                              "n = %d, assumed (%d, %d): the first guess has ones - twos = %ld, the highest was %ld",
                              n, col, row, (long)guessed->bins[0] - guessed->bins[1], best);
                        break;
                    }
                }
            }
        }
    }
}


// guessAny also guesses states that no winning state is waiting on. It must stay sound, it has to
// color every state when it is stuck, it finds every contradiction the default finds, and the
// rank keys are ignored unless guessAny is set.
static void testGuessAnyIsSound() {
    vector<vector<int>> rankings = {{}, {RANK_C1_MOVES, RANK_NEEDY_PARENTS}, {-RANK_FEW_CHILDREN},
                                    {-RANK_NEEDY_PARENTS, RANK_FEW_CHILDREN, -RANK_C1_MOVES}};
    for(int n : {12, 17}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        map<pair<int, int>, bool> memo;
        GraphColor plain(cols);
        plain.printGuesses = false;
        plain.recordEvents = true;
        plain.infiniteN = true;
        GraphColor ranked(cols);
        ranked.printGuesses = false;
        ranked.recordEvents = true;
        ranked.infiniteN = true;

        for(auto& keys : rankings){
            for(int col = 0; col < (int)cols.size(); ++col){
                for(int row = 0; row < (int)cols[col].size(); ++row){
                    ranked.guessAny = false;
                    ranked.rankKeys = keys;
                    bool defaultResult = plain.findContradiction(col, row);
                    bool ignored = ranked.findContradiction(col, row);
                    CHECK(ignored == defaultResult && ranked.events.size() == plain.events.size(),
                          "n = %d: rank keys changed a solve without guessAny", n);

                    ranked.guessAny = true;
                    bool contradiction = ranked.findContradiction(col, row);
                    CHECK(!ranked.gaveUp, "n = %d, state (%d, %d): guessAny gave up", n, col, row);
                    CHECK(!contradiction || isWinning(cols, memo, Loc{col, row}),
                          "n = %d: guessAny found a contradiction for a losing state (%d, %d)", n, col, row);
                    CHECK(!defaultResult || contradiction, "n = %d, state (%d, %d): guessAny lost a contradiction", n, col, row);
                    if(!contradiction){
                        bool allColored = true;
                        for(int c = 0; c < (int)cols.size(); ++c){
                            for(int r = 0; r < (int)cols[c].size(); ++r){
                                allColored = allColored && ranked.colorAt(c, r) != 'u';
                            }
                        }
                        CHECK(allColored, "n = %d, state (%d, %d): guessAny ended stuck with an uncolored state", n, col, row);
                    }
                }
            }
        }
    }
}


// Infinite n colors fewer states than the exact solver, so it also has to leave nothing behind
// that changes a later solve: the counters for C1 moves are kept up to date while states are
// colored and reverted. One solver reused across every start state, and across switching between
// the two modes, must record exactly what a new solver records.
static void testInfiniteModeIsReusable() {
    for(int n : {12, 17}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        GraphColor reused(cols);
        reused.printGuesses = false;
        reused.recordEvents = true;

        auto record = [&](GraphColor& solver, bool infinite, int col, int row) {
            solver.infiniteN = infinite;
            solver.seedTerminalStates = false;
            solver.findContradiction(col, row);
            vector<int> steps;
            for(const GraphColorEvent& e : solver.events){
                steps.insert(steps.end(), {e.type, e.col, e.row, e.color, e.guesses, e.reason, e.causeCol, e.causeRow});
            }
            return steps;
        };

        for(int col = 0; col < (int)cols.size(); ++col){
            for(int row = 0; row < (int)cols[col].size(); ++row){
                for(bool infinite : {true, false, true}){
                    GraphColor fresh(cols);
                    fresh.printGuesses = false;
                    fresh.recordEvents = true;
                    CHECK(record(reused, infinite, col, row) == record(fresh, infinite, col, row),
                          "n = %d, state (%d, %d), infinite %d: a reused solver differs from a new one", n, col, row, infinite);
                }
            }
        }
    }
}


// What infinite n derives from the assumption has to hold for every larger n, as n is then
// an infinite pool. Everything colored at n0 while nothing but the assumption stands has to be
// colored the same way at larger n, in the state with the extra ones added.
static void testInfiniteDerivationsTransfer() {
    auto derive = [](int n) {
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        GraphColor graphColor(cols);
        graphColor.printGuesses = false;
        graphColor.recordEvents = true;
        graphColor.infiniteN = true;
        graphColor.findContradiction(0, 0);

        map<pair<int, int>, char> colored;
        for(const GraphColorEvent& event : graphColor.events){
            pair<int, int> key = {event.col, event.row};
            if(event.type == EVENT_COLOR && event.guesses <= 1){
                colored[key] = event.color;
            }
            else if(event.type == EVENT_UNCOLOR){
                colored.erase(key);
            }
        }
        map<vector<Bin>, char> byBins;
        for(auto& entry : colored){
            byBins[cols[entry.first.first][entry.first.second]->bins] = entry.second;
        }
        return byBins;
    };

    for(int n0 : {16, 20}){
        auto small = derive(n0);
        CHECK(small.size() > 10, "n = %d: infinite mode should derive something", n0);
        for(int extra : {4, 10}){
            auto large = derive(n0 + extra);
            for(auto& entry : small){
                vector<Bin> shifted = entry.first;
                shifted[0] += extra;
                shifted.resize(large.begin()->first.size(), 0);
                auto found = large.find(shifted);
                CHECK(found != large.end() && found->second == entry.second,
                      "n = %d is not derived the same way at n = %d", n0, n0 + extra);
            }
        }
    }
}


// The paper proves by hand that if Player 1 does not win, the states (k, 0, n - 3k) are losing
// for k = 1 to 5 (Lemma 1.9, using Figures 2 and 3 for k = 2 and 4). With infinite n the solver
// finds the first three from the assumption alone, including k = 2, which the paper proves with
// a contradiction (Figure 2). It does not get k = 4 and 5 without a guess standing, because it
// stops at the first guess that it cannot refute instead of refuting the alternatives as Figure 3 does.
static void testInfiniteModeFindsLemma19() {
    for(int n : {20, 30, 40}){
        ZeckGraph g(n, 10000);
        g.build();
        auto& cols = g.getColumns();
        GraphColor graphColor(cols);
        graphColor.printGuesses = false;
        graphColor.recordEvents = true;
        graphColor.infiniteN = true;
        graphColor.findContradiction(0, 0);

        map<pair<int, int>, char> colored;
        for(const GraphColorEvent& event : graphColor.events){
            pair<int, int> key = {event.col, event.row};
            if(event.type == EVENT_COLOR && event.guesses <= 1){
                colored[key] = event.color;
            }
            else if(event.type == EVENT_UNCOLOR){
                colored.erase(key);
            }
        }

        for(int k = 1; k <= 3; ++k){
            vector<Bin> bins(cols[0][0]->bins.size(), 0);
            bins[0] = n - 3 * k;
            bins[2] = k;
            bool found = false;
            for(auto& entry : colored){
                if(cols[entry.first.first][entry.first.second]->bins == bins){
                    found = entry.second == 'p';
                }
            }
            CHECK(found, "n = %d: state with %d threes and no twos should be derived to be losing", n, k);
        }
    }
}


// The guess counters and the progress line must not change what a solve does. The most guess
// states that stood at once is at least the number left standing, and no more than the guesses made.
static void testGuessCountersAndProgress() {
    for(bool infinite : {false, true}){
        for(int n : {12, 20, 30}){
            GraphColor plain(n);
            plain.printGuesses = false;
            plain.seedTerminalStates = false;
            plain.infiniteN = infinite;
            bool expected = plain.findContradiction(0, 0);
            CHECK(plain.totalGuesses >= plain.deepestGuess && plain.deepestGuess >= plain.guessStates() && plain.deepestGuess >= 1,
                  "n = %d: counters %ld, %d, %d are inconsistent", n, plain.totalGuesses, plain.deepestGuess, plain.guessStates());

            // A progress interval of 1 ms prints lines if the solve lasts that long, and has to change nothing
            GraphColor reporting(n);
            reporting.printGuesses = false;
            reporting.seedTerminalStates = false;
            reporting.infiniteN = infinite;
            reporting.progressMs = 1;
            CHECK(reporting.findContradiction(0, 0) == expected, "n = %d: progress changed the result", n);
            CHECK(reporting.totalGuesses == plain.totalGuesses && reporting.deepestGuess == plain.deepestGuess,
                  "n = %d: progress changed the counters", n);
        }
    }
}


int main() {
    testGuessCountersAndProgress();
    testInfiniteModeIsSound();
    testBorrowingGraphShape();
    testBorrowingIsSound();
    testGuessAnyIsSound();
    testRankFirstGuessesHighestM();
    testSeveralAssumptions();
    testBatchMatchesSequential();
    testBackwardsSweepMatchesDefinition();
    testRowSolverMatchesSweep();
    testLargeNGraphsAreBuilt();
    testSearchThreadsHaveABigStack();
    testParallelSearchMatchesSequential();
    testInfiniteModeIsReusable();
    testInfiniteDerivationsTransfer();
    testInfiniteModeFindsLemma19();
    testSolveGivesUpAtItsLimits();
    testGraphMatchesPaper();
    testGraphIsConsistent();
    testAcceleratedMovesExist();
    testStartStateMatchesPaper();
    testEveryStateMatchesDefinition();
    testGuessStatesAreTracked();
    testRecordedStepsReplayTheSolve();
    testReasonsAreTrue();

    if(failures == 0){
        printf("All tests passed\n");
        return 0;
    }
    printf("%d check(s) failed\n", failures);
    return 1;
}
