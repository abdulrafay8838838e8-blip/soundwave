# Viva guide

For each structure: what to say, and what to click. Open the header in `backend/include/structures/` while you read; most are under 100 lines and explain themselves at the top.

**Both of you must be able to explain all 15**, including how the built-in ones work inside. "It's std::map" is not an answer; "it's a red-black tree, so lookups are O(log n)" is.

Where persistence is mentioned: no structure is saved as it is in memory. The binary files hold plain records, and `Store::rebuildIndexes()` fills every structure from them at start-up.

| # | Structure | Feature | Time | Space |
|---|---|---|---|---|
| 1 | Dynamic array | every table row and song vector | index O(1), append O(1) amortized, O(n) when it grows | O(n), up to 2x while doubling |
| 2 | Stack | undo in playlists | push, pop, top O(1) | O(edits) |
| 3 | Circular queue | all changes wait for one writer | enqueue, dequeue O(1) | O(capacity), fixed |
| 4 | Merge sort (`std::stable_sort`) | trending, ranking | O(n log n) always | O(n) |
| 5 | Heap | votes choose the next song | push, pop O(log n); top O(1) | O(n) |
| 6 | Doubly linked list | Jump back in | add, move, remove a known node O(1) | O(n) plus two pointers each |
| 7 | Tree traversal | genre tree | O(nodes visited) | O(height) for recursion |
| 8 | BST (`std::map`, red-black) | A to Z | O(log n); range O(log n + results) | O(n) |
| 9 | AVL tree | vector id to slot | find, insert, erase O(log n) always | O(n) plus a height each |
| 10 | Hash table | usernames, sessions, cache, likes | average O(1), worst O(n); rehash O(n), so insert O(1) amortized | O(n + buckets) |
| 11 | BFS | people you may know, how we're connected | O(V + E) within the depth limit | O(V) |
| 12 | DFS | rabbit hole | O(V + E) within the depth limit | O(V) |
| 13 | Huffman | history snapshots | encode O(n + k log k), decode O(output bits), k = distinct bytes, at most 256 | O(k) tree plus the output |
| 14 | Bloom filter | "is this username free?" | O(number of hashes) | about 9.6 bits a name at 1% error |
| 15 | Skip list | time machine | expected O(log n); range O(log n + results) | O(n) expected |

## 1. Dynamic array
- **What and how:** one contiguous block. When full, allocate double, move everything, free the old block. Doubling makes n appends cost O(n) in total.
- **Why here:** record id n is element n-1, matching its place in the file (`64 + (n-1) * size`). Vector search reads every vector in order, and contiguous memory is fast for that.
- **Why not a linked list:** no direct indexing, and every node is a cache miss.
- **Show:** Admin, Database files. Record count times record size matches the file size.

## 2. Stack
- **What and how:** last in, first out. Each playlist edit pushes the affected rows as they were before.
- **Why here:** undo must reverse the newest edit first.
- **Why not a queue:** it would undo the oldest edit and break the later ones.
- **Disk:** undo survives a restart. The event log stores each record after every change, so reading it in order gives the "before" state.
- **Show:** remove a song, reorder, press Undo twice, restart the server, press it again.

## 3. Circular queue
- **What and how:** a fixed array with head and tail that wrap around using the remainder.
- **Why here:** 30 people can press buttons together, but one worker applies changes one at a time in arrival order, so files never get mixed writes. When full it refuses with "The server is busy" and never overwrites.
- **Why not a growing queue:** with no limit, an overload eats all the memory. Shifting an array is O(n) per removal.
- **Follow-up:** the queue is not thread-safe by itself; `RequestQueue` puts a mutex and condition variable around it.
- **Show:** Admin, Test mode with 100 users, then Status: longest queue, changes applied.

## 4. Sorting
- **What and how:** `std::stable_sort` is a merge sort: split, sort the halves, merge them in order.
- **Why here:** ranked search results, trending, most played, playlist order.
- **Why merge and not quicksort:** quicksort is O(n^2) in its worst case and can swap equal items. Merge sort is always O(n log n) and stable, so songs with equal scores don't jump around. The cost is O(n) extra memory.
- **Show:** Search, sort songs by title or most played.

## 5. Heap
- **What and how:** a complete binary tree in an array; children of i are 2i+1 and 2i+2. Push bubbles up, pop moves the last item to the root and sifts down.
- **Why here:** only the top song matters, and it changes whenever someone votes.
- **Why not a sorted array:** inserting is O(n).
- **Show:** two people in a room, vote for the last song, it jumps up and plays next.

## 6. Doubly linked list
- **What and how:** each node points both ways, so a node can be unhooked without searching.
- **Why here:** replaying a song moves it to the front. A hash table gives the node, the list moves it: O(1).
- **Why not an array:** moving to the front shifts everything, O(n). **Why not singly linked:** you'd have to find the previous node.
- **Show:** play three songs, then the first again. Home, Jump back in, shows it first, once.

## 7. Tree traversal
- **What and how:** preorder: visit a genre, then each child's subtree. Depth gives the indentation.
- **Why preorder:** parents print before children, as in a menu. Level order would mix branches; postorder suits deleting or adding up sizes.
- **Show:** Discover, Genres. Open Guitars: it includes Rock and, under it, Metal.

## 8. Binary search tree
- **What and how:** smaller keys left, larger right. A range query skips every subtree outside the range.
- **Why here:** "everything starting with k" is a range. A hash table can't do ranges at all.
- **Built on:** `std::map`, a red-black tree: a BST that recolours and rotates to stay balanced. **Be ready for this:** a plain BST given names in sorted order becomes a chain of height n, and every search is O(n).
- **Show:** Discover, A to Z.

## 9. AVL tree
- **What and how:** a BST where the two sides of every node differ in height by at most 1, restored by four rotations: LL, RR, LR, RL.
- **AVL or red-black?** AVL is balanced more strictly, so lookups are a little shorter; red-black does fewer rotations when inserting. Ids are looked up far more than they are added, so AVL fits.
- **In the code:** `rebalance()` in AVLTree.h. Point at the two `if`s that choose between the four rotations.
- **Why here:** ids arrive in increasing order, the exact case that ruins a plain BST. A vector's id differs from its slot because deleted slots are reused.
- **Why not a hash table:** the index file must be written in key order, and inorder gives that for free.
- **Show:** Admin, Database files: entries and height. About 1.44 log2(n) is the limit.

## 10. Hash table
- **What and how:** hash the key, take the remainder, and look in that bucket. `std::unordered_map` handles collisions by chaining: each bucket holds a short list. When there are more items than buckets (load factor above 1) it rehashes into more.
- **Why here:** every request looks up its session token. That has to be O(1).
- **Why not AVL:** O(log n) string comparisons on every request, and order isn't needed.
- **Show:** Admin, Database files: buckets, load factor. Repeat a mood search and see "answer was cached".

## 11. BFS
- **What and how:** visit neighbours first, then their neighbours, using a queue and a visited set.
- **Why here:** the first time BFS reaches someone is by the shortest path, so friends of friends come before strangers, and the connection it finds is the shortest.
- **Why not DFS:** it can reach the same person by a long route first.
- **Show:** Friends, People you may know; on a profile, How are we connected?

## 12. DFS
- **What and how:** follow one path as deep as it goes, then back up, by recursion or your own stack.
- **Why here:** a rabbit hole is one long trail away from where you began.
- **Why not BFS:** it would list everything close to the start and never travel.
- **Show:** any artist, Start digging. The step number climbs.

## 13. Huffman coding
- **What and how:** count bytes, join the two rarest nodes repeatedly using a min-heap, read codes off the tree. Common bytes get short codes. No code is the start of another, so decoding is never ambiguous. Ours are "canonical" codes: only each byte's code length is saved, and the decoder rebuilds the codes from those.
- **Why here:** history rows are full of repeated bytes such as zeros and similar times.
- **Limits:** random data doesn't shrink, and the stored table makes tiny inputs bigger.
- **Show:** Your library, Time machine, Save a snapshot, Open. The page shows both sizes.

## 14. Bloom filter
- **What and how:** a bit array and k hashes. Adding sets k bits; checking tests them.
- **False positives:** it can say "maybe" for a name never added, never "no" for one that was. So "no" is trusted at once, and "maybe" is confirmed in the hash table.
- **Limits:** you can't delete from it, so a deleted account's name keeps causing a table check. It still ends correctly.
- **Show:** sign-up, type a name. The reply's `checkedTable` says whether the table was needed.

## 15. Skip list
- **What and how:** a sorted linked list with express lanes. Each node's height is chosen by coin flips; searching drops down a lane when the next step would overshoot.
- **Why here:** plays arrive in time order and are asked for by period: find the start in O(log n), then walk along.
- **Why not AVL:** it works, but a range needs an inorder walk and inserts need rotations.
- **Show:** Your library, Time machine, pick a period.

## Questions about the rest

- **Where is the AI?** Our own network: words in, one hidden layer of 48 with tanh, 24 sigmoid outputs, trained with backpropagation and Adam. No outside service. The training phrases are synthetic, made by `tools/generate_training_data.py`.
- **Is it just keywords?** Partly, and say so. It learns word meanings from labelled phrases, combines them, handles "not" and "without", and uses letter groups for spelling variants. It doesn't know words it was never shown, and the page tells the user which ones it ignored.
- **What do the three indexes do?** KD-tree: cuts space in half on one quality at a time. Ball tree: nested balls, skipping any ball too far away. Graph: each song is linked to similar ones, and a search walks towards the query. Over 20,000 songs the graph checks about 720 and finds 99% of the right answers.
- **Why is the KD-tree slower than checking everything?** 24 dimensions. A cut on one of them rarely rules a branch out. This is the "curse of dimensionality".
- **Why use exact search by default?** With 40 songs it is already the fastest. Show Admin, Search benchmark, and change the size.
- **Did AI write this?** Say yes, as the README does, and then explain the code. That is what they are testing.
- **How do you know backpropagation is right?** `test_nn` compares it with numerical gradients.
- **What if the power goes off mid-write?** The event is on disk before any table changes. On restart, unfinished table writes are redone; an unfinished event was never confirmed to anyone.
- **Why one worker?** With one writer in order there are no lost updates and no half-written files. Reads still run in parallel.
- **What is not perfect?** Rooms agree to within about a second, not perfectly. Rooms end when the server restarts. Payments are a demo. Everything is held in memory as well as on disk, so size is limited by RAM.
