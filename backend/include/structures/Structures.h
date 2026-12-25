#pragma once
// The 15 data structures and algorithms the project is built on, plus three vector indexes.
//
// Rule used here: where C++ already has the structure, a thin wrapper uses the built-in one;
// where it has none, the code is our own. Each header says which.
#include "structures/AVLTree.h"
#include "structures/BFS.h"
#include "structures/BST.h"
#include "structures/BallANN.h"
#include "structures/BloomFilter.h"
#include "structures/CircularQueue.h"
#include "structures/DFS.h"
#include "structures/DynArray.h"
#include "structures/GenreTree.h"
#include "structures/GraphANN.h"
#include "structures/HashTable.h"
#include "structures/Heap.h"
#include "structures/Huffman.h"
#include "structures/KDANN.h"
#include "structures/LinkedList.h"
#include "structures/SkipList.h"
#include "structures/Sort.h"
#include "structures/Stack.h"

namespace sw {
struct StructureInfo {
    int number;  // checklist row; 0 = vector index
    const char *name, *file, *builtOn, *feature, *where;
};
const std::vector<StructureInfo>& structureTable();
}  // namespace sw
