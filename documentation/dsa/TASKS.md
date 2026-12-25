# Your data structures: what to write

The course rule is that AI must not generate your data structures. So none of these 15 is in the repo, and neither are the three vector indexes. This file gives you the exact interface, where it plugs in, and how it is tested. **You write the code.**

## How it works

1. Create `backend/include/student/<Name>.h`, with everything inside `namespace sw { }`.
2. Rebuild. CMake notices the file and switches the feature on:
   ```
   cd backend
   cmake -S . -B build && cmake --build build -j2 && ./build/test_dsa
   ```
3. `test_dsa` runs that structure's tests. When they pass, run `python3 tests/api_test.py build`.
4. The Admin page (Data structures) shows it as written by the team.
5. Commit it yourself, one structure per commit. The TA reads the history.

Until then the app uses one of two honest placeholders:

- **Stand-in** (6 structures the server can't start without): a slow scan over a `std::vector`, in `include/dsa/StandIns.h`. It earns nothing and disappears when your file exists.
- **Locked** (the other 9): the feature says which file it needs.

Before you submit, build with `cmake -S . -B build -DSW_STRICT=ON`. It refuses to build if anything is missing.

**Allowed inside your code:** `std::string`, raw arrays, and `std::vector` as a plain growable array. **Not allowed:** `std::stack`, `queue`, `priority_queue`, `list`, `map`, `set`, `unordered_map`, `std::sort`. Don't copy `tests/doubles`: those are wrappers over exactly these.

## Suggested order

| Week | Write | Why then |
|---|---|---|
| 1 | DynArray, CircularQueue, HashTable, Sort | the server runs on them, so everything gets faster |
| 2 | Stack, LinkedList, Heap, BST, AVLTree, GenreTree | each unlocks something you can see |
| 3 | BFS, DFS, Huffman, BloomFilter, SkipList | taught last |
| Extra | KDANN, BallANN, GraphANN | not on the checklist, but on your architecture diagram |

## The interfaces

"Copyable" means copying makes an independent deep copy, and destroying frees everything. The tests check for leaks and shared memory.

### 1. DynArray.h (stand-in now)
```cpp
template <class T> class DynArray {
    DynArray();  // copyable and movable; T may be move-only
    void push_back(const T& v);  void push_back(T&& v);  void pop_back();
    T& operator[](size_t i);     const T& operator[](size_t i) const;
    T* begin();  T* end();       const T* begin() const;  const T* end() const;
    size_t size() const;  bool empty() const;  void reserve(size_t n);  void clear();
};
```
**Used in** `storage/Table.h` (every row of every file) and `storage/VectorDB.h`. **Watch for:** one contiguous block; double the capacity; `a.push_back(a[0])` while growing; destroying elements that are popped.

### 2. Stack.h (locked: undo)
```cpp
template <class T> class Stack { void push(const T&); T pop(); const T& top() const; bool empty() const; size_t size() const; };
```
**Used in** `api/Playlists.cpp`, one stack per playlist, refilled from the event log at start-up.

### 3. CircularQueue.h (stand-in now)
```cpp
template <class T> class CircularQueue {
    explicit CircularQueue(size_t capacity);
    bool enqueue(T v);      // false when full, and nothing is overwritten
    bool dequeue(T& out);   // false when empty
    size_t size() const;  size_t capacity() const;  bool empty() const;  bool full() const;
};
```
**Used in** `core/RequestQueue.h`, which does the locking, so yours doesn't need to. **Watch for:** the wrap-around; telling full from empty; clearing a slot when it leaves (a slot that still holds a `shared_ptr` keeps it alive).

### 4. Sort.h (stand-in now)
```cpp
template <class T, class Less> void sortArray(std::vector<T>& a, Less less);
```
**Used in** trending, search ranking, playlists, stats. **Watch for:** already-sorted input and all-equal input. Both break a quicksort that uses the first element as pivot, and both are tested with 20,000 items.

### 5. Heap.h (locked: voting in listening rooms)
```cpp
template <class T, class Before> class Heap {   // before(a, b) is true when a must come out first
    explicit Heap(Before before);
    void push(const T&); T pop(); const T& top() const; bool empty() const; size_t size() const;
};
```
**Used in** `api/Rooms.cpp`: most votes first, then earliest added.

### 6. LinkedList.h (locked: Jump back in)
```cpp
template <class T> class LinkedList {           // doubly linked
    struct Node { T value; /* your links */ };
    Node* pushFront(const T&); void moveToFront(Node*); void erase(Node*); T popBack();
    template <class F> void forEach(F f) const; // front to back
    size_t size() const; bool empty() const;    // no copying needed
};
```
**Used in** `Store::indexPlay`. A hash table remembers each song's `Node*`, so replaying a song moves it to the front in O(1). **Watch for:** moving the node that is already first; removing the last one.

### 7. GenreTree.h (locked: the genre tree)
```cpp
class GenreTree {
    bool add(uint32_t parentId, uint32_t id, const std::string& name); // parent 0 = this is the root; false if the parent is unknown or the id exists
    template <class F> void preorder(uint32_t fromId, F visit) const;  // visit(id, name, depth); children in the order added; depth 0 at fromId
    size_t size() const;
};
```
**Used in** `api/Catalogue.cpp`. Browsing "Guitars" plays everything beneath it.

### 8. BST.h (locked: A to Z)
```cpp
template <class K, class V> class BST {
    bool insert(const K&, const V&);            // true if new; an existing key gets the new value
    const V* find(const K&) const; bool erase(const K&); size_t size() const; int height() const;
    template <class F> void range(const K& lo, const K& hi, F visit) const; // in order, lo <= key <= hi; stop when visit(key, value) returns false
};
```
**Used in** `/browse`. **Watch for:** deleting a node with two children; skipping subtrees outside the range instead of walking everything.

### 9. AVLTree.h (stand-in now)
```cpp
template <class K, class V> class AVLTree {     // copyable
    bool insert(const K&, const V&); const V* find(const K&) const; bool erase(const K&);
    size_t size() const; int height() const; template <class F> void inorder(F visit) const; // visit(key, value)
};
```
**Used in** `storage/TreeIndex.h`, vector id to array slot. **Watch for:** all four rotations, on erase as well as insert. The test inserts 0 to 4095 in order and expects height 18 or less.

### 10. HashTable.h (stand-in now)
```cpp
template <class K, class V> class HashTable {   // copyable; K is std::string, uint32_t or uint64_t, so write a hash for each
    bool insert(const K&, const V&);            // true if new; an existing key gets the new value
    V* find(const K&); const V* find(const K&) const; bool erase(const K&);
    size_t size() const; size_t buckets() const; size_t collisions() const; double loadFactor() const;
    template <class F> void forEach(F visit) const; // visit(key, value)
};
```
**Used in** nearly everything: `core/Store.h`, `embedding/EmbeddingCache.h`. **Watch for:** rehashing; tombstones if you use open addressing (erasing must not hide other keys); keys like `i << 32`, which all land in one bucket if you only use the low bits.

### 11 and 12. BFS.h, DFS.h (locked: people you may know; rabbit hole)
```cpp
template <class Neighbours, class Visit> void bfs(uint32_t start, int maxDepth, Neighbours neighbours, Visit visit);
template <class Neighbours, class Visit> void dfs(uint32_t start, int maxDepth, Neighbours neighbours, Visit visit);
// neighbours(node) returns std::vector<uint32_t>. visit(node, depth, parent) returns false to stop everything.
// Visit the start first, with depth 0 and itself as parent. Visit each node once. Don't go past maxDepth.
```
**Used in** `api/Social.cpp` and `api/Discovery.cpp`. BFS needs a queue: use your own CircularQueue or a vector with a head index. DFS must explore neighbours in the order given.

### 13. Huffman.h (locked: history snapshots)
```cpp
inline std::vector<uint8_t> huffmanEncode(const std::vector<uint8_t>& raw);                       // the output must contain what decoding needs
inline std::vector<uint8_t> huffmanDecode(const std::vector<uint8_t>& coded, size_t originalSize);
```
**Used in** `storage/HuffmanCompression.h`, which adds the checksum. **Watch for:** empty input; one repeated byte (its code would be zero bits long); the last partly filled byte; never reading past the end if the data is damaged. Use your own Heap to build the tree.

### 14. BloomFilter.h (stand-in now)
```cpp
class BloomFilter {
    BloomFilter(size_t expectedItems, double falsePositiveRate);
    void add(const std::string&); bool mightContain(const std::string&) const; size_t bitCount() const; int hashCount() const;
};
```
**Used in** `api/Auth.cpp`. Bits: m = -n ln(p) / (ln 2)^2. Hashes: k = (m / n) ln 2. Two hashes combined as h1 + i * h2 are enough.

### 15. SkipList.h (locked: time machine)
```cpp
template <class K, class V> class SkipList {
    bool insert(const K&, const V&); const V* find(const K&) const; bool erase(const K&); size_t size() const;
    template <class F> void range(const K& lo, const K& hi, F visit) const; // as in BST; keys can be uint64_t
};
```
**Used in** `Store::indexPlay` and `/library/timeline`, one per user, keyed by time.

### Extra. KDANN.h, BallANN.h, GraphANN.h (searches fall back to exact)
```cpp
#include "search/Neighbour.h"   // struct Neighbour { uint32_t index; float distance; };
class KDANN {                   // same for BallANN and GraphANN
    void build(const float* rows, size_t n, size_t dim);   // row i starts at rows + i * dim; n can be 0; copy the data, the pointer is not kept alive for you
    std::vector<Neighbour> query(const float* q, size_t k, size_t& examined) const;  // nearest first, Euclidean; examined = distances you computed
};
```
**Used in** `search/SearchEngine.h`. The vectors have length 1, so nearest by distance is also nearest by cosine. The tests want recall@10 of at least 0.8 on 3,000 random vectors. With 24 dimensions a KD-tree prunes little; that is expected and a good viva answer.

## Who tests what

`test_dsa` compares your structures with trusted references under thousands of random operations. Good extra checks: draw the state on paper after each step for 8 to 10 inserts, and run with `-DSW_ASAN=ON` to catch leaks and bad pointers.
