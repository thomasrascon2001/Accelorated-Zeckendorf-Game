#ifndef RETROGRADE_HPP
#define RETROGRADE_HPP

#include "ZeckGame.hpp"
#include <stdexcept>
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

#endif /* RETROGRADE_HPP */
