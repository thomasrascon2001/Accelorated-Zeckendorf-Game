#ifndef COMMAND_LINE_HPP
#define COMMAND_LINE_HPP

#include "GraphColor.hpp"
#include <string>
#include <vector>

//Parts of the command line that more than one program has.

//Turns a string such as +b+a into rank keys (see GraphColor::rankKeys). Returns false if it is not one.
inline bool parseRank(const char* text, std::vector<int>& keys) {
    std::string spec = text;
    if(spec.empty() || spec.size() % 2 != 0 || spec.size() / 2 > MAX_RANK_KEYS){
        return false;
    }
    for(size_t i = 0; i < spec.size(); i += 2){
        int key = spec[i + 1] - 'a' + 1;
        if((spec[i] != '+' && spec[i] != '-') || key < 1 || key > 3){
            return false;
        }
        keys.push_back(spec[i] == '-' ? -key : key);
    }
    return true;
}//EOF parseRank

#endif /* COMMAND_LINE_HPP */
