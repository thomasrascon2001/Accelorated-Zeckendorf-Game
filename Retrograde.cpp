#include "Retrograde.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

//Usage: ./retrograde [n] [--graph]
//       ./retrograde --range FROM TO [--only-player2] [--threads N] [--graph]
//Colors the game for n tokens from the end back to the start (see Retrograde.hpp), which says
//who has the winning strategy for n without assuming or guessing anything. Prints whether
//Player 1 (the first to move from the start state) wins, and the winning first move when there
//is one. The default n is 30.
//By default it uses row compression with reverse marking (Tony Newton), which never builds the
//graph: the states that differ only in their ones and twos form a row with at most one losing
//state, and a sweep over the rows from the end finds it. It prints how many rows there are and
//how many have a losing state. n = 240 takes a few seconds; n is limited to 1023.
//--graph builds the whole graph and colors it state by state instead, and prints how many states
//are winning and losing. It is the older, slower way, and runs out of memory at a few hundred.
//--range does that for every n from FROM to TO and prints one line each, then lists the n where
//Player 2 wins, which the paper's Conjecture 1.6 says stop after n = 9.
//--only-player2 prints just the lines where Player 2 wins.
//--threads N solves the values of n in a range on N threads, one n per thread at a time. Every n
//is solved on its own, so they do not share anything. The default (and --threads 0) is half the
//logical cores, because building graphs allocates heavily and more threads were slower. The lines
//are still printed in order of n, each as soon as it and every smaller n are done.
//Build: g++ -O2 -std=c++17 -pthread -o retrograde Retrograde.cpp ZeckGame.cpp

struct Outcome {
    bool player1Wins;
    int firstMove;      //Size of the winning first C1 batch, 0 when Player 2 wins, -1 in --graph mode
    long wins;          //--graph: winning states. Rows: rows with a losing state
    long losses;        //--graph: losing states. Rows: rows with no losing state
    long long states;   //States in the game. --graph colored each one; rows covered them without visiting them
    long markings;      //Rows only
    double seconds;
};

static Outcome solveWithGraph(int n) {
    ZeckGraph graph(n, 10000);
    graph.build();
    auto start = std::chrono::steady_clock::now();
    auto winning = solveBackwards(graph.getColumns());
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    Outcome outcome{(bool)winning[0][0], -1, 0, 0, 0, 0, seconds};
    for(const auto& col : winning){
        for(char w : col){
            (w ? outcome.wins : outcome.losses)++;
        }
    }
    outcome.states = outcome.wins + outcome.losses;
    return outcome;
}//EOF solveWithGraph


static Outcome solveWithRows(int n) {
    auto start = std::chrono::steady_clock::now();
    RowSolver solver(n);
    solver.solve();
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return Outcome{solver.startLoser > 0, solver.startLoser, solver.losingRows,
                   solver.rows - solver.losingRows, solver.states, solver.markings, seconds};
}//EOF solveWithRows


static Outcome solveFor(int n, bool useGraph) {
    return useGraph ? solveWithGraph(n) : solveWithRows(n);
}//EOF solveFor


int main(int argc, char* argv[]) {
    int n = 30;
    bool range = false;
    bool onlyPlayer2 = false;
    bool useGraph = false;
    int from = 0, to = 0;
    //Building a graph allocates heavily, and it is most of the time, so more threads than about half
    //the logical cores did not help: on a machine with 4 performance and 4 efficiency cores,
    //n = 120 to 135 took 112 s on 1 thread, 50 s on 4 and 146 s on 8. So that is the default.
    int threads = (int)std::thread::hardware_concurrency() / 2;
    if(threads < 1){
        threads = 1;
    }
    for(int i = 1; i < argc; ++i){
        if(strcmp(argv[i], "--range") == 0){
            if(i + 2 >= argc || atoi(argv[i + 1]) < 1 || atoi(argv[i + 2]) < atoi(argv[i + 1])){
                printf("--range expects two numbers, FROM and TO, with FROM at least 1 and TO at least FROM\n");
                return 1;
            }
            range = true;
            from = atoi(argv[++i]);
            to = atoi(argv[++i]);
        }
        else if(strcmp(argv[i], "--threads") == 0){
            if(i + 1 >= argc || atoi(argv[i + 1]) < 0 || (atoi(argv[i + 1]) == 0 && argv[i + 1][0] != '0')){
                printf("--threads expects a number, 0 for the default (half the logical cores)\n");
                return 1;
            }
            int requested = atoi(argv[++i]);
            if(requested > 0){
                threads = requested;
            }
        }
        else if(strcmp(argv[i], "--only-player2") == 0){
            onlyPlayer2 = true;
        }
        else if(strcmp(argv[i], "--graph") == 0){
            useGraph = true;
        }
        else if(argv[i][0] == '-'){
            printf("Unknown option: %s\n", argv[i]);
            return 1;
        }
        else{
            n = atoi(argv[i]);
            if(n < 1){
                printf("n has to be a whole number of at least 1, got \"%s\"\n", argv[i]);
                return 1;
            }
        }
    }

    if(!useGraph && (range ? to : n) > RowSolver::MAX_N){
        int big = range ? to : n;
        printf("Row compression handles n up to %d. Use --graph for larger n (it will need a lot of memory).\n", RowSolver::MAX_N);
        printf("n = %d has %s states.\n", big, RowSolver::toString(RowSolver::countStates(big)).c_str());
        return 1;
    }

    if(!range){
        Outcome outcome = solveFor(n, useGraph);
        printf("n = %d: Player %d wins\n", n, outcome.player1Wins ? 1 : 2);
        if(useGraph){
            printf("%lld states: %ld winning, %ld losing (colored in %.3f s)\n", outcome.states,
                   outcome.wins, outcome.losses, outcome.seconds);
        }
        else{
            if(outcome.player1Wins){
                printf("The winning first move is C1 made %d time%s\n", outcome.firstMove, outcome.firstMove == 1 ? "" : "s");
            }
            printf("%ld rows covering %lld states: %ld rows with a losing state, %ld without, %ld markings (solved in %.3f s)\n",
                   outcome.wins + outcome.losses, outcome.states, outcome.wins, outcome.losses, outcome.markings, outcome.seconds);
        }
        return 0;
    }

    //Workers take the next n off a shared counter and store the result. The main thread prints the
    //results in order of n as they become available.
    int count = to - from + 1;
    if(threads > count){
        threads = count;
    }
    std::vector<Outcome> outcomes(count);
    std::vector<char> done(count, 0);
    std::mutex lock;
    std::condition_variable finished;
    std::atomic<int> next(0);

    auto work = [&]() {
        for(int i = next++; i < count; i = next++){
            Outcome outcome = solveFor(from + i, useGraph);
            std::lock_guard<std::mutex> guard(lock);
            outcomes[i] = outcome;
            done[i] = 1;
            finished.notify_all();
        }
    };
    std::vector<std::thread> pool;
    for(int i = 0; i < threads; ++i){
        pool.emplace_back(work);
    }

    std::vector<int> player2Wins;
    for(int i = 0; i < count; ++i){
        Outcome outcome;
        {
            std::unique_lock<std::mutex> guard(lock);
            finished.wait(guard, [&]() { return done[i] != 0; });
            outcome = outcomes[i];
        }
        int m = from + i;
        if(!outcome.player1Wins){
            player2Wins.push_back(m);
        }
        if(!onlyPlayer2 || !outcome.player1Wins){
            if(useGraph){
                printf("n = %d: Player %d wins (%lld states, %ld winning, %ld losing, %.3f s)\n", m,
                       outcome.player1Wins ? 1 : 2, outcome.states, outcome.wins, outcome.losses, outcome.seconds);
            }
            else{
                printf("n = %d: Player %d wins (first move C1 x %d, %ld rows, %lld states, %ld losing rows, %.3f s)\n", m,
                       outcome.player1Wins ? 1 : 2, outcome.firstMove, outcome.wins + outcome.losses, outcome.states, outcome.wins, outcome.seconds);
            }
            fflush(stdout);
        }
    }
    for(std::thread& thread : pool){
        thread.join();
    }

    if(player2Wins.empty()){
        printf("Player 1 wins for every n from %d to %d.\n", from, to);
    }
    else{
        printf("Player 2 wins for n =");
        for(int m : player2Wins){
            printf(" %d", m);
        }
        printf(" (from %d to %d).\n", from, to);
    }
    return 0;
}//EOF main
