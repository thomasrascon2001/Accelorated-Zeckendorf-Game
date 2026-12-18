#ifndef GRAPH_BATCH_HPP
#define GRAPH_BATCH_HPP

#include "GraphColor.hpp"
#include <atomic>
#include <thread>
#include <vector>


//The outcome of one solve in a batch.
struct BatchResult {
    bool contradiction = false;  //The assumed state is winning
    bool stuck = false;          //Infinite n, and no contradiction could be derived
    bool gaveUp = false;         //The time limit was reached
    long guesses = 0;            //Guesses made by this solve
};


//The settings every solve in a batch uses. These are the GraphColor settings that matter for a
//batch, copied into each solver.
struct BatchSettings {
    bool seedTerminalStates = true;
    bool infiniteN = false;
    bool guessAny = false;
    std::vector<int> rankKeys;
    bool rankFirst = false;
    int timeLimitMs = 0;  //Per solve
};


//Solves with every state of the graph assumed losing in turn, spread over the given number of
//threads, and returns one result per state in column order (column 0 first, then its rows).
//The solves are independent: each thread has its own GraphColor, and a GraphColor only reads the
//graph, so the graph is shared and the results are the same as solving one state after the
//other, whatever the number of threads. threads of 0 means one per core.
inline std::vector<BatchResult> solveAllStates(const std::vector<std::vector<GameState*>>& columns,
                                               const BatchSettings& settings, unsigned threads = 0) {
    std::vector<Loc> states;
    for(int col = 0; col < (int)columns.size(); ++col){
        for(int row = 0; row < (int)columns[col].size(); ++row){
            states.push_back(Loc{col, row});
        }
    }
    std::vector<BatchResult> results(states.size());

    if(threads == 0){
        threads = std::thread::hardware_concurrency();
    }
    if(threads == 0){
        threads = 1;
    }
    if(threads > states.size()){
        threads = states.size() > 0 ? states.size() : 1;
    }

    //Threads take the next state off a shared counter, so a slow solve does not hold up the rest
    std::atomic<size_t> next(0);
    auto work = [&]() {
        GraphColor solver(columns);
        solver.printGuesses = false;
        solver.seedTerminalStates = settings.seedTerminalStates;
        solver.infiniteN = settings.infiniteN;
        solver.guessAny = settings.guessAny;
        solver.rankKeys = settings.rankKeys;
        solver.rankFirst = settings.rankFirst;
        solver.timeLimitMs = settings.timeLimitMs;
        for(size_t i = next++; i < states.size(); i = next++){
            BatchResult& result = results[i];
            result.contradiction = solver.findContradiction(states[i].col, states[i].row);
            result.stuck = solver.stuck;
            result.gaveUp = solver.gaveUp;
            result.guesses = solver.totalGuesses;
        }
    };

    //The pool threads need a big stack, because a solve recurses once per guess (see BigStackThread)
    std::vector<std::unique_ptr<BigStackThread>> pool;
    for(unsigned i = 1; i < threads; ++i){
        pool.emplace_back(new BigStackThread());
        pool.back()->start(work);
    }
    work();
    for(auto& thread : pool){
        thread->join();
    }
    return results;
}//EOF solveAllStates

#endif /* GRAPH_BATCH_HPP */
