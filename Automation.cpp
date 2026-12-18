#include "CommandLine.hpp"
#include "GraphBatch.hpp"
#include <algorithm>
#include <cstring>
#include <string>

//Usage: ./automation [n] [--no-seed] [--infinite] [--quiet] [--progress] [--timeout SECONDS] [--no-timeout]
//                     [--guess-any] [--rank KEYS] [--m-first] [--borrow] [--all-states] [--threads N] [--search-threads N]
//Assumes the starting state of the n-token game is losing and looks for a contradiction.
//By default every state with no moves is also treated as losing, which lets the deductions
//color the whole graph without guessing. --no-seed leaves them undetermined, so the search
//has to guess like a person would. --infinite treats n as an infinite pool of ones, so what is
//found does not depend on n. It can end stuck, which says nothing about who wins.
//By default a line is printed for every guess. --quiet prints only the result. --progress prints
//one line a second instead of a line per guess, which is much less when there are millions.
//--timeout gives up after that many seconds, and 0 means never. --no-timeout is the same as --timeout 0,
//so the solve runs until it finishes. The default is 60 with --infinite,
//and never otherwise.
//--guess-any (only with --infinite) also guesses any uncolored state once no winning state with a finite
//count is left to guess from. --rank KEYS does the same and picks the state by KEYS: up to three of
//a, b and c, each with + (highest first) or - (lowest first), for example +b+a. a is the number of
//winning parents without a losing child, b is M = ones - twos (no division by 3 is needed to compare),
//and c is the state's own number of uncolored children. Without --rank the first uncolored state is
//guessed.
//--m-first (only with --infinite) guesses the uncolored state with the highest M = ones - twos first,
//even above the children of the winning states that need a losing child, which is where guesses normally
//come from. It implies --guess-any, and without --rank it ranks by +b alone. The search is still complete,
//so it only changes the order of the guesses.
//--borrow (only with --infinite) builds the graph so that every move other than C1 can be made without
//having the ones, which is the game with an infinite pool of ones that is cut off where C1 runs out (n is
//the cutoff for C1). The ones can go negative, down to -(n / 2), so the graph has the n graph plus the
//states reached by borrowing, up to a non-ones value of n + n / 2. Every state then has all of its
//moves other than C1, so the incomplete states of the plain window are gone.
//--all-states assumes every state in turn instead of only the start state, and prints how many of them
//were winning (a contradiction was found) and how long it took. It spreads the solves over --threads
//N threads (default one per core). The result does not depend on the number of threads.
//--search-threads [N|auto] runs the search for one start state on N threads: each guess gives its green
//branch to a spare thread while the purple branch runs on the current one. Without a number, or with
//auto or 0, it uses one thread per core. A number straight after the flag is taken as N, not as n, so
//give n before the flag or write auto. This is for one start state, not --all-states.
//--range FROM TO solves n = FROM, FROM + 1, ... in turn and stops at the first n where a full
//contradiction is found (not stuck, not given up, not a loss for Player 2's assumption), printing a line
//for each n. It prints no per-guess lines, and with --quiet only the last line.
int main(int argc, char* argv[]) {
    int size = 30;
    bool seed = true;
    bool infinite = false;
    bool quiet = false;
    bool progress = false;
    int timeoutSeconds = -1;
    bool guessAny = false;
    bool mFirst = false;
    bool borrow = false;
    std::vector<int> rankKeys;
    bool allStates = false;
    int threads = 0;
    int searchThreads = 1;
    bool range = false;
    int rangeFrom = 0;
    int rangeTo = 0;
    for(int i = 1; i < argc; ++i){
        if(strcmp(argv[i], "--no-seed") == 0){
            seed = false;
        }
        else if(strcmp(argv[i], "--all-states") == 0){
            allStates = true;
        }
        else if(strcmp(argv[i], "--threads") == 0 && i + 1 < argc){
            threads = atoi(argv[++i]);
            if(threads < 1){
                printf("--threads expects a number of at least 1\n");
                return 1;
            }
        }
        else if(strcmp(argv[i], "--search-threads") == 0){
            //A number, "auto", or nothing at all means one thread per core
            searchThreads = 0;
            if(i + 1 < argc && strcmp(argv[i + 1], "auto") == 0){
                ++i;
            }
            else if(i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9'){
                searchThreads = atoi(argv[++i]);
            }
        }
        else if(strcmp(argv[i], "--infinite") == 0){
            infinite = true;
        }
        else if(strcmp(argv[i], "--quiet") == 0){
            quiet = true;
        }
        else if(strcmp(argv[i], "--progress") == 0){
            progress = true;
        }
        else if(strcmp(argv[i], "--borrow") == 0){
            borrow = true;
        }
        else if(strcmp(argv[i], "--guess-any") == 0){
            guessAny = true;
        }
        else if(strcmp(argv[i], "--m-first") == 0){
            mFirst = true;
            guessAny = true;
        }
        else if(strcmp(argv[i], "--rank") == 0 && i + 1 < argc){
            if(!parseRank(argv[++i], rankKeys)){
                printf("Bad --rank value, expected up to three of +a/-a, +b/-b, +c/-c, such as +b+a\n");
                return 1;
            }
            guessAny = true;
        }
        else if(strcmp(argv[i], "--range") == 0){
            if(i + 2 >= argc || atoi(argv[i + 1]) < 1 || atoi(argv[i + 2]) < atoi(argv[i + 1])){
                printf("--range expects two numbers, FROM and TO, with FROM at least 1 and TO at least FROM\n");
                return 1;
            }
            range = true;
            rangeFrom = atoi(argv[++i]);
            rangeTo = atoi(argv[++i]);
        }
        else if(strcmp(argv[i], "--no-timeout") == 0){
            timeoutSeconds = 0;
        }
        else if(strcmp(argv[i], "--timeout") == 0 && i + 1 < argc){
            timeoutSeconds = atoi(argv[++i]);
        }
        else if(argv[i][0] == '-'){
            printf("Unknown option, or a missing value for it: %s. If it is a new flag, rebuild with: g++ -O2 -std=c++17 -pthread -o automation Automation.cpp ZeckGame.cpp\n", argv[i]);
            return 1;
        }
        else{
            size = atoi(argv[i]);
            if(size < 1){
                printf("n has to be a whole number of at least 1, got \"%s\"\n", argv[i]);
                return 1;
            }
        }
    }
    if(timeoutSeconds < 0){
        timeoutSeconds = infinite ? 60 : 0;
    }

    if(borrow && !infinite){
        printf("Note: --borrow only applies with --infinite, so it is ignored.\n");
        borrow = false;
    }
    if(borrow && allStates){
        printf("--borrow cannot be combined with --all-states\n");
        return 1;
    }
    if(guessAny && !infinite){
        printf("Note: --guess-any, --rank and --m-first only apply with --infinite, so they are ignored.\n");
    }
    if(mFirst && rankKeys.empty()){
        rankKeys.push_back(RANK_C1_MOVES);   //The highest M first, which is ones - twos
    }

    if(allStates){
        ZeckGraph zeckGraph(size, 10000);
        zeckGraph.build();
        BatchSettings settings;
        settings.seedTerminalStates = seed;
        settings.infiniteN = infinite;
        settings.guessAny = guessAny;
        settings.rankFirst = mFirst;
        settings.rankKeys = rankKeys;
        settings.timeLimitMs = timeoutSeconds * 1000;

        auto start = std::chrono::steady_clock::now();
        std::vector<BatchResult> results = solveAllStates(zeckGraph.getColumns(), settings, threads);
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

        long winning = 0, notFound = 0, gaveUp = 0, guesses = 0;
        for(const BatchResult& result : results){
            winning += result.contradiction;
            gaveUp += result.gaveUp;
            notFound += !result.contradiction && !result.gaveUp;
            guesses += result.guesses;
        }
        printf("%zu states assumed losing: %ld contradictions, %ld without one%s, %ld gave up\n",
               results.size(), winning, notFound, infinite ? " (stuck)" : " (losing states)", gaveUp);
        printf("Guesses made: %ld, time: %.3f s, threads: %u\n", guesses, seconds,
               threads > 0 ? (unsigned)threads : std::max(1u, std::thread::hardware_concurrency()));
        return 0;
    }

    if(range && allStates){
        printf("--range cannot be combined with --all-states\n");
        return 1;
    }

    int usedThreads = threadsFor(searchThreads);
    if(usedThreads > 1){
        printf("Searching on %d threads.%s\n", usedThreads,
               (!quiet && !progress && !range) ? " Each line is tagged with the branch that printed it." : "");
    }

    //With --range each n in turn is solved, and it stops at the first n with a full contradiction
    std::vector<int> sizes;
    if(range){
        for(int n = rangeFrom; n <= rangeTo; ++n){
            sizes.push_back(n);
        }
    }
    else{
        sizes.push_back(size);
    }

    for(int n : sizes){
        GraphColor graph(n, borrow);
        graph.searchThreads = searchThreads;
        graph.seedTerminalStates = seed;
        graph.infiniteN = infinite;
        graph.guessAny = guessAny;
        graph.rankFirst = mFirst;
        graph.rankKeys = rankKeys;
        graph.timeLimitMs = timeoutSeconds * 1000;
        graph.printGuesses = !quiet && !progress && !range;
        graph.progressMs = (progress && !quiet) ? 1000 : 0;

        auto start = std::chrono::steady_clock::now();
        bool contradiction = graph.findContradiction(0, 0);
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

        if(range){
            if(!quiet){
                const char* outcome = contradiction ? "contradiction" : (graph.gaveUp ? "gave up" : (graph.stuck ? "stuck" : "no contradiction"));
                printf("n = %d: %s (guesses %ld, most guess states at once %d, %.3f s)\n",
                       n, outcome, graph.totalGuesses, graph.deepestGuess, seconds);
                fflush(stdout);
            }
            if(contradiction){
                printf("Full contradiction at n = %d.\n", n);
                return 0;
            }
            continue;
        }

        if(contradiction){
            printf("Returned true\n");
        }
        else if(graph.gaveUp){
            printf("Gave up after %d seconds\n", timeoutSeconds);
        }
        else if(graph.stuck){
            printf("Stuck: no contradiction can be derived with infinite n\n");
        }
        else{
            printf("Returned false\n");
        }
        if(!quiet){
            printf("Guesses made: %ld, most guess states at once: %d\n", graph.totalGuesses, graph.deepestGuess);
        }
    }

    if(range){
        printf("No full contradiction for any n from %d to %d.\n", rangeFrom, rangeTo);
    }
    return 0;
}//EOF main
