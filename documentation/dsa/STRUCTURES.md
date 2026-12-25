# The data structures

Code: `backend/include/structures/`. Tests: `backend/tests/test_dsa.cpp`, which compares each one with a trusted reference over thousands of random operations. What to say about each in the viva: [VIVA.md](../viva/VIVA.md).

**The rule:** where C++ has the structure, a thin wrapper uses the built-in one. Where it has none, the code is our own.

| # | Structure | File | Built on | Feature | Where it is used |
|---|---|---|---|---|---|
| 1 | Dynamic array | DynArray.h | `std::vector` | every row and every song vector | storage/Table.h, storage/VectorDB.h |
| 2 | Stack | Stack.h | `std::stack` | undo playlist changes | api/Playlists.cpp, Store.cpp, DFS.h |
| 3 | Circular queue | CircularQueue.h | **own** | all changes wait here for one worker | core/RequestQueue.h |
| 4 | Merge sort | Sort.h | `std::stable_sort` | trending, ranking, sorted lists | api/Views.cpp and most API files |
| 5 | Heap | Heap.h | `std::priority_queue` | votes choose the next song | api/Rooms.cpp, Huffman.h, TopK.h |
| 6 | Doubly linked list | LinkedList.h | `std::list` | Jump back in | Store.cpp |
| 7 | Tree traversal | GenreTree.h | **own** | genre tree | api/Catalogue.cpp |
| 8 | BST | BST.h | `std::map` (red-black) | A to Z | api/Catalogue.cpp |
| 9 | AVL tree | AVLTree.h | **own** | vector id to array slot | storage/TreeIndex.h |
| 10 | Hash table | HashTable.h | `std::unordered_map` | usernames, sessions, cache, likes | core/Store.h and most API files |
| 11 | BFS | BFS.h | **own** | people you may know, how we're connected | api/Social.cpp |
| 12 | DFS | DFS.h | **own** | artist rabbit hole | api/Discovery.cpp |
| 13 | Huffman | Huffman.h | **own** | history snapshots | storage/HuffmanCompression.h |
| 14 | Bloom filter | BloomFilter.h | **own** | username check | api/Auth.cpp |
| 15 | Skip list | SkipList.h | **own** | time machine | Store.cpp, api/Library.cpp |
| + | KD-tree, ball tree, graph | KDANN.h, BallANN.h, GraphANN.h | **own** | mood search modes | search/SearchEngine.h |

## Index results

Measured with `./build/soundwave_cli benchmark 20000`: 200 searches, top 10, 20,000 vectors. 40 are real songs; the rest are made-up variations of them. Your times will differ, the shape should not.

| Method | Average time | Songs checked | Right answers | Build |
|---|---|---|---|---|
| Exact | 0.324 ms | 20,000 | 100% | none |
| KD-tree | 0.477 ms | 13,399 | 100% | 15 ms |
| Ball tree | 0.245 ms | 3,506 | 100% | 66 ms |
| Graph | 0.096 ms | 719 | 99.1% | 1,354 ms |

The KD-tree is slower than checking everything here, and that is a real finding: with 24 dimensions it can rule out only a third of the songs, and jumping around costs more than that saves. With our 40 real songs exact search is the right choice, so it is the default.
