#include "ZeckGame.hpp"
#include "GraphColor.hpp"
#include <cstdio>
#include <iostream>

using namespace std;
             
static int curr_row = 0;
static int curr_col = 0;
static ZeckGraph* graph = nullptr;
static vector<vector<GameState*>> columns; 
static GraphColor* solver = nullptr;


struct EventVector {
    GraphColorEvent* data;
    size_t size;
};//EOF EventVector struct


//The extern "C" functions below are the interface GraphColoring.py loads from clibrary.so.
//Locations are (column, row) positions in the graph; a state's column is its token count
//subtracted from the starting size.

//Builds the graph for the given number of starting tokens. The second argument says whether the graph
//borrows ones: 0 builds the ordinary graph, and anything else lets every move other than C1 be made
//without having the ones, so the number of ones can go negative (see ZeckGraph). A graph that borrows
//only makes sense with infinite n, so a solve on it always uses infinite n.
extern "C" void build(int size, int borrow) {
    graph = new ZeckGraph(size, 10000, borrow != 0);
    graph->build();
    columns = graph->getColumns();
}//EOF build


//Locations of the states with a move leading to the given state.
extern "C" LocVector getParents(int col, int row) {
    if(col < 0 || row < 0 || col >= columns.size() || row >= columns[col].size()){
        printf("Did not find location.");
        exit(1);
    }
    GameState* state = columns[col][row];
    return LocVector{state->parents.data(), state->parents.size()};
}//EOF getParents


//Locations of the states the given state has a move to.
extern "C" LocVector getChildren(int col, int row) {
    if(col < 0 || row < 0 || col >= columns.size() || row >= columns[col].size()){
        printf("Did not find location.");
        exit(1);
    }
    GameState* state = columns[col][row];
    return LocVector{state->children.data(), state->children.size()};
}//EOF getChildren


extern "C" int columnHeight(int colIdx) {
    return columns[colIdx].size();
}//EOF columnHeight


//Iterates through every state, column by column. moreStates says whether getState can be
//called again, and getState returns the next state and advances the iterator.
extern "C" bool moreStates() {
    return curr_col < columns.size();
}//EOF moreStates


extern "C" State getState() {

    GameState* curr = columns[curr_col][curr_row];
    curr_row += 1;
    if(curr_row == columns[curr_col].size()){
        curr_col += 1;
        curr_row = 0;
    }
    return State{curr->bins.data(), curr->bins.size(), curr->location};
}//EOF getState


//Solves the graph built by build(), assuming the given state is losing and looking for a
//contradiction like Automation.cpp does. Every step is recorded so that the GUI can replay
//it slowly. Nothing is recorded if the location does not exist. If seedTerminals is not 0,
//states with no moves start out as losing. If infiniteN is not 0, n is treated as an infinite
//pool of ones (see GraphColor.hpp), and seedTerminals has no effect. If exhaustive is not 0 (with
//infinite n) the search also guesses states that no winning state is waiting on, so that the whole
//graph is searched instead of ending stuck once there is nothing targeted left to guess.
extern "C" void autoSolve(int col, int row, int seedTerminals, int infiniteN, int exhaustive) {
    delete solver;
    solver = nullptr;
    if(col < 0 || row < 0 || col >= columns.size() || row >= columns[col].size()){
        return;
    }

    solver = new GraphColor(columns);
    solver->printGuesses = false;
    solver->recordEvents = true;
    solver->seedTerminalStates = seedTerminals != 0;
    solver->infiniteN = infiniteN != 0;
    solver->guessAny = exhaustive != 0;
    //Some start states need so many guesses that the solve would freeze the GUI, so give up
    solver->timeLimitMs = 3000;
    solver->eventLimit = 1000000;
    solver->findContradiction(col, row);
}//EOF autoSolve


//Changes whenever the functions or the recorded steps change, so that GraphColoring.py can tell
//that it is using an out of date clibrary.so.
extern "C" int autoVersion() {
    return 4;
}//EOF autoVersion


//The steps recorded by the latest autoSolve, valid until the next autoSolve.
extern "C" EventVector autoEvents() {
    if(solver == nullptr){
        return EventVector{nullptr, 0};
    }
    return EventVector{solver->events.data(), solver->events.size()};
}//EOF autoEvents


extern "C" void deallocate() {
    delete solver;
    solver = nullptr;
    delete graph;
}//EOF deallocate
