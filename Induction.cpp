#include "CommandLine.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

//Usage: ./induction K [options]
//       ./induction --k-range FROM TO [options]
//Checks step K of the induction behind Conjecture 1.7 of "The Accelerated Zeckendorf Game". The
//conjecture says that if Player 2 wins, then every state (0, ..., 0, k, 0, n - 3k) (k threes, no
//twos, the rest ones) is losing. It is proved by strong induction on k, by contradiction, with n fixed.
//Step K assumes that every such state with i < K is losing (i = 0 is the start state, so this is the
//assumption that Player 2 wins) and that the state with K threes is winning, and looks for a
//contradiction. A contradiction means that step K holds given the earlier steps. For odd K that is
//Lemma 2.4 of the paper, and K = 2 and K = 4 are its Figures 2 and 3. The paper could not prove K = 6.
//
//This is not the brute-force solve of ./automation, which only assumes the start state is losing.
//The solver always treats n as an infinite pool of ones, so a contradiction does not depend on n, and
//stuck means the rules cannot decide it (it says nothing about who wins).
//
//Options:
//  --n N              the n to use. The default is 3K + 12. N has to be at least 3K.
//  --n-range FROM TO  every n from FROM to TO, with a summary line for each K. n below 3K is skipped.
//  --timeout SECONDS  gives up on one run after that long (default 60). --no-timeout never gives up.
//  --progress         prints a line a second while a run goes on. --quiet prints only the summaries.
//  --guess-any, --rank KEYS, --search-threads [N|auto]  work as in ./automation.
//Build: g++ -O2 -std=c++17 -pthread -o induction Induction.cpp ZeckGame.cpp

int main(int argc, char* argv[]) {
    int kFrom = -1, kTo = -1;
    int nFrom = -1, nTo = -1;
    int timeoutSeconds = 60;
    bool quiet = false, progress = false, guessAny = false;
    int searchThreads = 1;
    std::vector<int> rankKeys;

    auto number = [&](int i, const char* flag) -> int {
        if(i >= argc || argv[i][0] < '0' || argv[i][0] > '9'){
            printf("%s expects a whole number\n", flag);
            exit(1);
        }
        return atoi(argv[i]);
    };

    for(int i = 1; i < argc; ++i){
        if(strcmp(argv[i], "--k-range") == 0){
            kFrom = number(i + 1, "--k-range");
            kTo = number(i + 2, "--k-range");
            i += 2;
        }
        else if(strcmp(argv[i], "--n") == 0){
            nFrom = nTo = number(i + 1, "--n");
            ++i;
        }
        else if(strcmp(argv[i], "--n-range") == 0){
            nFrom = number(i + 1, "--n-range");
            nTo = number(i + 2, "--n-range");
            i += 2;
        }
        else if(strcmp(argv[i], "--timeout") == 0){
            timeoutSeconds = number(i + 1, "--timeout");
            ++i;
        }
        else if(strcmp(argv[i], "--no-timeout") == 0){
            timeoutSeconds = 0;
        }
        else if(strcmp(argv[i], "--progress") == 0){
            progress = true;
        }
        else if(strcmp(argv[i], "--quiet") == 0){
            quiet = true;
        }
        else if(strcmp(argv[i], "--guess-any") == 0){
            guessAny = true;
        }
        else if(strcmp(argv[i], "--rank") == 0 && i + 1 < argc){
            if(!parseRank(argv[++i], rankKeys)){
                printf("Bad --rank value, expected up to three of +a/-a, +b/-b, +c/-c, such as +b+a\n");
                return 1;
            }
            guessAny = true;
        }
        else if(strcmp(argv[i], "--search-threads") == 0){
            searchThreads = 0;
            if(i + 1 < argc && strcmp(argv[i + 1], "auto") == 0){
                ++i;
            }
            else if(i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9'){
                searchThreads = atoi(argv[++i]);
            }
        }
        else if(argv[i][0] == '-'){
            printf("Unknown option, or a missing value for it: %s\n", argv[i]);
            return 1;
        }
        else if(kFrom < 0){
            kFrom = kTo = number(i, "K");
        }
        else{
            printf("Unexpected argument: %s\n", argv[i]);
            return 1;
        }
    }

    if(kFrom < 1 || kTo < kFrom){
        printf("Usage: ./induction K [options], or ./induction --k-range FROM TO [options]. K has to be at least 1 (K = 0 only assumes the start state is winning, which has no contradiction).\n");
        return 1;
    }
    if(nFrom >= 0 && nTo < nFrom){
        printf("--n-range expects FROM then TO, with TO at least FROM\n");
        return 1;
    }

    int ran = 0;
    for(int k = kFrom; k <= kTo; ++k){
        int from = nFrom >= 0 ? nFrom : 3 * k + 12;
        int to = nFrom >= 0 ? nTo : from;
        int contradictions = 0, stuck = 0, gaveUp = 0, runs = 0;
        int firstContradiction = -1;

        for(int n = from; n <= to; ++n){
            if(n < 3 * k){
                if(!quiet && nFrom >= 0 && nFrom == nTo){
                    printf("k = %d, n = %d: skipped, the states need n of at least %d\n", k, n, 3 * k);
                }
                continue;
            }

            GraphColor graph(n);
            graph.infiniteN = true;
            graph.guessAny = guessAny;
            graph.rankKeys = rankKeys;
            graph.searchThreads = searchThreads;
            graph.timeLimitMs = timeoutSeconds * 1000;
            graph.printGuesses = false;
            graph.progressMs = (progress && !quiet) ? 1000 : 0;

            auto start = std::chrono::steady_clock::now();
            bool contradiction = graph.findContradiction(graph.inductionAssumptions(k));
            double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

            ++runs;
            ++ran;
            if(contradiction){
                ++contradictions;
                if(firstContradiction < 0){
                    firstContradiction = n;
                }
            }
            else if(graph.gaveUp){
                ++gaveUp;
            }
            else{
                ++stuck;
            }
            if(!quiet){
                printf("k = %d, n = %d: %s (guesses %ld, most guess states at once %d, %.3f s)\n", k, n,
                       contradiction ? "contradiction" : (graph.gaveUp ? "gave up" : "stuck"),
                       graph.totalGuesses, graph.deepestGuess, seconds);
                fflush(stdout);
            }
        }

        if(runs > 0 && (quiet || runs > 1 || kFrom != kTo)){
            printf("k = %d: %d contradiction%s, %d stuck, %d gave up over %d value%s of n", k, contradictions,
                   contradictions == 1 ? "" : "s", stuck, gaveUp, runs, runs == 1 ? "" : "s");
            if(contradictions > 0){
                printf(" (first at n = %d)", firstContradiction);
            }
            printf("\n");
        }
    }

    if(ran == 0){
        printf("Nothing to run: n has to be at least 3K.\n");
        return 1;
    }
    return 0;
}//EOF main
