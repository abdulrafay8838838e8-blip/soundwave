# SOUNDWAVE

Describe a mood in your own words and hear music that fits. SOUNDWAVE is a multi-user music app with a C++17 backend, its own binary-file database, its own vector search and a neural network written from scratch. It is the application built on our VectorDB project.

**Status: not ready to submit.** The app runs, but the 15 mandatory data structures are ours to write by hand and none is written yet. Nine features stay locked and six run on slow placeholders until then. See [TASKS.md](documentation/dsa/TASKS.md) and [PROGRESS.md](documentation/PROGRESS.md).

## What it does

- **Mood search:** "peaceful Pakistani indie songs" goes through our network, becomes 24 numbers, and is matched against every song. The page shows what it understood.
- **Music:** player with queue, shuffle, repeat, speed and seeking; likes, albums, artists, uploads, listening history and stats.
- **Playlists:** private, public or shared with editors, with undo and a full change history.
- **People:** follow, block, report, private profiles, chat with requests, groups, reactions and song cards.
- **Listening rooms:** one host, everyone hears the same song.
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

Follow [deployment/DEPLOY.md](deployment/DEPLOY.md). In short, from your laptop:

```bash
bash deployment/scripts/deploy_backend.sh  ubuntu@BACKEND_IP  https://FRONTEND-HOST
bash deployment/scripts/deploy_frontend.sh ubuntu@FRONTEND_IP https://BACKEND-HOST
bash deployment/scripts/restart.sh         ubuntu@BACKEND_IP     # one-line restart
```

## Where things are

| Folder | What |
|---|---|
| `backend/include/student` | **your 15 data structures go here** |
| `backend/include/storage` | file formats, event log, tables, VectorDB (Room 5) |
| `backend/include/search`, `src/SearchEngine.cpp` | exact search and index fallback (Room 4) |
| `backend/include/embedding`, `src/NeuralNet.cpp` | text pipeline, network, cache (Room 3) |
| `backend/src/Importer.cpp`, `src/BulkLoad.cpp` | bulk loader (Room 2) |
| `backend/src/api`, `src/cli.cpp`, `frontend/` | HTTP API, terminal tool, web app (Room 1) |
| `backend/tests` | tests |
| `documentation` | [architecture](documentation/architecture/ARCHITECTURE.md), [API](documentation/api/API.md), [file formats](documentation/database/FILE_FORMATS.md), [DSA tasks](documentation/dsa/TASKS.md), [viva guide](documentation/viva/VIVA.md), [requirements](documentation/REQUIREMENTS.md) |

## The 15 structures

Files are in `backend/include/student/`. The Admin page shows the live state.

| # | Structure | Feature | File | Written? |
|---|---|---|---|---|
| 1 | Dynamic array | all rows, all song vectors | DynArray.h | no (stand-in) |
| 2 | Stack | undo playlist changes | Stack.h | no (locked) |
| 3 | Circular queue | request queue, one worker | CircularQueue.h | no (stand-in) |
| 4 | Merge or quick sort | trending, ranking, sorted lists | Sort.h | no (stand-in) |
| 5 | Heap | votes pick the next song in a room | Heap.h | no (locked) |
| 6 | Linked list | Jump back in | LinkedList.h | no (locked) |
| 7 | Tree traversal | genre tree | GenreTree.h | no (locked) |
| 8 | BST | A to Z browsing | BST.h | no (locked) |
| 9 | AVL tree | vector id index | AVLTree.h | no (stand-in) |
| 10 | Hash table | usernames, sessions, cache, likes | HashTable.h | no (stand-in) |
| 11 | BFS | people you may know, connections | BFS.h | no (locked) |
| 12 | DFS | artist rabbit hole | DFS.h | no (locked) |
| 13 | Huffman | compressed history snapshots | Huffman.h | no (locked) |
| 14 | Bloom filter | username check at sign-up | BloomFilter.h | no (stand-in) |
| 15 | Skip list | time machine | SkipList.h | no (locked) |

## File formats

All data is in binary files with a `SNDW` header, fixed-size records at `64 + n * size`, an append-only log (`activity_log.bin`), index files and a Huffman archive. Every file, field and size is in [FILE_FORMATS.md](documentation/database/FILE_FORMATS.md).

## Settings

Environment variables are listed in `backend/.env.example`. The 14 live settings are on the Admin page, stored in `config.bin`, and apply from the next request. On the frontend, `config.js` holds the app's name and API address and can be changed without rebuilding.

## Tests

```bash
cd backend
./build/test_storage && ./build/test_nn && ./build/test_dsa
python3 tests/api_test.py build            # real server, about 120 checks, including kill -9
python3 tests/load_test.py build 40 15     # 40 users for 15 seconds, then counts every record
./build/soundwave_cli                      # terminal tool: verify, log, search, benchmark, rebuild
```

To retrain the network: `python3 tools/generate_training_data.py`, then `./build/soundwave_train seed/training.csv seed/semantic_eval.csv seed/model_weights.bin 12`. A running server keeps its own copy in the data folder, so replace that file too and restart.

## Known limits

- The training phrases are synthetic. The network knows 267 mood words and phrases; on 20 hand-written test queries, 16 were read fully correctly.
- Uploaded audio isn't analysed. Its vector comes from the uploader's words, and the song page says so.
- The demo songs are instrumental, so filtering by language does little until songs with vocals are added.
- Rooms sync to within about a second and end when the server restarts.
- Payments are a labelled demo. Easypaisa and JazzCash need a merchant account.
- There is no email, so a forgotten password needs the recovery code shown at sign-up.
- All data is also held in memory, so its size is limited by the server's RAM.
- Changes reach other people by polling (1.5 to 5 seconds), not WebSockets.

## Use of AI

The course asks us to say this. Claude (Anthropic) wrote the application code: the storage engine, API, neural network, frontend, tests, scripts, demo songs and these documents. It did **not** write the 15 data structures or the KD-tree, ball tree and graph indexes; `include/dsa/StandIns.h` and `tests/doubles` are marked as placeholders and are not our structures. Update this section with what you used AI for from here on.

Third-party code: [cpp-httplib](https://github.com/yhirose/cpp-httplib) and [nlohmann/json](https://github.com/nlohmann/json) (both MIT), OpenSSL, React, React Router, Vite, Lucide icons, and the Anybody and Figtree fonts.
