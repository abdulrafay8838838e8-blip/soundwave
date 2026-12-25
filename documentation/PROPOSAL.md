# Note to the TA: what our VectorDB project became

*Fill in the names, then send it. A one-line "approved" reply by email or message is all you need. Keep it.*

**Name and pitch.** SOUNDWAVE: describe a mood in your own words and hear music that fits, found by our own vector database and neural network.

**What changed.** The approved project searched for similar words. It now searches for songs. The five-room design is the same; Gemini is replaced by a network we train ourselves.

**Who uses it and how.** Sign up. Type "sad songs for a rainy evening". Like and save songs. Share a playlist or a chat with a friend. Open a listening room and vote for the next song.

**Why many users.** They see each other's activity, messages, shared playlists and room votes within seconds. X and Y: 60 messages per 10 minutes, 5 uploads per day, 120 playlist changes per 10 minutes, 60 mood searches per 5 minutes.

| # | Structure | Feature |
|---|---|---|
| 1 | Dynamic array | song catalogue and vectors |
| 2 | Stack | undo playlist changes |
| 3 | Circular queue | request queue with one worker |
| 4 | Own sorting | trending, ranked results |
| 5 | Heap | room votes choose the next song |
| 6 | Linked list | recent songs without repeats |
| 7 | Tree traversal | genre tree |
| 8 | BST | A to Z browsing by first letters |
| 9 | AVL tree | vector id index |
| 10 | Hash table | usernames, sessions, embedding cache |
| 11 | BFS | friend suggestions, shortest connection |
| 12 | DFS | trail of related artists |
| 13 | Huffman | compressed listening-history snapshots |
| 14 | Bloom filter | free-username check |
| 15 | Skip list | what was playing at a past time |

**Binary files.** 32, listed in FILE_FORMATS.md. Append-only log: `activity_log.bin`. Indexes: `user_index.bin`, `song_index.bin`, `vector_index.bin`, `archive_index.bin`. Huffman: `compressed_archive.bin`.

**Control panel.** 14 settings, including upload, message, playlist and search limits with their windows, largest upload (20 MB), playlist size (500), room size (20), sign-in length (168 h), sign-ups open, and a lock (open, read-only, paused).

**Please confirm what you told us:** that we may use AI to write the code, and that built-in C++ data structures are allowed. We use built-ins for the dynamic array, stack, sort, heap, linked list, BST and hash table. The circular queue, genre tree, AVL tree, BFS, DFS, Huffman, Bloom filter and skip list are written out in full.

**Team.** Name, roll number: ____________  Name, roll number: ____________
