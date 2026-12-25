#include "dsa/Contracts.h"
namespace sw {
#ifdef SW_HAS_DYNARRAY
#define P1 true
#else
#define P1 false
#endif
#ifdef SW_HAS_STACK
#define P2 true
#else
#define P2 false
#endif
#ifdef SW_HAS_CIRCULARQUEUE
#define P3 true
#else
#define P3 false
#endif
#ifdef SW_HAS_SORT
#define P4 true
#else
#define P4 false
#endif
#ifdef SW_HAS_HEAP
#define P5 true
#else
#define P5 false
#endif
#ifdef SW_HAS_LINKEDLIST
#define P6 true
#else
#define P6 false
#endif
#ifdef SW_HAS_GENRETREE
#define P7 true
#else
#define P7 false
#endif
#ifdef SW_HAS_BST
#define P8 true
#else
#define P8 false
#endif
#ifdef SW_HAS_AVLTREE
#define P9 true
#else
#define P9 false
#endif
#ifdef SW_HAS_HASHTABLE
#define P10 true
#else
#define P10 false
#endif
#ifdef SW_HAS_BFS
#define P11 true
#else
#define P11 false
#endif
#ifdef SW_HAS_DFS
#define P12 true
#else
#define P12 false
#endif
#ifdef SW_HAS_HUFFMAN
#define P13 true
#else
#define P13 false
#endif
#ifdef SW_HAS_BLOOMFILTER
#define P14 true
#else
#define P14 false
#endif
#ifdef SW_HAS_SKIPLIST
#define P15 true
#else
#define P15 false
#endif
#ifdef SW_HAS_KDANN
#define P16 true
#else
#define P16 false
#endif
#ifdef SW_HAS_BALLANN
#define P17 true
#else
#define P17 false
#endif
#ifdef SW_HAS_GRAPHANN
#define P18 true
#else
#define P18 false
#endif
const std::vector<DsaInfo>& dsaTable() {
    static const std::vector<DsaInfo> t = {
        {1, "Dynamic array", "DynArray.h", "Holds every catalogue row and every song vector",
         "storage/Table.h, storage/VectorDB.h", P1, true},
        {2, "Stack", "Stack.h", "Undo the last change to a playlist", "api/Playlists.cpp", P2, false},
        {3, "Circular queue", "CircularQueue.h", "Every change waits here for the single writer thread",
         "core/RequestQueue.h", P3, true},
        {4, "Merge or quick sort", "Sort.h", "Trending, search ranking, sorted playlists",
         "search/Ranker.h, api/Catalogue.cpp", P4, true},
        {5, "Heap", "Heap.h", "Listening-room queue: most votes plays next", "api/Rooms.cpp", P5, false},
        {6, "Linked list", "LinkedList.h", "Jump back in: recent songs, newest first, no repeats", "api/Library.cpp",
         P6, false},
        {7, "Tree traversal", "GenreTree.h", "Genre tree: browse a genre and everything under it", "api/Catalogue.cpp",
         P7, false},
        {8, "Binary search tree", "BST.h", "A to Z browsing of songs and artists by first letters", "api/Catalogue.cpp",
         P8, false},
        {9, "AVL tree", "AVLTree.h", "Finds a song's vector from its ID", "storage/TreeIndex.h", P9, true},
        {10, "Hash table", "HashTable.h", "Usernames, sessions, embedding cache, likes and follows",
         "core/Store.h, embedding/EmbeddingCache.h", P10, true},
        {11, "BFS", "BFS.h", "People you may know, and how you are connected", "api/Social.cpp", P11, false},
        {12, "DFS", "DFS.h", "Rabbit hole: one long trail of related artists", "api/Discovery.cpp", P12, false},
        {13, "Huffman coding", "Huffman.h", "Compressed snapshots of your listening history",
         "storage/HuffmanCompression.h", P13, false},
        {14, "Bloom filter", "BloomFilter.h", "Instant 'username is free' check while signing up", "api/Auth.cpp", P14,
         true},
        {15, "Skip list", "SkipList.h", "Time machine: what was playing at any past moment", "api/Library.cpp", P15,
         false},
        {0, "KD-tree index", "KDANN.h", "Search mode 'kd' (falls back to exact)", "search/SearchEngine.h", P16, false},
        {0, "Ball tree index", "BallANN.h", "Search mode 'ball' (falls back to exact)", "search/SearchEngine.h", P17,
         false},
        {0, "Graph index", "GraphANN.h", "Search mode 'graph' (falls back to exact)", "search/SearchEngine.h", P18,
         false},
    };
    return t;
}
}  // namespace sw
