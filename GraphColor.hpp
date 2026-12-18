#ifndef GRAPH_COLOR_HPP
#define GRAPH_COLOR_HPP

#include "ZeckGame.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <pthread.h>
#include <stdexcept>
#include <string>
#include <thread>


//The kinds of steps recorded in a solve.
enum GraphColorEventType {
    EVENT_GUESS,      //A state is guessed to be losing. It becomes a guess state.
    EVENT_COLOR,      //A state was colored. color is 'g' (winning) or 'p' (losing).
    EVENT_UNCOLOR,    //A coloring was reverted while backtracking.
    EVENT_CONFLICT,   //A contradiction was found at this state.
    EVENT_END_GUESS,  //A guess led to a contradiction, so the state is winning and not a guess.
    EVENT_RESULT      //The solve is over. color is 1 if a contradiction was found, 0 if not.
};


//One step of a solve, recorded so that the GUI can replay it slowly.
//reason and the cause state explain a coloring or a contradiction: for example, a state is
//winning because it is a child of the losing cause state. cause is (-1, -1) when there is none.
struct GraphColorEvent {
    int type;
    int col;
    int row;
    int color;
    int guesses;    //Guess states standing after this step
    int reason;     //A GraphColorReason for EVENT_GUESS, EVENT_COLOR and EVENT_CONFLICT steps
    int causeCol;
    int causeRow;
};


//The keys that rank the uncolored states guessed by guessAny. Written +a, +b, +c on the command line.
enum GraphColorRankKey {
    RANK_NEEDY_PARENTS = 1,  //a
    RANK_C1_MOVES = 2,       //b, which is ones - twos
    RANK_FEW_CHILDREN = 3    //c, so +c means the most uncolored children and -c the fewest
};
const size_t MAX_RANK_KEYS = 3;


//Why a state was colored, or why a contradiction happened.
enum GraphColorReason {
    REASON_NONE,
    REASON_ASSUMPTION,           //The state the search starts by assuming is losing
    REASON_GUESS,                //Nothing more could be deduced, so the state was guessed to be losing.
                                 //The cause is the winning state that still needs a losing child, if any.
    REASON_GUESS_REFUTED,        //Guessing the state was losing led to a contradiction, so it is winning
    REASON_NO_MOVES,             //The state has no moves, so it is losing
    REASON_CHILD_OF_LOSING,      //A move from the losing cause state leads here, so it is winning
    REASON_PARENT_OF_LOSING,     //The state has a move to the losing cause state, so it is winning
    REASON_ONLY_CHILD_LEFT,      //The winning cause state needs a losing child and this is its last
                                 //uncolored child, so it is losing
    REASON_ALL_CHILDREN_WINNING, //Every move from the state leads to a winning state, so it is losing
    REASON_NO_LOSING_CHILD       //A contradiction: the winning state has no losing child and no way to get one
};


//A thread with a large stack. The search recurses once per guess, and a parallel search can be
//thousands of guesses deep, which overflows the small default stack of a std::thread (512 KB on
//macOS) and crashes the program. The stack is only reserved, and is used as the recursion needs it.
class BigStackThread {
    pthread_t handle;
    bool running = false;

    static void* entry(void* arg) {
        std::unique_ptr<std::function<void()>> task(static_cast<std::function<void()>*>(arg));
        (*task)();
        return nullptr;
    }

    public:
    BigStackThread() = default;
    BigStackThread(const BigStackThread&) = delete;
    BigStackThread& operator=(const BigStackThread&) = delete;

    ~BigStackThread() {
        join();
    }

    bool joinable() const {
        return running;
    }

    //Starts the task, which must not throw. Throws if no thread could be created.
    void start(std::function<void()> task) {
        std::function<void()>* heapTask = new std::function<void()>(std::move(task));
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        int result = -1;
        for(size_t megabytes : {512, 128, 32}){
            if(pthread_attr_setstacksize(&attr, megabytes << 20) == 0){
                result = pthread_create(&handle, &attr, entry, heapTask);
                if(result == 0){
                    break;
                }
            }
        }
        pthread_attr_destroy(&attr);
        if(result != 0){
            delete heapTask;
            throw std::runtime_error("could not start a thread");
        }
        running = true;
    }//EOF start

    void join() {
        if(running){
            pthread_join(handle, nullptr);
            running = false;
        }
    }//EOF join
};


//A state that a solve starts out by assuming has a color: 'p' (losing) or 'g' (winning).
struct Assumption {
    Loc loc;
    char color;
};


//The number of threads to use when requested is 0, which means one per core of this machine
//(or 1 if that is not known). Any other number is used as it is.
inline int threadsFor(int requested) {
    if(requested > 0){
        return requested;
    }
    int cores = (int)std::thread::hardware_concurrency();
    return cores > 0 ? cores : 1;
}//EOF threadsFor


/**
 * Searches for a contradiction in the game graph after assuming a state is losing.
 * A losing (purple) state has only winning children and only winning parents.
 * A winning (green) state has at least one losing child.
 * effCons[col][row] is the number of uncolored children of that state.
 * losingCons[col][row] is the number of children colored losing, so checking whether a
 * winning state already has a losing child takes constant time.
 */
class GraphColor {
    private:
    //A coloring that has been forced but not yet applied, and why it was forced
    struct Coloring {
        Loc loc;
        char color;
        int reason;
        Loc cause;
    };

    //Shared by every thread of one parallel search (see searchThreads).
    //found: some thread colored the whole graph, so there is no contradiction.
    //cancel: a thread stopped for another reason, so the others should stop too.
    //guesses and deepest count over all threads, for the progress line, and nextProgressNs is when
    //the next progress line is due, so that only one thread prints each one.
    struct SearchControl {
        std::atomic<int> spareThreads;
        std::atomic<bool> found{false};
        std::atomic<bool> cancel{false};
        std::atomic<long> guesses{0};
        std::atomic<int> deepest{0};
        std::atomic<int> nextThreadId{1};
        std::atomic<long long> nextProgressNs{0};
        int totalThreads;

        SearchControl(int threads) : spareThreads(threads - 1), totalThreads(threads) {}

        bool takeThread() {
            int spare = spareThreads.load();
            while(spare > 0){
                if(spareThreads.compare_exchange_weak(spare, spare - 1)){
                    return true;
                }
            }
            return false;
        }//EOF takeThread
    };

    //Thrown in a thread of a parallel search that was told to stop
    struct SolveCancelled {};

    //Guesses this deep or deeper never start another thread, because a thread has to copy the
    //state of the search, which costs more than it saves once the branches get small.
    static const int MAX_SPLIT_DEPTH = 12;

    struct SearchClone {};

    std::shared_ptr<SearchControl> control;      //Only set during a parallel search

    ZeckGraph* graph = nullptr;                  //Only set when this object built the graph itself
    std::vector<std::vector<GameState*>> columns;
    std::vector<std::vector<char>> colors;       //g - winning, p - losing, u - undetermined
    std::vector<std::vector<int>> effCons;
    std::vector<std::vector<int>> losingCons;
    std::vector<Loc> colorHistory;               //Every colored state, in the order it was colored
    std::deque<Coloring> pending;                //Colorings that have been forced but not yet applied
    int guessCount = 0;                          //Guess states that are currently standing
    int threadId = 0;                            //0 for the main thread, then one number per extra thread of a parallel search
    Loc guessParent = Loc{-1, -1};               //The winning state the latest guess was a child of

    //Only used when infinite is set. infinite is infiniteN as of the latest solve, because the
    //counters below must be kept up to date for as long as a coloring is in place.
    //A move is a C1 move when it only turns 2m ones into m twos.
    bool infinite = false;
    //Whether the graph was built with ZeckGraph's borrow option, which is the case exactly when a state
    //has a negative number of ones. Then every state has all of its moves other than C1, however few
    //ones it has, which is what makes the second finite count of infiniteCount hold for every state.
    bool borrowGraph = false;
    bool c1Ready = false;
    std::vector<std::vector<std::vector<char>>> parentC1;  //Per state, per parent: is the move a C1 move
    std::vector<std::vector<std::vector<char>>> childC1;   //Per state, per child: is the move a C1 move
    std::vector<std::vector<int>> purpleC1Parents;         //Losing parents that reach the state with a C1 move
    std::vector<std::vector<int>> nonC1Uncolored;          //Uncolored children not reached with a C1 move


    static bool isC1Move(const std::vector<Bin>& from, const std::vector<Bin>& to) {
        if(from.size() != to.size() || from.size() < 2){
            return false;
        }
        int ones = to[0] - from[0], twos = to[1] - from[1];
        if(twos <= 0 || ones != -2 * twos){
            return false;
        }
        for(size_t i = 2; i < from.size(); ++i){
            if(from[i] != to[i]){
                return false;
            }
        }
        return true;
    }//EOF isC1Move


    //Works out which moves are C1 moves, and the counters that depend on them.
    void prepareInfinite() {
        parentC1.assign(columns.size(), {});
        childC1.assign(columns.size(), {});
        purpleC1Parents.assign(columns.size(), {});
        nonC1Uncolored.assign(columns.size(), {});
        for(size_t col = 0; col < columns.size(); ++col){
            parentC1[col].resize(columns[col].size());
            childC1[col].resize(columns[col].size());
            purpleC1Parents[col].assign(columns[col].size(), 0);
            nonC1Uncolored[col].assign(columns[col].size(), 0);
        }
        for(auto& col : columns){
            for(GameState* state : col){
                Loc loc = state->location;
                //Each list is filled from the state's own parents and children lists, so that
                //the flags line up with them
                for(Loc childLoc : state->children){
                    char c1 = isC1Move(state->bins, columns[childLoc.col][childLoc.row]->bins);
                    childC1[loc.col][loc.row].push_back(c1);
                    if(!c1){
                        nonC1Uncolored[loc.col][loc.row] += 1;
                    }
                }
                for(Loc parentLoc : state->parents){
                    parentC1[loc.col][loc.row].push_back(isC1Move(columns[parentLoc.col][parentLoc.row]->bins, state->bins));
                }
            }
        }
        c1Ready = true;
    }//EOF prepareInfinite


    //The effective connections of a state when n is an infinite pool of ones: the number of its
    //children that are not winning yet, or -1 for infinitely many. A state has infinitely many
    //children through C1 moves, so the count is only finite in two cases.
    //1. It has a losing child, so it already has what a winning state needs and the count is 0.
    //2. It is reached from a losing state by a C1 move. Every C1 move from it then leads to a
    //   child of that losing state, which is winning, so only its other children are left.
    //   This needs all of its other children to be in the graph. In an ordinary graph that takes at
    //   least as many ones as twos, as otherwise some of them are missing. In a graph that borrows
    //   ones (see borrowGraph) every state has all of them.
    int infiniteCount(Loc loc) {
        if(losingCons[loc.col][loc.row] > 0){
            return 0;
        }
        const std::vector<Bin>& bins = columns[loc.col][loc.row]->bins;
        if(purpleC1Parents[loc.col][loc.row] > 0 && (borrowGraph || bins[0] >= bins[1])){
            return nonC1Uncolored[loc.col][loc.row];
        }
        return -1;
    }//EOF infiniteCount


    Loc findUncoloredNonC1Child(Loc loc) {
        GameState* state = columns[loc.col][loc.row];
        for(size_t i = 0; i < state->children.size(); ++i){
            Loc childLoc = state->children[i];
            if(!childC1[loc.col][loc.row][i] && colors[childLoc.col][childLoc.row] == 'u'){
                return childLoc;
            }
        }
        printf("Failed to find an uncolored child.");
        exit(1);
    }//EOF findUncoloredNonC1Child


    //The bins of a state written like the GUI does, largest Fibonacci number first.
    std::string binsString(Loc loc) {
        std::string text;
        for(int i = columns[loc.col][loc.row]->bins.size() - 1; i >= 0; --i){
            text += std::to_string((int)columns[loc.col][loc.row]->bins[i]);
            if(i > 0){
                text += ",";
            }
        }
        return text;
    }//EOF binsString


    //Thrown to stop a solve that has used up timeLimitMs or eventLimit
    struct SolveLimit {};

    std::chrono::steady_clock::time_point deadline;
    std::chrono::steady_clock::time_point startTime;
    std::chrono::steady_clock::time_point nextProgress;
    unsigned ticks = 0;

    void record(int type, Loc loc, int color, int reason = REASON_NONE, Loc cause = Loc{-1, -1}) {
        if(recordEvents){
            if(eventLimit > 0 && events.size() >= eventLimit){
                throw SolveLimit();
            }
            events.push_back(GraphColorEvent{type, loc.col, loc.row, color, guessCount, reason, cause.col, cause.row});
        }
    }//EOF record


    //A state is a guess state while its guessed color has not led to a contradiction.
    void startGuess(Loc loc, int reason, Loc cause) {
        ++guessCount;
        ++totalGuesses;
        if(guessCount > deepestGuess){
            deepestGuess = guessCount;
        }
        if(control){
            ++control->guesses;
            int seen = control->deepest.load();
            while(guessCount > seen && !control->deepest.compare_exchange_weak(seen, guessCount)){
            }
        }
        record(EVENT_GUESS, loc, 'p', reason, cause);
        if(printGuesses){
            printf("%sGuess: state (%d, %d) [%s] guessed purple. Guess states: %d\n",
                   threadTag().c_str(), loc.col, loc.row, binsString(loc).c_str(), guessCount);
        }
    }//EOF startGuess


    //The guessed color led to a contradiction, so the state has to be green. It is no longer
    //a guess, and only becomes one again if it is guessed again after backtracking past it.
    void endGuess(Loc loc) {
        --guessCount;
        record(EVENT_END_GUESS, loc, 'g');
        if(printGuesses){
            printf("%sContradiction: state (%d, %d) [%s] cannot be purple, so it is green and no longer a guess. Guess states: %d\n",
                   threadTag().c_str(), loc.col, loc.row, binsString(loc).c_str(), guessCount);
        }
    }//EOF endGuess


    //Which branch a printed line comes from in a parallel search: 0 is the main thread, and every
    //other number is a copy made for a green branch. Each line is printed by a single printf, so
    //lines from different branches do not mix. Guess states are counted per branch.
    std::string threadTag() {
        return control ? "[branch " + std::to_string(threadId) + "] " : "";
    }//EOF threadTag


    bool hasPurple(Loc loc) {
        return losingCons[loc.col][loc.row] > 0;
    }//EOF hasPurple


    Loc findUncoloredChild(Loc loc) {
        for(auto childLoc : columns[loc.col][loc.row]->children){
            if(colors[childLoc.col][childLoc.row] == 'u'){
                return childLoc;
            }
        }
        printf("Failed to find an uncolored child.");
        exit(1);
    }//EOF findUncoloredChild


    //Returns false if the state is winning but can no longer have a losing child.
    //Queues the colorings forced by the state's remaining uncolored children.
    bool checkState(Loc loc) {
        char color = colors[loc.col][loc.row];
        if(color == 'p' || hasPurple(loc)){
            return true;
        }

        if(infinite){
            //With infinitely many children nothing follows until the count is finite. An uncolored
            //state with a finite count is a C1 child of a losing state, which is about to be winning.
            int cons = infiniteCount(loc);
            if(cons == 0 && color == 'g'){
                return false;
            }
            if(cons == 1 && color == 'g'){
                pending.push_back(Coloring{findUncoloredNonC1Child(loc), 'p', REASON_ONLY_CHILD_LEFT, loc});
            }
            return true;
        }

        int cons = effCons[loc.col][loc.row];
        if(cons == 0){
            if(color == 'g'){
                return false;
            }
            pending.push_back(Coloring{loc, 'p', REASON_ALL_CHILDREN_WINNING, Loc{-1, -1}});
        }
        else if(cons == 1 && color == 'g'){
            pending.push_back(Coloring{findUncoloredChild(loc), 'p', REASON_ONLY_CHILD_LEFT, loc});
        }
        return true;
    }//EOF checkState


    //Stops the solve if it has run for longer than timeLimitMs. Called often, so the clock is
    //only read every so often unless force is set.
    //Also prints a progress line every progressMs milliseconds, if that is above 0.
    void checkTime(bool force) {
        if(timeLimitMs <= 0 && progressMs <= 0){
            return;
        }
        if(!force && (++ticks & 1023) != 0){
            return;
        }

        auto now = std::chrono::steady_clock::now();
        if(progressMs > 0){
            bool due = false;
            if(control){
                //Whichever thread moves the due time forward is the one that prints
                long long nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
                long long dueNs = control->nextProgressNs.load();
                due = nowNs >= dueNs &&
                      control->nextProgressNs.compare_exchange_strong(dueNs, nowNs + progressMs * 1000000LL);
            }
            else if(now >= nextProgress){
                due = true;
                nextProgress = now + std::chrono::milliseconds(progressMs);
            }
            if(due){
                double seconds = std::chrono::duration<double>(now - startTime).count();
                if(control){
                    printf("%.0fs: %d of %d threads busy, deepest %d, guesses so far %ld\n", seconds,
                           control->totalThreads - control->spareThreads.load(), control->totalThreads,
                           control->deepest.load(), control->guesses.load());
                }
                else{
                    printf("%.0fs: guess states %d, deepest %d, guesses so far %ld\n",
                           seconds, guessCount, deepestGuess, totalGuesses);
                }
                fflush(stdout);
            }
        }
        if(timeLimitMs > 0 && now > deadline){
            throw SolveLimit();
        }
    }//EOF checkTime


    //Applies forced colorings until none are left. Returns false on a contradiction.
    bool propagate() {
        while(!pending.empty()){
            checkTime(false);
            if(control && (control->found.load(std::memory_order_relaxed) || control->cancel.load(std::memory_order_relaxed))){
                throw SolveCancelled();
            }
            Coloring forced = pending.front();
            Loc loc = forced.loc;
            char color = forced.color;
            pending.pop_front();

            char& curr = colors[loc.col][loc.row];
            if(curr == color){
                continue;
            }
            if(curr != 'u'){
                record(EVENT_CONFLICT, loc, color, forced.reason, forced.cause);
                return false;
            }

            curr = color;
            colorHistory.push_back(loc);
            GameState* state = columns[loc.col][loc.row];
            for(size_t i = 0; i < state->parents.size(); ++i){
                Loc parentLoc = state->parents[i];
                effCons[parentLoc.col][parentLoc.row] -= 1;
                if(color == 'p'){
                    losingCons[parentLoc.col][parentLoc.row] += 1;
                }
                if(infinite && !parentC1[loc.col][loc.row][i]){
                    nonC1Uncolored[parentLoc.col][parentLoc.row] -= 1;
                }
            }
            if(infinite && color == 'p'){
                for(size_t i = 0; i < state->children.size(); ++i){
                    if(childC1[loc.col][loc.row][i]){
                        purpleC1Parents[state->children[i].col][state->children[i].row] += 1;
                    }
                }
            }
            //Recording can stop the solve, so it comes after every counter is up to date
            record(EVENT_COLOR, loc, color, forced.reason, forced.cause);

            if(color == 'p'){
                for(auto childLoc : state->children){
                    pending.push_back(Coloring{childLoc, 'g', REASON_CHILD_OF_LOSING, loc});
                }
                for(auto parentLoc : state->parents){
                    pending.push_back(Coloring{parentLoc, 'g', REASON_PARENT_OF_LOSING, loc});
                }
                if(infinite){
                    //Their count may just have become finite
                    for(size_t i = 0; i < state->children.size(); ++i){
                        Loc childLoc = state->children[i];
                        if(childC1[loc.col][loc.row][i] && !checkState(childLoc)){
                            record(EVENT_CONFLICT, childLoc, 'g', REASON_NO_LOSING_CHILD);
                            return false;
                        }
                    }
                }
            }
            else if(!checkState(loc)){
                record(EVENT_CONFLICT, loc, 'g', REASON_NO_LOSING_CHILD);
                return false;
            }

            for(auto parentLoc : state->parents){
                if(!checkState(parentLoc)){
                    record(EVENT_CONFLICT, parentLoc, 'g', REASON_NO_LOSING_CHILD);
                    return false;
                }
            }
        }
        return true;
    }//EOF propagate


    //Reverts every coloring made after colorHistory had the given size.
    void undoTo(size_t mark) {
        pending.clear();
        while(colorHistory.size() > mark){
            Loc loc = colorHistory.back();
            colorHistory.pop_back();
            GameState* state = columns[loc.col][loc.row];
            for(size_t i = 0; i < state->parents.size(); ++i){
                Loc parentLoc = state->parents[i];
                effCons[parentLoc.col][parentLoc.row] += 1;
                if(colors[loc.col][loc.row] == 'p'){
                    losingCons[parentLoc.col][parentLoc.row] -= 1;
                }
                if(infinite && !parentC1[loc.col][loc.row][i]){
                    nonC1Uncolored[parentLoc.col][parentLoc.row] += 1;
                }
            }
            if(infinite && colors[loc.col][loc.row] == 'p'){
                for(size_t i = 0; i < state->children.size(); ++i){
                    if(childC1[loc.col][loc.row][i]){
                        purpleC1Parents[state->children[i].col][state->children[i].row] -= 1;
                    }
                }
            }
            colors[loc.col][loc.row] = 'u';
            record(EVENT_UNCOLOR, loc, 0);
        }
    }//EOF undoTo


    //Picks an uncolored child of the winning state with the fewest uncolored children
    //that still needs a losing child. Falls back to any uncolored state, and returns
    //Loc{-1, -1} once every state is colored. guessParent is set to the winning state that
    //the guess is a child of, or Loc{-1, -1} when there is none.
    //With infinite only winning states with a finite count can be guessed from, and there is no
    //fallback, so Loc{-1, -1} means that nothing more can be derived.
    Loc findGuess() {
        int min = -1;
        Loc fewest = {-1, -1};
        Loc anyUncolored = {-1, -1};
        for(int x = 0; x < (int)columns.size(); ++x){
            for(int y = 0; y < (int)columns[x].size(); ++y){
                if(colors[x][y] == 'u'){
                    if(anyUncolored.col == -1){
                        anyUncolored = {x, y};
                    }
                }
                else if(colors[x][y] == 'g' && !hasPurple({x, y})){
                    int cons = infinite ? infiniteCount({x, y}) : effCons[x][y];
                    if(cons >= 0 && (min == -1 || cons < min)){
                        min = cons;
                        fewest = {x, y};
                    }
                }
            }
        }
        if(infinite && guessAny && rankFirst){
            //The ranking decides even when a winning state with a finite count could be guessed from. The
            //guess is then not tied to a winning state that needs a losing child, so it has no cause.
            guessParent = Loc{-1, -1};
            return rankedUncolored(anyUncolored);
        }
        guessParent = fewest;
        if(fewest.col != -1){
            return infinite ? findUncoloredNonC1Child(fewest) : findUncoloredChild(fewest);
        }
        if(infinite && guessAny){
            return rankedUncolored(anyUncolored);
        }
        return infinite ? Loc{-1, -1} : anyUncolored;
    }//EOF findGuess


    //The score of an uncolored state for one ranking key.
    //RANK_NEEDY_PARENTS: parents that are winning and have no losing child yet.
    //RANK_C1_MOVES: ones - twos (M). Without the division by 3 it orders states the same way as the
    //most C1 moves that keep ones >= twos, floor((ones - twos) / 3), and has fewer ties. It is also
    //defined when ones < twos, where it is negative.
    //RANK_FEW_CHILDREN: the state's own number of uncolored children.
    long rankScore(int key, Loc loc) {
        GameState* state = columns[loc.col][loc.row];
        if(key == RANK_NEEDY_PARENTS){
            long count = 0;
            for(Loc parent : state->parents){
                if(colors[parent.col][parent.row] == 'g' && !hasPurple(parent)){
                    ++count;
                }
            }
            return count;
        }
        if(key == RANK_C1_MOVES){
            return (long)state->bins[0] - state->bins[1];
        }
        return effCons[loc.col][loc.row];
    }//EOF rankScore


    //The uncolored state that ranks best under rankKeys, compared one key after the next.
    //The first state found wins ties, so without keys this is just the first uncolored state.
    Loc rankedUncolored(Loc firstUncolored) {
        if(rankKeys.empty() || firstUncolored.col == -1){
            return firstUncolored;
        }
        Loc best = {-1, -1};
        long bestScores[MAX_RANK_KEYS] = {};
        for(int x = 0; x < (int)columns.size(); ++x){
            for(int y = 0; y < (int)columns[x].size(); ++y){
                if(colors[x][y] != 'u'){
                    continue;
                }
                long scores[MAX_RANK_KEYS] = {};
                int better = 0;
                for(size_t i = 0; i < rankKeys.size() && i < MAX_RANK_KEYS; ++i){
                    long score = rankScore(std::abs(rankKeys[i]), {x, y});
                    scores[i] = rankKeys[i] < 0 ? -score : score;
                    if(best.col != -1 && better == 0){
                        better = scores[i] > bestScores[i] ? 1 : (scores[i] < bestScores[i] ? -1 : 0);
                        if(better < 0){
                            break;
                        }
                    }
                }
                if(best.col == -1 || better > 0){
                    best = {x, y};
                    std::copy(scores, scores + MAX_RANK_KEYS, bestScores);
                }
            }
        }
        return best;
    }//EOF rankedUncolored


    //Returns true if the graph can be fully colored from the current coloring.
    //In a parallel search a guess hands its green branch to another thread, when there is one
    //to spare, while this thread tries the purple branch. A contradiction needs both branches to
    //fail, and one branch that colors the graph is enough to stop the other, so this is sound.
    //depth counts the guesses made by this search.
    bool search(int depth = 0) {
        checkTime(true);
        Loc guess = findGuess();
        if(guess.col == -1){
            if(control){
                control->found = true;
            }
            return true;
        }

        size_t mark = colorHistory.size();
        Loc parent = guessParent;

        //The green branch starts from this state, so the copy is made before purple is tried
        std::unique_ptr<GraphColor> sibling;
        BigStackThread worker;
        std::exception_ptr siblingError;
        bool siblingResult = false;
        if(control && depth < MAX_SPLIT_DEPTH && control->takeThread()){
            sibling.reset(new GraphColor(*this, SearchClone()));
            GraphColor* other = sibling.get();
            std::shared_ptr<SearchControl> shared = control;
            try{
                worker.start([other, guess, depth, shared, &siblingResult, &siblingError]() {
                    try{
                        other->pending.push_back(Coloring{guess, 'g', REASON_GUESS_REFUTED, Loc{-1, -1}});
                        siblingResult = other->propagate() && other->search(depth + 1);
                    }
                    catch(...){
                        siblingError = std::current_exception();
                        shared->cancel = true;
                    }
                });
            }
            catch(const std::runtime_error&){
                //No thread could be made, so the green branch is tried on this thread after purple
                control->spareThreads++;
                sibling.reset();
            }
        }

        //Waits for the other thread, which has to be told to stop if this thread is done with it
        auto finishSibling = [&]() {
            if(worker.joinable()){
                worker.join();
                control->spareThreads++;
                totalGuesses += sibling->totalGuesses;
                deepestGuess = std::max(deepestGuess, sibling->deepestGuess);
            }
        };

        //Purple is the guess. If it leads to a contradiction the state must be green, which is
        //deduced rather than guessed, so the green attempt does not count as a guess state.
        bool purpleColors = false;
        try{
            startGuess(guess, REASON_GUESS, parent);
            pending.push_back(Coloring{guess, 'p', REASON_GUESS, parent});
            purpleColors = propagate() && search(depth + 1);
        }
        catch(...){
            if(worker.joinable()){
                control->cancel = true;
                finishSibling();
                //A limit in the other thread is the reason this one stopped, so it is the one to report
                if(siblingError){
                    try{
                        std::rethrow_exception(siblingError);
                    }
                    catch(const SolveLimit&){
                        throw;
                    }
                    catch(...){
                    }
                }
            }
            throw;
        }

        if(purpleColors){
            if(worker.joinable()){
                control->cancel = true;
                finishSibling();
            }
            return true;
        }
        undoTo(mark);
        endGuess(guess);

        if(sibling){
            finishSibling();
            if(siblingError){
                std::rethrow_exception(siblingError);
            }
            return siblingResult;
        }

        pending.push_back(Coloring{guess, 'g', REASON_GUESS_REFUTED, Loc{-1, -1}});
        if(propagate() && search(depth + 1)){
            return true;
        }
        undoTo(mark);
        return false;
    }//EOF search


    //Returns true if the graph can be fully colored from the current coloring, using
    //searchThreads threads if that is more than one.
    bool runSearch() {
        int threads = threadsFor(searchThreads);
        if(threads <= 1 || recordEvents){
            return search();
        }

        control = std::make_shared<SearchControl>(threads);
        control->guesses = totalGuesses;
        control->deepest = deepestGuess;
        control->nextProgressNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
            (startTime + std::chrono::milliseconds(progressMs)).time_since_epoch()).count();
        bool colors = false;
        try{
            colors = search();
        }
        catch(const SolveCancelled&){
            colors = control->found;
        }
        catch(...){
            control.reset();
            throw;
        }
        colors = colors || control->found;
        control.reset();
        if(colors){
            restore();
        }
        return colors;
    }//EOF runSearch


    //A copy of the search as it stands, for another thread. It shares the graph and the limits,
    //does not record or print, and counts its own guesses.
    GraphColor(const GraphColor& other, SearchClone) {
        columns = other.columns;
        colors = other.colors;
        effCons = other.effCons;
        losingCons = other.losingCons;
        colorHistory = other.colorHistory;
        guessCount = other.guessCount;
        guessParent = other.guessParent;
        infinite = other.infinite;
        borrowGraph = other.borrowGraph;
        c1Ready = other.c1Ready;
        parentC1 = other.parentC1;
        childC1 = other.childC1;
        purpleC1Parents = other.purpleC1Parents;
        nonC1Uncolored = other.nonC1Uncolored;
        control = other.control;
        deadline = other.deadline;
        startTime = other.startTime;
        nextProgress = other.nextProgress;
        printGuesses = other.printGuesses;
        threadId = control->nextThreadId++;
        recordEvents = false;
        seedTerminalStates = other.seedTerminalStates;
        infiniteN = other.infiniteN;
        guessAny = other.guessAny;
        rankFirst = other.rankFirst;
        rankKeys = other.rankKeys;
        timeLimitMs = other.timeLimitMs;
        progressMs = other.progressMs;
        deepestGuess = other.guessCount;
    }//EOF search clone constructor


    void init(const std::vector<std::vector<GameState*>>& existing) {
        columns = existing;
        for(auto& col : columns){
            for(GameState* state : col){
                if(state->bins[0] < 0){
                    borrowGraph = true;
                }
            }
        }

        if(columns.size() == 0){
            printf("Too small, exiting...");
            exit(1);
        }

        for(size_t col = 0; col < columns.size(); ++col){
            colors.push_back({});
            effCons.push_back({});
            losingCons.push_back({});
            for(size_t row = 0; row < columns[col].size(); ++row){
                colors[col].push_back('u');
                effCons[col].push_back(columns[col][row]->children.size());
                losingCons[col].push_back(0);
            }
        }
    }//EOF init


    public:
    bool printGuesses = true;                    //Whether guess states are printed to the console
    bool recordEvents = false;                   //Whether each step is saved to events
    bool seedTerminalStates = true;              //Whether states with no moves start out as losing
    //Treats n as an infinite pool of ones, so that a solve is not specific to one n. Effective
    //connections are then infinite unless they are one of the two finite cases (see infiniteCount).
    //Terminal states are not seeded, and a solve can end stuck instead of finishing the coloring.
    //A graph that borrows ones always solves this way, whatever this is set to.
    bool infiniteN = false;
    //With infiniteN, a guess is normally only made from a winning state that needs a losing child
    //and has a finite count. guessAny also guesses any uncolored state when there is none, which
    //is sound but made no difference to the result in the experiments (see plans/). It colors the
    //whole window and so ends stuck unless a contradiction was found, and it makes more guesses.
    //rankKeys picks which uncolored state to guess, compared key by key: a key is
    //RANK_NEEDY_PARENTS, RANK_C1_MOVES or RANK_FEW_CHILDREN, with a negative sign for lowest first.
    //No keys means the first uncolored state, which was the fastest.
    bool guessAny = false;
    std::vector<int> rankKeys;
    //With guessAny, rankFirst lets the ranking pick the state to guess even when there is a winning state
    //with a finite count to guess from, which is where the guess normally comes from. With the key
    //RANK_C1_MOVES alone that is the uncolored state with the highest ones - twos, even above the
    //children of the winning states that need a losing child. The search is still complete, so this
    //only changes the order of the guesses, and so the number of them.
    bool rankFirst = false;
    //Runs the search on this many threads, which are handed out to the green branches of the first
    //guesses (see search). 1 is the plain search, and 0 means one thread per core of this machine.
    //The answer is the same, and it is faster when
    //there is a lot to refute, but a search that finds a coloring early can be slower. Colorings are
    //spread over the threads, so without a contradiction none is left in place and no guess
    //states stand. The steps are not recorded, so recordEvents makes the search run on one thread.
    //Guesses and progress lines are still printed (tagged with the branch, see threadTag).
    int searchThreads = 1;
    bool stuck = false;                          //Whether the latest infiniteN solve found no contradiction
    int timeLimitMs = 0;                         //Gives up after this many milliseconds, if above 0
    int progressMs = 0;                          //Prints a line about the search this often, if above 0
    long totalGuesses = 0;                       //Guesses made by the latest solve, standing or not
    int deepestGuess = 0;                        //The most guess states that stood at once in the latest solve
    size_t eventLimit = 0;                       //Gives up after recording this many steps, if above 0
    bool gaveUp = false;                         //Whether the latest solve was stopped by a limit
    std::vector<GraphColorEvent> events;         //The steps of the latest solve, if recorded


    //Builds the graph for the given number of tokens and solves on it. With borrow the graph lets every
    //move other than C1 be made without having the ones (see ZeckGraph), which is the game with an
    //infinite pool of ones that is cut off where C1 runs out.
    GraphColor(int size, bool borrow = false) : graph(new ZeckGraph(size, 10000, borrow)) {
        graph->build();
        init(graph->getColumns());
    }//EOF GraphColor constructor


    //Solves on a graph that already exists, which must outlive this object.
    GraphColor(const std::vector<std::vector<GameState*>>& existing) {
        init(existing);
    }//EOF GraphColor constructor


    GraphColor(const GraphColor&) = delete;
    GraphColor& operator=(const GraphColor&) = delete;


    ~GraphColor() {
        delete graph;
    }//EOF GraphColor destructor


    //The number of guess states that are currently standing. After findContradiction this is
    //0 when a contradiction was found, because every guess was then reverted.
    int guessStates() {
        return guessCount;
    }//EOF guessStates


    //The color of a state: 'g' (winning), 'p' (losing) or 'u' (undetermined).
    char colorAt(int col, int row) {
        return colors[col][row];
    }//EOF colorAt


    //Removes every coloring, including the ones left behind by a successful search.
    void restore() {
        undoTo(0);
        guessCount = 0;
    }//EOF restore


    //Assumes the given state is losing, and returns true if that leads to a contradiction,
    //meaning the state is winning. Returns false if the graph can be fully colored with
    //the state losing, in which case that coloring is left in place.
    //The assumption is the first guess state. When it leads to a contradiction it is no longer
    //a guess, and the colors that caused the contradiction are left in place.
    //If timeLimitMs or eventLimit is reached first, the solve is undone and abandoned, gaveUp is
    //set, false is returned, and the only recorded step is a result step with color 2.
    //With infiniteN, false means that no contradiction could be derived (stuck is set and the
    //result step has color 3), which does not show that the state is losing.
    bool findContradiction(int guess_col, int guess_row) {
        return findContradiction(std::vector<Assumption>{Assumption{Loc{guess_col, guess_row}, 'p'}});
    }//EOF findContradiction


    //Finds the state with these bins, which can be shorter than the bins of a state (the missing
    //bins are 0). Returns Loc{-1, -1} if there is no such state in the graph.
    Loc locate(const std::vector<Bin>& wanted) {
        for(auto& col : columns){
            for(GameState* state : col){
                bool same = true;
                for(size_t i = 0; i < state->bins.size() && same; ++i){
                    same = state->bins[i] == (i < wanted.size() ? wanted[i] : 0);
                }
                for(size_t i = state->bins.size(); i < wanted.size() && same; ++i){
                    same = wanted[i] == 0;
                }
                if(same){
                    return state->location;
                }
            }
        }
        return Loc{-1, -1};
    }//EOF locate


    //The assumptions for step k of the induction behind Conjecture 1.7: every state
    //(0, ..., 0, i, 0, n - 3i) with i < k is losing, and (0, ..., 0, k, 0, n - 3k) is winning. i is
    //the number of threes, so the bins are n - 3i ones, no twos and i threes. i = 0 is the start state,
    //which is the assumption that Player 2 wins. The start state comes first, because the first
    //assumption is the guess state of the solve. Returns an empty list if a state does not exist for
    //this n, which happens when 3k > n.
    std::vector<Assumption> inductionAssumptions(int k) {
        std::vector<Assumption> assumptions;
        int n = columns[0][0]->bins[0];
        for(int i = 0; i <= k; ++i){
            if(3 * i > n){
                return {};
            }
            std::vector<Bin> bins(3, 0);
            bins[0] = n - 3 * i;
            bins[2] = i;
            Loc loc = locate(bins);
            if(loc.col == -1){
                return {};
            }
            assumptions.push_back(Assumption{loc, i < k ? 'p' : 'g'});
        }
        return assumptions;
    }//EOF inductionAssumptions


    //Assumes every state of the list has its color, and returns true if that leads to a
    //contradiction, meaning the assumptions cannot all hold. The first assumption is the guess state:
    //it counts as the first guess, and when the assumptions lead to a contradiction it is no longer
    //one. Everything else works as for a single state (see above), including the limits and what
    //false means with infiniteN.
    bool findContradiction(const std::vector<Assumption>& assumptions) {
        restore();
        infinite = infiniteN || borrowGraph;   //A graph that borrows ones is only meaningful with infinite n
        if(infinite && !c1Ready){
            prepareInfinite();
        }
        events.clear();
        gaveUp = false;
        stuck = false;
        ticks = 0;
        totalGuesses = 0;
        deepestGuess = 0;
        startTime = std::chrono::steady_clock::now();
        nextProgress = startTime + std::chrono::milliseconds(progressMs);
        deadline = startTime + std::chrono::milliseconds(timeLimitMs);

        try{
            Loc assumed = assumptions.at(0).loc;
            startGuess(assumed, REASON_ASSUMPTION, Loc{-1, -1});
            for(const Assumption& assumption : assumptions){
                pending.push_back(Coloring{assumption.loc, assumption.color, REASON_ASSUMPTION, Loc{-1, -1}});
            }
            if(seedTerminalStates && !infinite){
                for(auto& col : columns){
                    for(GameState* state : col){
                        if(state->children.empty()){
                            pending.push_back(Coloring{state->location, 'p', REASON_NO_MOVES, Loc{-1, -1}});
                        }
                    }
                }
            }

            bool contradiction = !propagate() || !runSearch();
            if(contradiction){
                endGuess(assumed);
            }
            stuck = infinite && !contradiction;
            record(EVENT_RESULT, Loc{-1, -1}, contradiction ? 1 : (stuck ? 3 : 0));
            return contradiction;
        }
        catch(const SolveLimit&){
            gaveUp = true;
            bool recording = recordEvents;
            recordEvents = false;
            restore();
            recordEvents = recording;
            events.clear();
            record(EVENT_RESULT, Loc{-1, -1}, 2);
            return false;
        }
    }//EOF findContradiction

};//EOF GraphColor class

#endif /* GRAPH_COLOR_HPP */
