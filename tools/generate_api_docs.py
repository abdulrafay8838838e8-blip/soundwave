#!/usr/bin/env python3
"""Writes documentation/api/API.md. Fails if a route in the code is missing here, or the reverse."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parent.parent; src = "\n".join(p.read_text() for p in sorted((R / "backend/src/api").glob("*.cpp")))
real = {f"{m} {p}": a for m, p, a in re.findall(r'on\(s,\s*"(GET|POST|PUT|DELETE)",\s*"([^"]+)",\s*Access::(\w+)', src)}
for p in re.findall(r'toggle\("([^"]+)"', src): real[f"POST {p}"] = real[f"DELETE {p}"] = "SignedIn"
D = {
"Accounts": """GET /auth/username | ?name= | username, available. Bloom filter first, hash table to confirm | 400
POST /auth/register | username, password, display | token, recoveryCode (shown once), user | 400, 403 sign-ups closed, 409 taken
POST /auth/login | username, password | token, user, admin | 401, 429 after 10 wrong tries in 5 minutes
POST /auth/logout | | ok |
POST /auth/refresh | | a new token; the old one stops working |
POST /auth/reset | username, recoveryCode, password | token, a new recoveryCode; every other session ends | 401
POST /auth/password | current, password | a new recoveryCode; other sessions end | 401
GET /users/me | | profile, settings, plan, allowances |
PUT /users/me | any of display, bio, language, profileVisibility (public, private), activityVisibility (public, followers, private) | user | 400
POST /users/me/avatar | multipart: image (PNG, JPEG or WebP, up to 1 MB) | user | 400, 413
POST /users/me/delete | password | ok | 401""",
"Music": """GET /songs | ?sort=new,title,plays &genre= &language= &from= &to= &limit= &offset= | total, songs | 400
GET /songs/:id | | song with description and its 24 named values | 404
GET /songs/:id/stream | | url of the audio, valid for 6 hours for this user and song | 404
GET /audio/:id | ?t= the ticket from /stream | audio bytes; Range requests supported | 403 expired or forged, 404
POST /songs/upload | multipart: audio, title, artist, genre, moods, description, language, private, rights=true | song, allowance, unknownWords | 400, 409 same recording, 413, **429 uploads**
DELETE /songs/:id | | ok (own uploads; admin any upload) | 403
GET /songs/:id/similar | | songs with match | 404
POST /songs/:id/feedback | value: 1, 0 or -1 | ok | 400
GET /artists | | artists |
GET /artists/:id | | artist, songs, albums, related, following | 404
GET /artists/:id/rabbit-hole | | trail of related artists (DFS) | 404
POST /artists/:id/follow | | ok | 404
DELETE /artists/:id/follow | | ok |
GET /albums/:id | | album, songs, saved | 404
GET /genres | | the genre tree with depths (preorder) |
GET /genres/:id/songs | | songs in the genre and everything below it | 404
GET /browse | ?type=songs,artists &from=letters &limit= | A to Z results (BST) |""",
"Search and discovery": """GET /search | ?q= &limit= | songs, artists, albums, playlists, users, genres by name | 400
GET /search/suggestions | ?q= | up to 8 suggestions |
POST /search/history | query | ok |
DELETE /search/history | | ok |
POST /search/semantic | query; optional mode (exact, kd, ball, graph), metric (cosine, euclidean), language, limit | heard, vector, unknownWords, results with match and why, stats (method used, vectors checked, times, fallback reason) | 422 not understood, **429 searches**, 503 no model
POST /public/mood | query | for visitors: 3 results with playable links | 422, 429 after 10 tries in 5 minutes per address
GET /home | | every section of the home page |
GET /discover/daily | | songs, basis (taste or popular) |
GET /discover/moods | | moods |
GET /discover/moods/:key | | songs | 404
GET /discover/eras | | eras, languages |""",
"Library and history": """GET /library | | liked, albums, artists, uploads |
POST /library/likes/:id | | ok (safe to repeat) | 404
DELETE /library/likes/:id | | ok |
POST /library/albums/:id | | ok | 404
DELETE /library/albums/:id | | ok |
GET /history | ?limit= | plays, total |
POST /history | songId, playedMs | ok, counted | 400
GET /library/recent | | recent songs without repeats (linked list) | 
GET /library/timeline | ?from= &to= in ms | plays in that period (skip list) | 
GET /library/stats | ?days= | plays, listenedMs, top songs, artists, genres |
GET /library/snapshots | | snapshots with sizes |
POST /library/snapshots | | saves a compressed history (Huffman) | 
GET /library/snapshots/:id | | the decoded plays | 404""",
"Playlists": """GET /playlists | | mine, shared, public |
POST /playlists | name, description, public, collaborative | playlist, allowance | **429 playlist changes**
GET /playlists/:id | | playlist, items with who added each, editors, undoAvailable | 404
PUT /playlists/:id | any of name, description, public, collaborative | playlist | 403, **429**
DELETE /playlists/:id | | ok | 403
POST /playlists/:id/songs | songId | itemId, allowance | 403, 409 duplicate or full, **429**
DELETE /playlists/:id/songs/:songId | | ok | 404, **429**
PUT /playlists/:id/order | items: every itemId in the new order | ok | 409 someone else changed it first, **429**
POST /playlists/:id/undo | | what was undone (stack) | 409 nothing to undo
GET /playlists/:id/history | | events, read from activity_log.bin | 403
POST /playlists/:id/editors | username | user | 403, 404
DELETE /playlists/:id/editors/:userId | | ok | 403""",
"People": """GET /users/:id | | profile, playlists, recent plays, each only if you may see it | 404 also when blocked
GET /users/:id/avatar | | picture | 404
GET /users/:id/followers | | users | 403 private
GET /users/:id/following | | users | 403 private
POST /users/:id/follow | | ok | 404
DELETE /users/:id/follow | | ok |
POST /users/:id/block | | ok; follows end both ways | 404
DELETE /users/:id/block | | ok |
GET /blocks | | users you blocked |
POST /users/:id/report | reason | ok | 409 already reported
GET /feed | | what people you follow play and like |
GET /friends/suggestions | | people 2 or 3 follows away (BFS) | 
GET /friends/path/:id | | shortest chain of follows (BFS) | """,
"Messages": """GET /sync | | unread, requests, app mode. Polled every 3 seconds |
GET /messages/conversations | | conversations, requests |
POST /messages/conversations | members (usernames), text; or group, title | id, pending, allowance | 404, 409 waiting for them to accept, **429 messages**
GET /messages/conversations/:id | ?before= message id | up to 60 messages. Polled every 2 seconds | 404 if you're not in it, admins included
POST /messages/conversations/:id/messages | text, and optionally songId or playlistId | id, allowance | 403, 409, **429**
POST /messages/conversations/:id/read | | ok |
DELETE /messages/conversations/:id | | ok; clears it for you only |
POST /messages/conversations/:id/members | username | ok, pending | 403, 409
DELETE /messages/conversations/:id/members/:userId | | ok; leave, or remove someone as group admin | 403
POST /messages/requests/:id/accept | | conversationId | 404
POST /messages/requests/:id/reject | | ok | 404
POST /messages/:id/reactions | emoji | ok; the same one again removes it | 400""",
"Listening rooms": """GET /rooms | | rooms that are listed, or that you're in |
POST /rooms | name, open, songId | room with its code | 409 already hosting 3
GET /rooms/:code | | song, positionMs, playing, members, queue. Polled every 1.5 seconds | 404
POST /rooms/:code/join | | room | 409 room is full
POST /rooms/:code/leave | | ok; the next member becomes host |
POST /rooms/:code/queue | songId | room | 409
POST /rooms/:code/vote | songId | room, reordered by votes (heap) | 404
POST /rooms/:code/control | action: play, pause, next, seek (positionMs), song (songId) | room | 403 not the host""",
"Plans (demo payments)": """GET /plans | | plans, providers and whether each is connected |
GET /subscription | | plan, until, renews, history |
POST /subscription | plan (1 or 2), provider, studentEmail for plan 1 | reference, until | 400, 501 provider not connected
POST /subscription/cancel | | until | 400""",
"Administration": """GET /admin/config | | every setting with limits and default |
PUT /admin/config | any settings, as key: whole number | the new settings, in effect from the next request | 400, and then nothing changes
GET /admin/health | | queue, start-up report, model state, log |
GET /admin/statistics | | counts, cache, compression, model facts |
GET /admin/database | | every file with sizes, index health |
GET /admin/structures | | each data structure, what it is built on and what it powers |
POST /admin/benchmark | vectors (0 for the real songs, up to 20,000) | exact search against each index, measured now; `synthetic` says how many vectors were made up | 400
GET /admin/import | | import progress, failures, duplicates |
POST /admin/import | | starts the bulk loader | 409
POST /admin/import/cancel | | stops after the current batch |
GET /admin/reports | | reports |
POST /admin/reports/:id/resolve | | ok | 404
GET /admin/test-mode | | running, actions, refused |
POST /admin/test-mode | users (1 to 100), seconds (1 to 300) | running | 409
DELETE /admin/test-mode | | ok |""",
"Server": "GET /status | | ok, app mode, whether sign-ups and mood search are on |"}
o = ["""# HTTP API

Generated by `tools/generate_api_docs.py`, which fails if a route here and in the code don't match.

- Bodies and replies are JSON, except file uploads (multipart) and audio.
- **Sign-in:** send `Authorization: Bearer <token>`. "Who" says what each route needs.
- **Errors:** `{"error": {"code": "limit_reached", "message": "You've used all 5 of your uploads. Your allowance resets in 2 hours."}}`. The message is written for the person using the app.
- **Any route can answer** 400 (bad input), 401 (not signed in), 403 (not allowed), 404, 423 (read-only lock), 503 (paused, or the write queue is full; `Retry-After` is set).
- **501** appears only for payment providers that are not connected.
- **429 in bold** marks the routes counted by the X-per-Y limits. X and Y are live settings.
- **CORS:** only the origin in `SOUNDWAVE_FRONTEND_ORIGIN` is allowed.
"""]; seen = set(); who = dict(Anyone="anyone", SignedIn="signed in", Admin="admin")
for sec, rows in D.items():
    o.append(f"## {sec}\n\n| Route | Who | Send | Get back | Errors |\n|---|---|---|---|---|")
    for l in rows.split("\n"):
        c = [x.strip() for x in l.split("|")] + [""]; r = c[0]; seen.add(r)
        if r not in real: sys.exit("not in the code: " + r)
        o.append(f"| `{r}` | {who[real[r]]} | {c[1]} | {c[2]} | {c[3]} |")
    o.append("")
if set(real) - seen: sys.exit("undocumented: " + ", ".join(sorted(set(real) - seen)))
(R / "documentation/api/API.md").write_text("\n".join(o)); print(len(seen), "routes documented")
