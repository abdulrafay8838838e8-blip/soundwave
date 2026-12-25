# SOUNDWAVE

Describe a mood in your own words and hear music that fits. SOUNDWAVE is a multi-user music app with a C++17 backend, its own binary-file database, its own vector search and a neural network written from scratch. It is the application built on our VectorDB project.

**Try it:** the landing page lets a visitor search by mood and play the results without an account.

## What it does

- **Mood search:** "peaceful Pakistani indie songs" goes through our network, becomes 24 numbers, and is matched against every song. The page shows what it understood.
- **Three search indexes:** KD-tree, ball tree and graph. Over 20,000 songs the graph checks about 720 and still finds 99% of the right top ten.
- **Music:** player with queue, shuffle, repeat, speed and seeking; likes, albums, artists, uploads, listening history, stats and a time machine.
- **Playlists:** private, public or shared with editors, with undo and a full change history.
- **People:** follow, block, report, private profiles, chat with requests, groups, reactions and song cards.
- **Listening rooms:** everyone hears the same song, and votes choose the next one.
- **On phones:** installs like an app from the browser.
- **Admin:** 14 live settings, an app lock, status, search benchmark, bulk import, reports and a test mode with fake users.

The 40 demo songs are original instrumentals made by `tools/generate_catalogue.py`. No outside music is included.

## Run it on one computer

You need g++ (C++17), CMake 3.16+, OpenSSL headers (`libssl-dev`) and Node 20.19+. On Windows, use WSL.

```bash
# backend
cd backend
cmake -S . -B build && cmake --build build -j2
export SOUNDWAVE_FRONTEND_ORIGIN=http://localhost:5173 SOUNDWAVE_ADMIN_USER=admin SOUNDWAVE_ADMIN_PASSWORD='choose-your-own'
./build/soundwave_import        # loads the demo songs, once, while the server is stopped
./build/soundwave_server

# frontend, in a second terminal
cd frontend
cp .env.example .env            # set VITE_API_URL=http://localhost:8080
npm ci && npm run dev           # open http://localhost:5173
```

## Put it on two machines

In [Azure Cloud Shell](https://shell.azure.com), after cloning this repo:

```bash
bash deployment/azure/deploy.sh
```

It creates both VMs, sets up HTTPS, loads the demo songs and prints your two addresses. The same line updates the app later. The step-by-step version is [the PDF guide](documentation/SOUNDWAVE%20Deployment%20Guide.pdf); other clouds are covered in [DEPLOY.md](deployment/DEPLOY.md).

**After changing any code:** run `bash deployment/scripts/make_release.sh` on Ubuntu 24.04 and commit, so the VMs get the prebuilt version instead of compiling.

## Where things are

| Folder | What |
|---|---|
| `backend/include/structures` | the 15 data structures and 3 vector indexes |
| `backend/include/storage` | file formats, event log, tables, VectorDB (Room 5) |
| `backend/include/search`, `src/SearchEngine.cpp` | exact search, index modes and benchmark (Room 4) |
| `backend/include/embedding`, `src/NeuralNet.cpp` | text pipeline, network, cache (Room 3) |
| `backend/src/Importer.cpp`, `src/BulkLoad.cpp` | bulk loader (Room 2) |
| `backend/src/api`, `src/cli.cpp`, `frontend/` | HTTP API, terminal tool, web app (Room 1) |
| `backend/tests` | tests |
| `documentation` | [architecture](documentation/architecture/ARCHITECTURE.md), [API](documentation/api/API.md), [file formats](documentation/database/FILE_FORMATS.md), [data structures](documentation/dsa/STRUCTURES.md), [viva guide](documentation/viva/VIVA.md), [requirements](documentation/REQUIREMENTS.md), [handoff](HANDOFF.md) |

## The 15 structures

Files are in `backend/include/structures/`. Where C++ has the structure built in, a thin wrapper uses it; where it has none, the code is our own.

| # | Structure | Feature | File | Built on |
|---|---|---|---|---|
| 1 | Dynamic array | Holds every catalogue row and every song vector | `DynArray.h` | std::vector |
| 2 | Stack | Undo the last change to a playlist | `Stack.h` | std::stack |
| 3 | Circular queue | Every change waits here for the single writer thread | `CircularQueue.h` | own code |
| 4 | Merge sort | Trending, search ranking, sorted lists | `Sort.h` | std::stable_sort |
| 5 | Heap | Listening-room queue: most votes plays next | `Heap.h` | std::priority_queue |
| 6 | Doubly linked list | Jump back in: recent songs, newest first, no repeats | `LinkedList.h` | std::list |
| 7 | Tree traversal | Genre tree: browse a genre and everything under it | `GenreTree.h` | own code |
| 8 | Binary search tree | A to Z browsing by first letters | `BST.h` | std::map (red-black tree) |
| 9 | AVL tree | Finds a song's vector from its ID | `AVLTree.h` | own code |
| 11 | BFS | People you may know, and how you are connected | `BFS.h` | own code, std::queue |
| 12 | DFS | Rabbit hole: one long trail of related artists | `DFS.h` | own code |
| 13 | Huffman coding | Compressed snapshots of your listening history | `Huffman.h` | own code |
| 14 | Bloom filter | Instant 'username is free' check while signing up | `BloomFilter.h` | own code |
| 15 | Skip list | Time machine: what was playing at any past moment | `SkipList.h` | own code |

## File formats

All data is in binary files with a `SNDW` header, fixed-size records at `64 + n * size`, an append-only log (`activity_log.bin`), index files and a Huffman archive. Every file, field and size is in [FILE_FORMATS.md](documentation/database/FILE_FORMATS.md).

## Settings

Environment variables are listed in `backend/.env.example`. The 14 live settings are on the Admin page, stored in `config.bin`, and apply from the next request. On the frontend, `config.js` holds the app's name and API address and can be changed without rebuilding.

## Tests

```bash
cd backend
./build/test_storage && ./build/test_nn && ./build/test_dsa
python3 tests/api_test.py build            # real server, 125 checks, including kill -9
python3 tests/load_test.py build 40 15     # 40 users for 15 seconds, then counts every record
./build/soundwave_cli                      # terminal tool: verify, log, search, benchmark 20000, rebuild
```

To retrain the network: `python3 tools/generate_training_data.py`, then `./build/soundwave_train seed/training.csv seed/semantic_eval.csv seed/model_weights.bin 12`. A running server keeps its own copy in the data folder, so replace that file too and restart.

## Known limits

- The training phrases are synthetic. The network knows 267 mood words and phrases; on 20 hand-written test queries, 16 were read fully correctly.
- Uploaded audio isn't analysed. Its vector comes from the uploader's words, and the song page says so.
- The demo songs are instrumental, so filtering by language does little until songs with vocals are added.
- Rooms sync to within about a second and end when the server restarts.
- Payments are a labelled demo. Easypaisa and JazzCash need a merchant account.
- There is no email, so a forgotten password needs the recovery code shown at sign-up.
- After an upload all three indexes are rebuilt. That is instant for hundreds of songs and takes over a second at 20,000.
- All data is also held in memory, so its size is limited by the server's RAM.
- Changes reach other people by polling (1.5 to 5 seconds), not WebSockets.

## Use of AI

The course asks us to say this. Claude (Anthropic) wrote the code in this repo, including the data structures, the network, the frontend, the tests, the demo songs and these documents, from our brief and under our direction. Our TA allowed AI and built-in data structures: *add the TA's name and the date here*. Add anything else you used AI for from here on.

Third-party code: [cpp-httplib](https://github.com/yhirose/cpp-httplib) and [nlohmann/json](https://github.com/nlohmann/json) (both MIT), OpenSSL, React, React Router, Vite, Lucide icons, and the Anybody and Figtree fonts.
