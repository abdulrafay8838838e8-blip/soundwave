#pragma once
// The boundary between generated infrastructure and the students' own data structures.
//
// The application only ever talks to the class names below. Each comes from
// backend/include/student/<Name>.h, which the TEAM writes (documentation/dsa/TASKS.md
// has the exact interface). CMake looks for each file and defines SW_HAS_<NAME>.
//
//  * STAND-IN: six structures the server cannot boot without. Until the student file
//    exists, dsa/StandIns.h supplies a slow linear-scan placeholder. It is NOT an
//    implementation of the structure and earns no marks.
//  * LOCKED: everything else. The feature answers 501 and names the missing file.
//
// Configure with -DSW_STRICT=ON to refuse to build while anything is missing.
#include <cstdint>
#include <string>
#include <vector>

#ifdef SW_HAS_DYNARRAY
#include "student/DynArray.h"
#endif
#ifdef SW_HAS_STACK
#include "student/Stack.h"
#endif
#ifdef SW_HAS_CIRCULARQUEUE
#include "student/CircularQueue.h"
#endif
#ifdef SW_HAS_SORT
#include "student/Sort.h"
#endif
#ifdef SW_HAS_HEAP
#include "student/Heap.h"
#endif
#ifdef SW_HAS_LINKEDLIST
#include "student/LinkedList.h"
#endif
#ifdef SW_HAS_GENRETREE
#include "student/GenreTree.h"
#endif
#ifdef SW_HAS_BST
#include "student/BST.h"
#endif
#ifdef SW_HAS_AVLTREE
#include "student/AVLTree.h"
#endif
#ifdef SW_HAS_HASHTABLE
#include "student/HashTable.h"
#endif
#ifdef SW_HAS_BFS
#include "student/BFS.h"
#endif
#ifdef SW_HAS_DFS
#include "student/DFS.h"
#endif
#ifdef SW_HAS_HUFFMAN
#include "student/Huffman.h"
#endif
#ifdef SW_HAS_BLOOMFILTER
#include "student/BloomFilter.h"
#endif
#ifdef SW_HAS_SKIPLIST
#include "student/SkipList.h"
#endif
#ifdef SW_HAS_KDANN
#include "student/KDANN.h"
#endif
#ifdef SW_HAS_BALLANN
#include "student/BallANN.h"
#endif
#ifdef SW_HAS_GRAPHANN
#include "student/GraphANN.h"
#endif

#include "dsa/StandIns.h"

namespace sw {

enum class DsaState { Student, TestDouble, StandIn, Locked };

struct DsaInfo {
    int number;  // checklist row; 0 = vector-index extra
    const char *name, *file, *feature, *where;
    bool present, bootCritical;
    DsaState state() const {
        if (!present) return bootCritical ? DsaState::StandIn : DsaState::Locked;
#ifdef SW_TEST_DOUBLES
        return DsaState::TestDouble;
#else
        return DsaState::Student;
#endif
    }
};
const std::vector<DsaInfo>& dsaTable();

// Thrown by a feature whose structure has not been written yet -> HTTP 501.
struct NeedsStructure {
    const char *structure, *file;
};

}  // namespace sw
