#include "structures/Structures.h"
namespace sw {
const std::vector<StructureInfo>& structureTable() {
    static const std::vector<StructureInfo> t = {
        {1, "Dynamic array", "DynArray.h", "std::vector", "Holds every catalogue row and every song vector",
         "storage/Table.h, storage/VectorDB.h"},
        {2, "Stack", "Stack.h", "std::stack", "Undo the last change to a playlist", "api/Playlists.cpp"},
        {3, "Circular queue", "CircularQueue.h", "own code", "Every change waits here for the single writer thread",
         "core/RequestQueue.h"},
        {4, "Merge sort", "Sort.h", "std::stable_sort", "Trending, search ranking, sorted lists",
         "api/Views.cpp, api/Catalogue.cpp"},
        {5, "Heap", "Heap.h", "std::priority_queue", "Listening-room queue: most votes plays next", "api/Rooms.cpp"},
        {6, "Doubly linked list", "LinkedList.h", "std::list", "Jump back in: recent songs, newest first, no repeats",
         "src/Store.cpp"},
        {7, "Tree traversal", "GenreTree.h", "own code", "Genre tree: browse a genre and everything under it",
         "api/Catalogue.cpp"},
        {8, "Binary search tree", "BST.h", "std::map (red-black tree)", "A to Z browsing by first letters",
         "api/Catalogue.cpp"},
        {9, "AVL tree", "AVLTree.h", "own code", "Finds a song's vector from its ID", "storage/TreeIndex.h"},
        {10, "Hash table", "HashTable.h", "std::unordered_map",
         "Usernames, sessions, embedding cache, likes and follows", "core/Store.h"},
        {11, "BFS", "BFS.h", "own code, std::queue", "People you may know, and how you are connected",
         "api/Social.cpp"},
        {12, "DFS", "DFS.h", "own code", "Rabbit hole: one long trail of related artists", "api/Discovery.cpp"},
        {13, "Huffman coding", "Huffman.h", "own code", "Compressed snapshots of your listening history",
         "storage/HuffmanCompression.h"},
        {14, "Bloom filter", "BloomFilter.h", "own code", "Instant 'username is free' check while signing up",
         "api/Auth.cpp"},
        {15, "Skip list", "SkipList.h", "own code", "Time machine: what was playing at any past moment",
         "src/Store.cpp, api/Library.cpp"},
        {0, "KD-tree index", "KDANN.h", "own code", "Mood search, KD-tree mode", "search/SearchEngine.h"},
        {0, "Ball tree index", "BallANN.h", "own code", "Mood search, ball tree mode", "search/SearchEngine.h"},
        {0, "Graph index", "GraphANN.h", "own code", "Mood search, graph mode", "search/SearchEngine.h"},
    };
    return t;
}
}  // namespace sw
