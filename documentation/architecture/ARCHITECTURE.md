# Architecture

The five rooms of the original VectorDB diagram, adapted to music.

| Room | Original box | Now |
|---|---|---|
| 1. User interfaces | Synonym UI, `App.tsx` | React app, `frontend/src/App.jsx` |
| | Synonym API, `SynonymServer.cpp` | HTTP API, `src/main.cpp` and `src/api/` |
| | CLI, `main.cpp` | `src/cli.cpp` |
| | `EnvUtil.h` | `Settings::fromEnv()` in `src/api/App.cpp` |
| 2. Loading | `BulkLoad.cpp` | `src/BulkLoad.cpp` and `src/Importer.cpp` |
| 3. Embedding | Gemini client, `Embedding.h` | **our own network**: `embedding/Embedding.h`, `NeuralNet.h`, `TextPipeline.h` |
| | `EmbeddingCache.h` | `embedding/EmbeddingCache.h` |
| 4. Search | `SearchEngine.h`, `Similarity.h` | `search/`, same names, plus ranking in `src/api/Views.cpp` |
| | `KDANN.h`, `BallANN.h`, `GraphANN.h` | same names, in `include/structures/` |
| 5. Storage | `VectorDB.h`, `Vector.h`, `VectorItem.h`, `TreeIndex.h`, `HuffmanCompression.h` | `storage/`, same names |
| | `Huffman.h` | same name, in `include/structures/` |

Added around Room 5 because many users write at once: the event log (`Journal.h`), record files (`Table.h`), transactions (`Store.h`) and the request queue (`RequestQueue.h`).

```
Browser ──HTTPS── Tier 1: static files (Caddy)
   │
   └──HTTPS, JSON── Tier 2 ── Caddy ── soundwave_server :8080
                                │
              reads: many threads, shared lock ──────► memory (tables + indexes)
              writes: circular queue ──► 1 worker ──► memory ──► activity_log.bin ──► record files
```

## A change (liking a song)
1. An HTTP thread checks the token, the app lock and the input.
2. It puts a job in the circular queue and waits. A full queue answers 503 at once.
3. The one worker takes jobs in order, up to 64 at a time, under the exclusive lock. Each builds a transaction: new rows in memory, and how to undo them.
4. If anything throws, the undo runs and nothing happened. Otherwise one event with every changed record goes to the log.
5. The worker syncs the log to disk once for the batch, then writes the record files.
6. Only now does the browser get "ok".

If the disk can't be written, changes are switched off and listening continues.

## A mood search
1. **Normalize and tokenize.** Lower case, split into words, and mark words after "not", "without" or "less" (`not_cheerful`).
2. **Features.** Known words, word pairs and letter triples become numbers. Unknown words are reported.
3. **Cache.** The same words skip the network.
4. **Network.** 3,537 inputs, 48 hidden (tanh), 24 outputs (sigmoid). Each output is a named quality from 0 to 1, and 0.5 means "not mentioned".
5. **Vector search.** Cosine similarity on values centred at 0.5, so unmentioned qualities count for nothing. Exact by default; the KD-tree, ball tree or graph can be chosen on the Discover page. A stale index falls back to exact, and the page says so.
6. **Ranking.** Half cosine, half "how much of what was clearly asked for does this song have", then language, your taste, your feedback, and a small penalty for repeating an artist.

**Loss:** binary cross-entropy, because each output is an independent 0 to 1 value. **Optimizer:** Adam, because most words are rare and need larger steps than common ones. **Checks:** gradients are compared with numerical ones in `test_nn`.

## Start-up
1. Lock the folder. Read `config.bin`.
2. Open each file and check its header.
3. Read the log. Quarantine an unfinished last entry. Replay everything after the last checkpoint.
4. Load every record, check its checksum, repair damaged ones from the log.
5. Build all in-memory structures: hash tables, trees, lists, skip lists, undo stacks, vector indexes.
6. Load the network. If it is missing or damaged, only mood search is off, with the reason shown.

## Security in brief
scrypt passwords with a salt each; random 256-bit tokens stored only as SHA-256; ten wrong passwords pause a name for five minutes; every permission is checked on the server; uploads are identified by their real contents; audio links are signed, expire and work for one user; CORS allows one origin; all reads of files are bounds-checked.
