#include "ZeckGame.hpp"
#include <iostream>

using namespace std;

/**
 * Split move: k copies of the split move on bin i (i >= 1), which turns 2k copies of F(i+1)
 * into k copies of F(i+2) and k copies of F(i-1). For i == 1 (F2) the lower term is F1 instead.
 * Bin 0 holds F1, bin 1 holds F2, and so on.
 * param: bins The bins of the state the move is made from.
 * param: i The index of the bin that is split.
 * param: k The number of times the move is made (m in the paper).
 * return: The bins of the resulting state.
 */
vector<Bin> split(vector<Bin> bins, int i, int k) {
    bins[i] -= 2*k;
    bins[i+1] += k;
    if(i==1){
        bins[0] += k;
    }
    else{
        bins[i-2] += k;
    }
    return bins;
}//EOF split


/**
 * Combine move: k copies of the combine move at bin i. For i >= 1 this turns k copies each of
 * the Fibonacci numbers in bins i-1 and i into k copies of the one in bin i+1. For i == 0 it
 * turns 2k copies of F1 into k copies of F2.
 * param: bins The bins of the state the move is made from.
 * param: i The index of the larger bin being combined.
 * param: k The number of times the move is made (m in the paper).
 * return: The bins of the resulting state.
 */
vector<Bin> combine(vector<Bin> bins, int i, int k) {
    if(i==0){
        bins[0] -= 2*k;
    }
    else{
        bins[i] -= k;
        bins[i-1] -= k;
    }
    bins[i+1] += k;
    return bins;
}//EOF combine


//Number of Fibonacci terms in a state. The column of a state is the starting size minus this.
int numTokens(vector<Bin> bins) {
    int sum = 0;
    for(auto num : bins){
        sum += num;
    }
    return sum;
}//EOF nonTokens


ZeckGraph::ZeckGraph(int size, int stop, bool borrow) : size(size), stop(stop), borrow(borrow) {} //EOF constructor


vector<vector<GameState*>>& ZeckGraph::getColumns() {
    return columns;
}


void ZeckGraph::createConnection(GameState* parent, const vector<Bin> childBins) {
    auto iter = gameMap.find(childBins);
    GameState* child;
    if(iter == gameMap.end()){
        int colIdx = size-numTokens(childBins);
        if(colIdx == columns.size()){
            columns.push_back(vector<GameState*>());
        }
        int rowIdx = columns[colIdx].size();
        child = new GameState(childBins, colIdx, rowIdx);
        columns[colIdx].push_back(child);
        gameMap.insert({childBins, child});
        stateQue.push(child);
    }
    else{
        child = iter->second;
    }
    parent->children.push_back(child->location);
    child->parents.push_back(parent->location);
}//EOF createConnection


//The smallest number of repeats to try for a move type. When roof is 1 only single moves are
//made. Larger roofs start at 2, because the single moves were already added by that point.
int getK(int roof) {
    if(roof == 1){
        return 1;
    }
    return 2;
}


void ZeckGraph::makeMoves(GameState* parent, int roof) {
    //Split largest to smallest
    for(int i = parent->bins.size() - 2; i > 0; --i){
        int k = getK(roof);
        while(k <= roof && parent->bins[i] >= 2*k){
            const vector<Bin> childBins = split(parent->bins, i, k);
            createConnection(parent, childBins);
            ++k;
        }
    }

    //Combine largest to smallest. C2 (i == 1) uses a one for each copy, which a borrowing graph does not need.
    for(int i = parent->bins.size() - 2; i > 0; --i){
        int k = getK(roof);
        while(k <= roof && parent->bins[i] >= k && ((i == 1 && borrow) || parent->bins[i-1] >= k)) {
            const vector<Bin> childBins = combine(parent->bins, i, k);
            createConnection(parent, childBins);
            ++k;
        }
    }

    //Combine 1's
    int k = getK(roof);
    while(k <= roof && parent->bins[0] >= 2*k && k <= stop){
        const vector<Bin> childBins = combine(parent->bins, 0, k);
        createConnection(parent, childBins);
        ++k;
    }
}//EOF makeMoves


bool ZeckGraph::build() {
    //Pass 1 reaches every state using single moves. Pass 2 adds the accelerated moves, which
    //only connect states that pass 1 already found, so gameMap does not change during pass 2.
    GameState* start = new GameState(size, borrow ? size + size / 2 : size);
    gameMap.insert({start->bins, start});
    columns.push_back({start});
    stateQue.push(start);

    while(!stateQue.empty()){
        GameState* curr = stateQue.front();
        stateQue.pop();
        makeMoves(curr, 1);
    }

    for(const auto& p : gameMap){
        GameState* curr = p.second;
        makeMoves(curr, 10000);
    }

    return 1;
}//EOF build


ZeckGraph::~ZeckGraph(){
    for(const auto& pair : gameMap){
        delete pair.second;
    }
}//EOF destructor