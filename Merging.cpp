#ifndef ZECKENDORFGAMES_MERGING_H
#define ZECKENDORFGAMES_MERGING_H
#include "ZeckGame.hpp"
#include <cstdlib>
#include <deque>
#include <iostream>

static ZeckGraph* graph = nullptr;
static std::vector<std::vector<GameState*> > columns;


/**
 * Searches for a contradiction in the game graph after assuming the start state is losing.
 * A losing (purple) state has only winning children and only winning parents.
 * A winning (green) state has at least one losing child.
 * effectiveConnections of a state is its number of uncolored children.
 * losingChildren of a state is its number of children colored losing, so checking whether a
 * winning state already has a losing child takes constant time.
 */
struct Merging {
    std::vector<Loc> trail;                       //Every colored state, in the order it was colored
    std::deque<std::pair<Loc, char> > pending;    //Colorings that have been forced but not yet applied


    //Returns true if a contradiction was found, so the root is winning for the first player.
    //Returns false if the whole graph could be colored consistently with the root losing,
    //in which case that coloring is left in place.
    bool startGame(Loc root){
        undoTo(0);
        updateGraphEffectiveConnections();
        for(std::vector<GameState*>& col: columns){
            for(GameState* state: col){
                if(state->children.empty()){
                    pending.emplace_back(state->location, 'p');
                }
            }
        }
        pending.emplace_back(root, 'p');

        if(!propagate()){
            return true;
        }
        return !search();
    }


    //Returns true if the graph can be fully colored from the current coloring.
    bool search(){
        Loc guess = selectNextGuess();
        if(guess.col == -1){
            return true;
        }

        for(char color: {'p', 'g'}){
            size_t mark = trail.size();
            pending.emplace_back(guess, color);
            if(propagate() && search()){
                return true;
            }
            undoTo(mark);
        }
        return false;
    }


    //Applies forced colorings until none are left. Returns false on a contradiction.
    bool propagate(){
        while(!pending.empty()){
            Loc loc = pending.front().first;
            char color = pending.front().second;
            pending.pop_front();

            GameState* state = at(loc);
            if(state->color == color){
                continue;
            }
            if(state->color != 'u'){
                return false;
            }

            state->color = color;
            trail.push_back(loc);
            for(Loc parentLoc: state->parents){
                GameState* parent = at(parentLoc);
                parent->effectiveConnections--;
                if(color == 'p'){
                    parent->losingChildren++;
                }
            }

            if(color == 'p'){
                for(Loc childLoc: state->children){
                    pending.emplace_back(childLoc, 'g');
                }
                for(Loc parentLoc: state->parents){
                    pending.emplace_back(parentLoc, 'g');
                }
            }
            else if(!checkState(state)){
                return false;
            }

            for(Loc parentLoc: state->parents){
                if(!checkState(at(parentLoc))){
                    return false;
                }
            }
        }
        return true;
    }


    //Returns false if the state is winning but can no longer have a losing child.
    //Queues the colorings forced by the state's remaining uncolored children.
    bool checkState(GameState* state){
        if(state->color == 'p' || hasLosingChild(state)){
            return true;
        }

        if(state->effectiveConnections == 0){
            if(state->color == 'g'){
                return false;
            }
            pending.emplace_back(state->location, 'p');
        }
        else if(state->effectiveConnections == 1 && state->color == 'g'){
            pending.emplace_back(findUncoloredConnection(state), 'p');
        }
        return true;
    }


    //Reverts every coloring made after the trail had the given size.
    void undoTo(size_t mark){
        pending.clear();
        while(trail.size() > mark){
            GameState* state = at(trail.back());
            trail.pop_back();
            restoreParents(state);
            state->color = 'u';
        }
    }


    static GameState* at(Loc loc){
        return columns[loc.col][loc.row];
    }

    static Loc findUncoloredConnection(GameState* root){
        for(Loc childLoc: root->children){
            if(at(childLoc)->color == 'u'){
                return childLoc;
            }
        }
        std::cout << "Failed to find an uncolored connection.";
        exit(1);
    }

    //Picks an uncolored child of the winning state with the fewest uncolored children
    //that still needs a losing child. Falls back to any uncolored state, and returns
    //Loc{-1, -1} once every state is colored.
    static Loc selectNextGuess(){
        GameState* fewest = nullptr;
        Loc anyUncolored = Loc{-1, -1};
        for(std::vector<GameState*>& col: columns){
            for(GameState* node: col){
                if(node->color == 'u'){
                    if(anyUncolored.col == -1){
                        anyUncolored = node->location;
                    }
                }
                else if(node->color == 'g' && !hasLosingChild(node) &&
                        (fewest == nullptr || node->effectiveConnections < fewest->effectiveConnections)){
                    fewest = node;
                }
            }
        }

        if(fewest != nullptr){
            return findUncoloredConnection(fewest);
        }
        return anyUncolored;
    }

    //Undoes the changes a coloring made to the counters of the state's parents.
    //Must be called while the state still has the color it is being uncolored from.
    static void restoreParents(GameState* root){
        for(Loc parentLoc: root->parents){
            GameState* parent = at(parentLoc);
            parent->effectiveConnections++;
            if(root->color == 'p'){
                parent->losingChildren--;
            }
        }
    }

    static bool hasLosingChild(GameState* root){
        return root->losingChildren > 0;
    }

    static void initializeEffectiveConnections(GameState* root){
        int uncolored = 0, losing = 0;
        for(Loc childLoc: root->children){
            GameState* child = columns[childLoc.col][childLoc.row];
            if(child->color == 'u'){
                ++uncolored;
            }
            else if(child->color == 'p'){
                ++losing;
            }
        }
        root->effectiveConnections = uncolored;
        root->losingChildren = losing;
    }

    static void updateGraphEffectiveConnections(){
        for(std::vector<GameState*>& cols: columns){
            for(GameState* state: cols){
                initializeEffectiveConnections(state);
            }
        }
    }
};

int main(int argc, char* argv[]) {
    int size = argc > 1 ? atoi(argv[1]) : 20;
    graph = new ZeckGraph(size, 10000);
    graph->build();
    columns = graph->getColumns();
    Loc startLoc = Loc{0, 0};
    Merging thing;
    if(thing.startGame(startLoc)){
        std::cout << "Returned true";
    }
    else{
        std::cout << "Returned false";
    }
    delete graph;
    return 0;
}//EOF main

#endif //ZECKENDORFGAMES_MERGING_H