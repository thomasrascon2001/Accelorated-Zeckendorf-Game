#ifndef RETROGRADE_HPP
#define RETROGRADE_HPP

#include "ZeckGame.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>


//Works out who wins from every state by starting at the end of the game and working back, so
//nothing is assumed or guessed. A state with no moves is losing for the player to move, and any
//other state is winning exactly when some move leads to a losing state.
//
//The order is what makes one pass enough. Moves only go to the same column or a later one, and
//inside a column a move always goes to a lower row. So going from the last column to the first,
//and from the first row to the last inside a column, every state is colored after all of its
//children. If that ever stops being true, this throws instead of giving a wrong answer.
//
//Returns winning[col][row], true when the player to move from that state wins.
inline std::vector<std::vector<char>> solveBackwards(const std::vector<std::vector<GameState*>>& columns) {
    const char UNKNOWN = -1;
    std::vector<std::vector<char>> winning;
    for(const auto& col : columns){
        winning.push_back(std::vector<char>(col.size(), UNKNOWN));
    }

    for(int col = (int)columns.size() - 1; col >= 0; --col){
        for(int row = 0; row < (int)columns[col].size(); ++row){
            bool wins = false;
            for(Loc child : columns[col][row]->children){
                char childWins = winning[child.col][child.row];
                if(childWins == UNKNOWN){
                    throw std::runtime_error("solveBackwards: a state was reached before one of its children");
                }
                if(!childWins){
                    wins = true;
                    break;
                }
            }
            winning[col][row] = wins;
        }
    }
    return winning;
}//EOF solveBackwards


//The same backwards coloring without the graph, using Tony Newton's row compression and reverse
//marking (December 2026). It only says which states are losing, which is all the coloring is.
//
//Fix everything from the threes up: u = (a2, a3, ...), with bin 2 holding F3 = 3. The mass that is
//left, N_u = n - sum a_i F_i, has to sit in ones and twos, so the only choice left is the number
//of twos b, from 0 to N_u / 2. Those states are one row. A C1 batch takes a state to any larger b
//in its row, so a row holds at most one losing state: if b is losing, every smaller b wins by C1
//and every larger b is one of its children. Every other move raises a bin from the threes up, so
//it goes to a row with a larger u (comparing the highest bin that differs). Going through the
//rows from the largest u down, every row is solved after every row its states can move to.
//
//Row recurrence: let B(u) be the b in row u with a non-C1 move to a losing state. If every b is in
//B(u) the row has no losing state. Otherwise the largest b not in B(u) is losing, because it has
//no move to a losing state (the larger b are all winning), and then all the smaller b win.
//
//Reverse marking finds B(u) without trying the moves of every state. When a row's losing state
//is found, the states that reach it by one non-C1 batch (undoing m copies of a split or a combine
//for every m that keeps the bins non-negative) are in rows not yet solved, so their b is set in a
//bit mask for that row. When a row comes up, its mask is the B(u) above, and it is freed.
//
//A row is named by its key, the mixed-radix number of (a2, a3, ...) with bin i having n / F_i + 1
//digits, so a larger u in the order above is a larger key. The start row is key 0, and its losing
//b is the one winning first move (a C1 batch of that size), or 0 when the start state is losing.
//That row always has a losing state, because b = 0 (all ones) has no non-C1 move.
class RowSolver {
    public:
        static const int MASK_WORDS = 8;
        static const int MASK_BITS = MASK_WORDS * 64;
        static const int MAX_N = 2 * MASK_BITS - 1;   //b goes up to n / 2, and the masks hold MASK_BITS values of b
        //All of these are filled in by solve().
        long rows = 0;          //Rows solved, which is the number of distinct u
        long losingRows = 0;    //Rows that have a losing state
        long long states = 0;   //States in those rows, which is every state of the game, none of them visited
        long markings = 0;      //Predecessors marked, with repeats
        int startLoser = -1;    //b of the losing state in the start row: the winning first C1 batch, 0 when Player 2 wins
        //Only kept when solve(true) is called: the losing b of every row by key, -1 when the row has none.
        std::unordered_map<uint64_t, int> losers;

        explicit RowSolver(int n) : n(n) {
            if(n < 1){
                throw std::invalid_argument("RowSolver: n has to be at least 1");
            }
            if(n > MAX_N){
                throw std::invalid_argument("RowSolver: n is too large for the row masks");
            }
            fib = {1, 2};
            while(fib.back() + fib[fib.size() - 2] <= n){
                fib.push_back(fib.back() + fib[fib.size() - 2]);
            }
            bins = (int)fib.size();
            a.assign(bins, 0);
            stride.assign(bins, 0);
            uint64_t s = 1;
            for(int i = 2; i < bins; ++i){
                stride[i] = s;
                uint64_t digits = (uint64_t)(n / fib[i]) + 1;
                if(s > UINT64_MAX / digits){
                    throw std::invalid_argument("RowSolver: n is too large for 64-bit row keys");
                }
                s *= digits;
            }
        }//EOF constructor


        void solve(bool keepRows = false) {
            keep = keepRows;
            rows = losingRows = markings = 0;
            states = 0;
            startLoser = -1;
            losers.clear();
            blocked.clear();
            enumerateRows(bins - 1, n, 0);
            if(!blocked.empty()){
                throw std::runtime_error("RowSolver: a marked row was never solved");
            }
        }//EOF solve


        //The key of the row a state is in, for looking it up in losers.
        uint64_t key(const std::vector<Bin>& stateBins) const {
            uint64_t k = 0;
            for(int i = 2; i < (int)stateBins.size() && i < bins; ++i){
                k += (uint64_t)stateBins[i] * stride[i];
            }
            return k;
        }//EOF key


        //The b (number of twos) of a state.
        static int twos(const std::vector<Bin>& stateBins) {
            return stateBins.size() > 1 ? stateBins[1] : 0;
        }//EOF twos


        //The number of states of the n game without solving it: the ways to write n as a sum of
        //Fibonacci numbers, since every one of them is reached from the start state (Tests.cpp
        //checks that against the graph). This works for any n, also above MAX_N, and is exact
        //until it overflows 128 bits, which is far beyond any n of interest.
        static unsigned __int128 countStates(int n) {
            std::vector<unsigned __int128> ways(n + 1, 0);
            ways[0] = 1;
            for(long f = 1, next = 2; f <= n; ){
                for(int v = (int)f; v <= n; ++v){
                    ways[v] += ways[v - f];
                }
                long after = f + next;
                f = next;
                next = after;
            }
            return ways[n];
        }//EOF countStates


        //Decimal text of a 128-bit count, for printing.
        static std::string toString(unsigned __int128 value) {
            if(value == 0){
                return "0";
            }
            std::string digits;
            while(value > 0){
                digits.insert(digits.begin(), (char)('0' + (int)(value % 10)));
                value /= 10;
            }
            return digits;
        }//EOF toString

    private:
        struct Mask {
            uint64_t words[MASK_WORDS] = {};
            void set(int b) { words[b / 64] |= 1ULL << (b % 64); }
            bool test(int b) const { return (words[b / 64] >> (b % 64)) & 1; }
        };

        int n;
        int bins;                   //Number of Fibonacci numbers up to n (at least 2)
        bool keep = false;
        std::vector<int> fib;       //1, 2, 3, 5, ...
        std::vector<int> a;         //The bins of the row being enumerated; a[0] and a[1] are set per state
        std::vector<uint64_t> stride;
        std::unordered_map<uint64_t, Mask> blocked;


        //Visits every row in decreasing order of u, highest bin first, and solves each one.
        void enumerateRows(int i, int rem, uint64_t rowKey) {
            if(i < 2){
                solveRow(rowKey, rem);
                return;
            }
            for(int c = rem / fib[i]; c >= 0; --c){
                a[i] = c;
                enumerateRows(i - 1, rem - c * fib[i], rowKey + (uint64_t)c * stride[i]);
            }
        }//EOF enumerateRows


        void solveRow(uint64_t rowKey, int rem) {
            ++rows;
            states += rem / 2 + 1;
            int b = rem / 2;
            auto found = blocked.find(rowKey);
            if(found != blocked.end()){
                while(b >= 0 && found->second.test(b)){
                    --b;
                }
                blocked.erase(found);
            }
            if(rowKey == 0){
                startLoser = b;
            }
            if(keep){
                losers[rowKey] = b;
            }
            if(b < 0){
                return;
            }
            ++losingRows;

            //Mark every state with a non-C1 batch into the losing state (rem - 2b ones, b twos, a[2..]).
            a[0] = rem - 2 * b;
            a[1] = b;
            for(int i = 1; i < bins - 1; ++i){
                //Undo m combines at bin i: bins i and i-1 gain m, bin i+1 loses m
                for(int m = 1; m <= a[i + 1]; ++m){
                    mark(rowKey, b, i, m, false);
                }
                //Undo m splits at bin i: bin i gains 2m, bins i+1 and the lower one lose m
                int lower = i == 1 ? 0 : i - 2;
                int cap = a[i + 1] < a[lower] ? a[i + 1] : a[lower];
                for(int m = 1; m <= cap; ++m){
                    mark(rowKey, b, i, m, true);
                }
            }
        }//EOF solveRow


        //Marks the state that reaches (b, rowKey) by m copies of the split or combine at bin i.
        void mark(uint64_t rowKey, int b, int i, int m, bool split) {
            uint64_t k = rowKey;
            int bb = b;
            if(!split){
                k += (uint64_t)m * (st(i) + st(i - 1) - st(i + 1));
                if(i == 1 || i == 2){
                    bb += m;
                }
            }
            else{
                k += (uint64_t)m * (2 * st(i) - st(i + 1) - (i == 1 ? 0 : st(i - 2)));
                if(i == 1){
                    bb += 2 * m;
                }
                else if(i == 3){
                    bb -= m;
                }
            }
            if(k >= rowKey || bb < 0 || bb > n / 2){
                throw std::runtime_error("RowSolver: a predecessor was not in an earlier row");
            }
            blocked[k].set(bb);
            ++markings;
        }//EOF mark


        //Stride of bin i, zero for the ones and twos because they are not part of the key.
        uint64_t st(int i) const {
            return i >= 2 ? stride[i] : 0;
        }//EOF st
};//EOF RowSolver

#endif /* RETROGRADE_HPP */
