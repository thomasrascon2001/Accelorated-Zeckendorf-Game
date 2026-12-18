#ifndef ZECK_GRAPH_HPP
#define ZECK_GRAPH_HPP

#include <unordered_map>
#include <functional>
#include <queue>

struct Loc {
    int col;
    int row;
};//EOF Loc struct


struct LocVector {
    Loc* data;
    size_t size;
};//EOF LocVector struct


//The number of copies of one Fibonacci number in a state. It has to hold n, the number of ones
//at the start. A char holds at most 127, which made every n from 128 on collapse into one state.
typedef short Bin;


struct State {
    const Bin* bins;
    size_t size;
    Loc location;
};//EOF State struct


struct VectorHash {
    template <typename T>
    size_t operator()(const std::vector<T>& vec) const {
        size_t hashValue = 0;
        for (const T& element : vec) {
            hashValue = hashValue * 31 + std::hash<T>()(element);
        }
        return hashValue;
    }
};//EOF VectorHash struct


struct GameState {
    const std::vector<Bin> bins;
    const Loc location;
    char color = 'u';      //g - winning, p - losing, u - undetermined
    std::vector<Loc> children;  //Location of the child in THE columns vector
    std::vector<Loc> parents;   //Location of the parent in THE columns vector
    int effectiveConnections = 0;  //Number of undetermined children
    int losingChildren = 0;        //Number of children colored losing


    /**
     * Constructor for the start state.
     * param: size The game size.
     * param: sizeForBins The size that decides how many bins a state has. It is larger than size
     *        when moves are allowed to borrow ones, because then a state can hold bigger Fibonacci numbers.
     */
    GameState(int size, int sizeForBins) : bins(createBins(size, sizeForBins)), location(Loc{0,0}){} //EOF constructor
    GameState(int size) : GameState(size, size) {} //EOF constructor


    /**
     * Override constructor for the non-start states.
     * param: bins The bins of the state to be constructed.
     */
    GameState(const std::vector<Bin>& bins, int col, int row) :
        bins(bins), location(Loc{col,row}) {} //EOF override-constructor

    private:
        //Helper for start state constructor
        std::vector<Bin> createBins(int size, int sizeForBins) {
            std::vector<Bin> tempArray(numBins(sizeForBins), 0);
            tempArray[0] = size;
            return tempArray;
        }//EOF creatBins


        //Helper for start state constructor: the number of Fibonacci numbers (1, 2, 3, 5, ...)
        //that are at most size. A fixed list of them used to stop at 89, so larger sizes read
        //past the end of it.
        int numBins(int size) {
            int count = 0;
            long current = 1, next = 2;
            while (current <= size) {
                ++count;
                long after = current + next;
                current = next;
                next = after;
            }
            return count;
        }//EOF numBins
};//EOF GameState struct


typedef std::unordered_map<const std::vector<Bin>, GameState*, VectorHash> GameMap;
typedef std::unordered_map<std::vector<int>, GameState*, VectorHash> LocationMap;
class ZeckGraph {
    private:
        GameMap gameMap;
        std::vector<std::vector<GameState*>> columns;
        std::queue<GameState*> stateQue;
        int size;
        int stop;
        bool borrow;

    public:
        /**
         * GameGraph constructor
         * param: size The number of starting tokens n.
         * param: stop The largest number of copies of one move.
         * param: borrow Whether the moves that do not turn ones into twos (everything except C1) may
         *        be made without having the ones, so that the number of ones can go negative. This is
         *        the game with an infinite pool of ones, cut off where C1 runs out of ones, which is at
         *        most n / 2 twos. A state then still has all its moves other than C1, however few ones
         *        it has, and the number of ones never falls below -(n / 2), so the graph is the
         *        n graph plus the states reached by borrowing, with a non-ones value of up to
         *        n + n / 2.
         */
        ZeckGraph(int size, int stop, bool borrow = false);

        /**
         * GameGraph destructor
         */
        ~ZeckGraph();


        /**
         * Connectes given game state to the game state passed as array.
         * param: parent The game state we are moving from.
         * param: childBins The bins of the child we are moving to.
         */
        void createConnection(GameState* parent, const std::vector<Bin> childBins);


        /**
         * Finds the moves that can be made fromt the given state.
         * param: parent The game state we are moving from.
         * param: roof The max number of moves of a type to be made.
         */
        void makeMoves(GameState* parent, int roof);

        /**
         * GameGraph constructor
         * param: n Number of starting tokens in the Zeckendorf Game.
         * param: cols how much columns to generate, -1 if you want all.
         * return: Wheather or not it built successfully
         */
        bool build();

        /**
         * Returns reference to the columns vector, which is the graph structure.
         * return: reference to ZeckGraph's 'Columns' attribute.
         */
        std::vector<std::vector<GameState*>>& getColumns();
};

#endif /* ZECK_GRAPH_HPP */