#!/usr/bin/env python3
"""End-to-end test: starts a real server on a throwaway folder and talks HTTP to it.
   python3 tests/api_test.py [build dir]     (run from backend/)"""
import json, os, pathlib, shutil, signal, struct, subprocess, sys, tempfile, threading, time, urllib.error, urllib.request

BUILD = sys.argv[1] if len(sys.argv) > 1 else "build"
PORT = 18080; BASE = f"http://127.0.0.1:{PORT}"; ORIGIN = "https://front.example"
DATA = pathlib.Path(tempfile.mkdtemp(prefix="sw_api_")); passed = failed = 0
ENV = {**os.environ, "SOUNDWAVE_PORT": str(PORT), "SOUNDWAVE_HOST": "127.0.0.1", "SOUNDWAVE_DATA_DIR": str(DATA), "SOUNDWAVE_SEED_DIR": "seed", "SOUNDWAVE_FRONTEND_ORIGIN": ORIGIN,
       "SOUNDWAVE_ADMIN_USER": "boss", "SOUNDWAVE_ADMIN_PASSWORD": "test-only-password"}

def check(ok, name, detail=""):
    global passed, failed
    if ok: passed += 1
    else: failed += 1; print("  FAIL", name, detail)
def call(method, path, body=None, token=None, raw=None, headers=None):
    h = {"Origin": ORIGIN, **(headers or {})}; data = raw
    if body is not None: data = json.dumps(body).encode(); h["Content-Type"] = "application/json"
    if token: h["Authorization"] = "Bearer " + token
    try:
        with urllib.request.urlopen(urllib.request.Request(BASE + path, data=data, method=method, headers=h), timeout=30) as r: st, b, hd = r.status, r.read(), r.headers
    except urllib.error.HTTPError as e: st, b, hd = e.code, e.read(), e.headers
    call.headers = hd
    try: return st, json.loads(b)
    except ValueError: return st, b
def form(fields, files):
    bd = "x7boundary"; out = b""
    for k, v in fields.items(): out += f'--{bd}\r\nContent-Disposition: form-data; name="{k}"\r\n\r\n{v}\r\n'.encode()
    for k, (n, b) in files.items(): out += f'--{bd}\r\nContent-Disposition: form-data; name="{k}"; filename="{n}"\r\nContent-Type: application/octet-stream\r\n\r\n'.encode() + b + b"\r\n"
    return out + f"--{bd}--\r\n".encode(), {"Content-Type": f"multipart/form-data; boundary={bd}"}
def wav(sec=6, tone=0, rate=8000):
    pcm = b"".join(struct.pack("<h", ((i * (tone + 3)) % 200) * 50) for i in range(sec * rate))
    return b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) + b"data" + struct.pack("<I", len(pcm)) + pcm
def start():
    p = subprocess.Popen([f"{BUILD}/soundwave_server"], env=ENV, stderr=open(os.environ.get("SW_LOG", DATA / "server.log"), "a"))
    for _ in range(200):
        try: urllib.request.urlopen(BASE + "/status", timeout=1); return p
        except Exception: time.sleep(.05)
    print((DATA / "server.log").read_text()); raise SystemExit("server did not start")
def section(n): print("-", n)
def user(n):
    st, r = call("POST", "/auth/register", {"username": n, "password": "correct horse", "display": n.title()}); assert st == 200, r
    return r["token"], r["user"]["id"], r["recoveryCode"]

srv = start()
try:
    section("admin sign-in and catalogue import")
    st, r = call("POST", "/auth/login", {"username": "boss", "password": "test-only-password"}); admin = r["token"]; check(st == 200 and r["admin"], "admin login")
    call("POST", "/admin/import", {}, admin)
    for _ in range(200):
        _, r = call("GET", "/admin/import", token=admin)
        if r["state"] != "running": break
        time.sleep(.05)
    check(r["state"] == "finished" and r["added"] == 40 and not r["failed"], "import", r)
    call("POST", "/admin/import", {}, admin); time.sleep(1); _, r = call("GET", "/admin/import", token=admin); check(r["added"] == 0 and len(r["duplicates"]) == 40, "second import only finds duplicates", r)
    def gated(name, st, r, ok, label): check(st == 200 and ok(), label, (st, r))

    section("visitors can try it before signing up")
    st, r = call("POST", "/public/mood", {"query": "sad songs for a rainy evening"}); check(st == 200 and len(r["results"]) == 3 and r["results"][0]["title"] == "Balcony, 6pm", "try a mood without an account", r)
    st, body = call("GET", r["results"][0]["url"]); check(st == 200 and len(body) > 10000, "and hear it"); check(call("GET", "/songs/1")[0] == 401 and call("POST", "/public/mood", {"query": "xqzv"})[0] == 422, "nothing else is open")
    codes = [call("POST", "/public/mood", {"query": "calm night"})[0] for _ in range(12)]; check(codes[0] == 200 and codes[-1] == 429, "visitor limit", codes)
    st, r = call("POST", "/admin/benchmark", {"vectors": 3000}, admin); b = {x["mode"]: x for x in r["results"]}; check(b["kd"]["recallAt10"] > .999 and b["ball"]["recallAt10"] > .999 and b["graph"]["recallAt10"] > .9 and b["graph"]["avgChecked"] < b["exact"]["avgChecked"], "indexes on 3,000 vectors", r); print("  " + "; ".join(f"{m} {x['avgMs']:.3f} ms, checked {x['avgChecked']:.0f}, recall {x['recallAt10']:.3f}" for m, x in b.items()))

    section("accounts and sessions")
    a, aid, code = user("ayesha"); b, bid, _ = user("bilal"); d, did, _ = user("dania")
    check(call("POST", "/auth/register", {"username": "Ayesha", "password": "another pass"})[0] == 409, "name taken, any case")
    check(call("POST", "/auth/register", {"username": "x", "password": "another pass"})[0] == 400, "short name"); check(call("POST", "/auth/register", {"username": "okname", "password": "short"})[0] == 400, "short password")
    check(call("GET", "/auth/username?name=ayesha")[1]["available"] is False and call("GET", "/auth/username?name=brandnew")[1]["available"], "username check")
    check(call("POST", "/auth/login", {"username": "ayesha", "password": "wrong one"})[0] == 401, "wrong password")
    check(call("GET", "/users/me")[0] == 401 and call("GET", "/users/me", token="nonsense")[0] == 401, "token needed")
    st, r = call("POST", "/auth/refresh", token=a); check(st == 200 and call("GET", "/users/me", token=a)[0] == 401, "refresh ends the old token"); a = r["token"]
    st, r = call("POST", "/auth/login", {"username": "ayesha", "password": "correct horse"}); t2 = r["token"]; call("POST", "/auth/logout", token=t2); check(call("GET", "/users/me", token=t2)[0] == 401, "logout")
    check(call("POST", "/auth/reset", {"username": "ayesha", "recoveryCode": "AAAA-AAAA-AAAA-AAAA", "password": "new password 1"})[0] == 401, "wrong recovery code")
    st, r = call("POST", "/auth/reset", {"username": "ayesha", "recoveryCode": code.lower(), "password": "new password 1"}); check(st == 200 and call("GET", "/users/me", token=a)[0] == 401, "reset signs out everywhere"); a = r["token"]
    check(call("POST", "/auth/reset", {"username": "ayesha", "recoveryCode": code, "password": "new password 2"})[0] == 401, "recovery code works once")
    leak = json.dumps(call("GET", "/users/me", token=a)[1]) + json.dumps(call("GET", f"/users/{aid}", token=b)[1]); check(not any(k in leak.lower() for k in ("hash", "salt", "recovery")), "no secrets in user data")

    section("catalogue, search and playback")
    _, r = call("GET", "/songs?sort=title&limit=200", token=a); titles = [s["title"].lower() for s in r["songs"]]; check(r["total"] == 40 and titles == sorted(titles), "songs sorted by title"); ids = {s["title"]: s["id"] for s in r["songs"]}
    check(call("GET", "/search?q=hunza", token=a)[1]["songs"][0]["title"] == "Hunza Morning", "name search"); check(call("GET", "/search?q=zzzz", token=a)[1]["songs"] == [], "no results is not an error"); check(call("GET", "/search?q=", token=a)[0] == 400, "empty search")
    _, r = call("GET", f"/songs/{ids['Dam Dam']}/stream", token=a); url = r["url"]; st, body = call("GET", url); mp3 = open("seed/audio/007.mp3", "rb").read(); check(st == 200 and body == mp3, "audio bytes are exact")
    st, body = call("GET", url, headers={"Range": "bytes=1000-1999"}); check(st == 206 and body == mp3[1000:2000], "seeking with Range"); check(call("GET", url[:-4] + "0000")[0] == 403, "forged link"); check(call("GET", url.replace(f"/audio/{ids['Dam Dam']}", "/audio/1"))[0] == 403, "link is for one song")
    check(call("GET", f"/songs/{ids['Dam Dam']}/stream")[0] == 401, "stream needs sign-in")
    for q, want in {"I want sad songs for a rainy evening.": "Balcony, 6pm", "Give me songs for an intense gym session.": "Deadlift", "peaceful spiritual music at night": "Raat Ki Dargah"}.items():
        st, r = call("POST", "/search/semantic", {"query": q}, a); top = [s["title"] for s in r["results"][:3]]; check(want in top, q, top)
    st, r = call("POST", "/search/semantic", {"query": "Give me songs for an intense gym session.", "mode": "kd"}, a); check(r["stats"]["cached"] and r["stats"]["modeUsed"] == "kd" and not r["stats"]["fallback"], "cache hit, KD-tree index used", r["stats"])
    check(call("POST", "/search/semantic", {"query": "xqzv blorp"}, a)[0] == 422, "nonsense refused"); check(call("POST", "/search/semantic", {"query": "calm", "mode": "magic"}, a)[0] == 400, "bad mode")
    st, r = call("GET", "/browse?from=k", token=a); gated("Binary search tree", st, r, lambda: [s["title"] for s in r["results"]] == sorted(t for t in ids if t.lower().startswith("k")), "A-Z")
    _, r = call("GET", "/genres", token=a); g = {x["name"]: x for x in r["genres"]}; check(g["Metal"]["depth"] == 3 and len(call("GET", f"/genres/{g['Guitars']['id']}/songs", token=a)[1]["songs"]) > len(call("GET", f"/genres/{g['Rock']['id']}/songs", token=a)[1]["songs"]) > 2, "subtree songs")
    st, r = call("GET", "/artists/1/rabbit-hole", token=a); gated("DFS", st, r, lambda: len(r["trail"]) == 9 and r["trail"][3]["depth"] == 3, "rabbit hole")

    section("library and history")
    s1, s2, s3 = ids["Dam Dam"], ids["Wajd"], ids["Deadlift"]
    for s in (s1, s2): call("POST", f"/library/likes/{s}", {}, a)
    call("POST", f"/library/likes/{s1}", {}, a); call("DELETE", f"/library/likes/{s2}", token=a); check([x["id"] for x in call("GET", "/library", token=a)[1]["liked"]] == [s1], "like twice, unlike")
    check(call("POST", "/library/likes/9999", {}, a)[0] == 404, "like a missing song"); t0 = int(time.time() * 1000)
    for s in (s1, s2, s3, s1): call("POST", "/history", {"songId": s, "playedMs": 20000}, a); time.sleep(.02)
    _, r = call("GET", "/history", token=a); check([p["song"]["id"] for p in r["plays"]] == [s1, s3, s2, s1], "history order")
    st, r = call("GET", "/library/recent", token=a); gated("Linked list", st, r, lambda: [x["id"] for x in r["songs"]] == [s1, s3, s2], "recent without repeats")
    st, r = call("GET", f"/library/timeline?from={t0}&to={t0 + 9999999}", token=a); gated("Skip list", st, r, lambda: [p["song"]["id"] for p in r["plays"]] == [s1, s2, s3, s1], "time machine")
    st, r = call("POST", "/library/snapshots", {}, a); snap = r.get("id"); gated("Huffman coding", st, r, lambda: r["compressedBytes"] > 0 and len(call("GET", f"/library/snapshots/{snap}", token=a)[1]["plays"]) == 4 and call("GET", f"/library/snapshots/{snap}", token=b)[0] == 404, "snapshot round trip, private")
    check(call("GET", "/home", token=a)[1]["trending"] and call("GET", "/discover/daily", token=a)[1]["basis"] == "taste", "home and daily picks")

    section("playlists")
    _, r = call("POST", "/playlists", {"name": "Rooh"}, a); p = r["id"]
    for s in (s1, s2, s3): call("POST", f"/playlists/{p}/songs", {"songId": s}, a)
    check(call("POST", f"/playlists/{p}/songs", {"songId": s1}, a)[0] == 409, "no duplicates"); check(call("GET", f"/playlists/{p}", token=b)[0] == 404, "private by default")
    items = [i["itemId"] for i in call("GET", f"/playlists/{p}", token=a)[1]["items"]]; st, _ = call("PUT", f"/playlists/{p}/order", {"items": items[::-1]}, a); order = lambda: [i["song"]["id"] for i in call("GET", f"/playlists/{p}", token=a)[1]["items"]]; check(st == 200 and order() == [s3, s2, s1], "reorder")
    check(call("PUT", f"/playlists/{p}/order", {"items": items[:2]}, a)[0] == 409, "stale reorder refused"); call("DELETE", f"/playlists/{p}/songs/{s2}", token=a); check(order() == [s3, s1], "remove")
    st, r = call("POST", f"/playlists/{p}/undo", {}, a); gated("Stack", st, r, lambda: order() == [s3, s2, s1], "undo the removal")
    call("POST", f"/playlists/{p}/undo", {}, a); check(order() == [s1, s2, s3], "undo the reorder")
    check(call("POST", f"/playlists/{p}/songs", {"songId": 5}, b)[0] == 404, "outsider can't edit"); check(call("POST", f"/playlists/{p}/editors", {"username": "bilal"}, a)[0] == 200 and call("POST", f"/playlists/{p}/songs", {"songId": 5}, b)[0] == 200, "invited editor can")
    check(call("DELETE", f"/playlists/{p}", token=b)[0] == 403, "editor can't delete"); ev = call("GET", f"/playlists/{p}/history", token=a)[1]["events"]; check(ev[0]["who"] == "Bilal" and ev[-1]["what"] == "created the playlist", "history from the event log", ev[:1])

    section("social and privacy")
    call("POST", f"/users/{bid}/follow", {}, a); call("POST", f"/users/{did}/follow", {}, b); check(len(call("GET", f"/users/{bid}/followers", token=a)[1]["users"]) == 1, "follow")
    call("POST", "/history", {"songId": s3, "playedMs": 20000}, b); check(call("GET", "/feed", token=a)[1]["events"][0]["user"]["username"] == "bilal", "feed shows people you follow")
    call("PUT", "/users/me", {"activityVisibility": "private"}, b); check(call("GET", "/feed", token=a)[1]["events"] == [], "private activity stays private")
    st, r = call("GET", "/friends/suggestions", token=a); gated("BFS", st, r, lambda: r["users"][0]["username"] == "dania" and r["users"][0]["via"] == "Bilal", "friend of a friend")
    call("PUT", "/users/me", {"profileVisibility": "private"}, d); check(call("GET", f"/users/{did}", token=a)[1]["visible"] is False, "private profile")
    check(call("POST", f"/users/{did}/report", {"reason": "spam links"}, a)[0] == 200 and call("GET", "/admin/reports", token=admin)[1]["reports"][0]["target"] == "dania", "report reaches the admin")

    section("messages")
    st, r = call("POST", "/messages/conversations", {"members": ["ayesha"], "text": "salam!"}, d); cv = r["id"]; check(r["pending"], "stranger becomes a request"); check(call("POST", f"/messages/conversations/{cv}/messages", {"text": "hello??"}, d)[0] == 409, "no second message before it is accepted")
    check(call("GET", f"/messages/conversations/{cv}", token=b)[0] == 404 and call("GET", f"/messages/conversations/{cv}", token=admin)[0] == 404, "outsiders and admins can't read it")
    _, r = call("GET", "/messages/conversations", token=a); check(r["requests"][0]["preview"] == "salam!", "request preview"); call("POST", f"/messages/requests/{r['requests'][0]['id']}/accept", {}, a)
    call("POST", f"/messages/conversations/{cv}/messages", {"text": "walaikum 🎧 سلام", "songId": s1}, a); check(call("GET", "/sync", token=d)[1]["unread"] == 1, "unread count"); _, r = call("GET", f"/messages/conversations/{cv}", token=d); m = r["messages"][-1]; check(m["song"]["id"] == s1 and m["text"] == "walaikum 🎧 سلام", "song card and Unicode")
    call("POST", f"/messages/{m['id']}/reactions", {"emoji": "🔥"}, d); check(call("GET", f"/messages/conversations/{cv}", token=a)[1]["messages"][-1]["reactions"][0]["emoji"] == "🔥", "reaction"); call("POST", f"/messages/conversations/{cv}/read", {}, d); check(call("GET", "/sync", token=d)[1]["unread"] == 0, "read")
    call("DELETE", f"/messages/conversations/{cv}", token=d); check(call("GET", "/messages/conversations", token=d)[1]["conversations"] == [] and len(call("GET", f"/messages/conversations/{cv}", token=a)[1]["messages"]) == 2, "delete is only for you")
    _, r = call("POST", "/messages/conversations", {"members": ["bilal", "dania"], "group": True, "title": "Trip"}, a); gv = r["id"]; _, r = call("GET", "/messages/conversations", token=b); rid = next(x["id"] for x in r["requests"] if x["group"] == "Trip") if r["requests"] else None
    if rid: call("POST", f"/messages/requests/{rid}/accept", {}, b)
    check(call("POST", f"/messages/conversations/{gv}/messages", {"text": "chalo"}, b)[0] == 200, "group message"); check(call("DELETE", f"/messages/conversations/{gv}/members/{aid}", token=b)[0] == 403, "only the group admin removes people"); call("DELETE", f"/messages/conversations/{gv}/members/{bid}", token=a); check(call("GET", f"/messages/conversations/{gv}", token=b)[0] == 404, "removed member loses access")
    call("POST", f"/users/{did}/block", {}, a); check(call("POST", f"/messages/conversations/{cv}/messages", {"text": "hey"}, d)[0] in (403, 404) and call("GET", f"/users/{aid}", token=d)[0] == 404, "block works both ways")

    section("listening rooms")
    _, r = call("POST", "/rooms", {"name": "Friday", "songId": s1}, a); rc = r["code"]; check(call("GET", "/rooms", token=b)[1]["rooms"] == [], "unlisted by default"); call("POST", f"/rooms/{rc}/join", {}, b)
    call("POST", f"/rooms/{rc}/control", {"action": "play"}, a); time.sleep(.5); _, r = call("GET", f"/rooms/{rc}", token=b); check(r["playing"] and 300 < r["positionMs"] < 3000 and len(r["members"]) == 2, "shared position", r["positionMs"]); check(call("POST", f"/rooms/{rc}/control", {"action": "pause"}, b)[0] == 403, "only the host controls")
    for s in (s2, s3): call("POST", f"/rooms/{rc}/queue", {"songId": s}, b)
    st, r = call("POST", f"/rooms/{rc}/vote", {"songId": s3}, b); gated("Heap", st, r, lambda: r["queue"][0]["song"]["id"] == s3, "votes reorder the queue"); _, r = call("POST", f"/rooms/{rc}/control", {"action": "next", "songId": s1}, a); nxt = r["song"]["id"]; check(nxt == s3, "next song"); _, r = call("POST", f"/rooms/{rc}/control", {"action": "next", "songId": s1}, a); check(r["song"]["id"] == nxt, "late 'ended' event can't skip twice")
    call("PUT", "/admin/config", {"max_room_members": 2}, admin); check(call("POST", f"/rooms/{rc}/join", {}, admin)[1]["error"]["code"] == "room_full", "room is full"); call("POST", f"/rooms/{rc}/leave", {}, a); check(call("GET", f"/rooms/{rc}", token=b)[1]["isHost"], "host passes on")

    section("uploads")
    meta = {"title": "My demo", "artist": "Ayesha", "genre": "Acoustic", "moods": "calm, night", "description": "soft guitar", "rights": "true"}
    up = lambda tok, m, f: (lambda q: call("POST", "/songs/upload", raw=q[0], headers=q[1], token=tok))(form(m, {"audio": f}))
    st, r = up(a, meta, ("song.wav", wav())); check(st == 200 and r["song"]["provenance"] == "predicted" and r["allowance"]["remaining"] == 4, "upload", r); mine = r.get("song", {}).get("id")
    check(up(a, {**meta, "title": "again"}, ("b.wav", wav()))[0] == 409, "same recording refused"); check(up(a, meta, ("x.mp3", b"MZ" + b"\0" * 9000))[0] == 400, "program renamed .mp3 refused"); check(up(a, {**meta, "rights": "false"}, ("c.wav", wav(6, 1)))[0] == 400, "rights needed"); check(up(a, meta, ("d.wav", wav(6, 2)[:-500]))[0] == 400, "cut-off file refused"); check(up(a, {**meta, "genre": "Nope"}, ("d.wav", wav(6, 2)))[0] == 400, "unknown genre")
    check(call("DELETE", f"/songs/{mine}", token=b)[0] == 403, "others can't delete it"); _, r = call("POST", "/search/semantic", {"query": "calm acoustic night"}, b); check(any(x["id"] == mine for x in r["results"]), "upload is searchable")
    st, r = up(a, {**meta, "title": "secret", "private": "true"}, ("e.wav", wav(6, 4))); check(call("GET", f"/songs/{r['song']['id']}", token=b)[0] == 404 and call("GET", f"/songs/{r['song']['id']}/stream", token=b)[0] == 404, "private upload")

    section("live settings, limits and the lock")
    check(call("GET", "/admin/config", token=a)[0] == 403 and call("GET", "/admin/config")[0] == 401, "admin only"); check(len(call("GET", "/admin/config", token=admin)[1]["settings"]) == 14, "14 settings")
    check(call("PUT", "/admin/config", {"upload_limit": 99999}, admin)[0] == 400 and call("PUT", "/admin/config", {"nope": 1}, admin)[0] == 400, "bad settings refused")
    call("PUT", "/admin/config", {"upload_limit": 2}, admin); st, r = up(a, {**meta, "title": "third"}, ("f.wav", wav(6, 5))); check(st == 429 and "resets in" in r["error"]["message"], "new limit applies to the very next request", r)
    call("PUT", "/admin/config", {"app_mode": 1}, admin); check(call("POST", f"/library/likes/{s3}", {}, a)[0] == 423 and call("GET", "/home", token=a)[0] == 200, "read-only"); call("PUT", "/admin/config", {"app_mode": 2}, admin); check(call("GET", "/home", token=a)[0] == 503 and call("GET", "/admin/config", token=admin)[0] == 200, "paused"); call("PUT", "/admin/config", {"app_mode": 0}, admin); check(call("POST", f"/library/likes/{s3}", {}, a)[0] == 200, "unlocked")
    call("PUT", "/admin/config", {"registration_open": 0}, admin); check(call("POST", "/auth/register", {"username": "late", "password": "correct horse"})[0] == 403, "sign-ups closed"); call("PUT", "/admin/config", {"registration_open": 1}, admin)

    section("bad input never crashes it")
    for m, pth, raw in [("POST", "/auth/login", b"{"), ("POST", "/auth/login", b"[]"), ("POST", "/auth/login", b'{"username":5}'), ("GET", "/songs/abc", None), ("GET", "/songs/99999999999999", None), ("GET", "/nowhere", None), ("PUT", f"/playlists/{p}/order", b'{"items":[-1,"x"]}'), ("GET", "/songs?limit=abc", None), ("POST", "/playlists", b'{"name":"\xff\xfe"}'), ("POST", "/playlists", b'{"name":"' + b"a" * 70000 + b'"}')]:
        st, r = call(m, pth, raw=raw, token=a); check(400 <= st < 500 and "message" in r.get("error", {}), f"{m} {pth}", (st, r))
    call("GET", "/status"); check(call.headers["Access-Control-Allow-Origin"] == ORIGIN, "CORS for our frontend"); call("GET", "/status", headers={"Origin": "https://evil.example"}); check(call.headers["Access-Control-Allow-Origin"] is None, "no CORS for anyone else")

    section("plans (demo payments)")
    check(call("POST", "/subscription", {"plan": 2, "provider": "easypaisa"}, a)[0] == 501, "Easypaisa says it isn't connected"); check(call("POST", "/subscription", {"plan": 1, "provider": "demo", "studentEmail": "a@gmail.com"}, a)[0] == 400, "student address"); check(call("POST", "/subscription", {"plan": 2, "provider": "demo"}, a)[0] == 200, "demo upgrade"); up5 = next(x for x in call("GET", "/users/me", token=a)[1]["allowances"] if x["action"] == "upload"); check(up5["limit"] == 10, "premium multiplies limits", up5); call("POST", "/subscription/cancel", {}, a); r = call("GET", "/subscription", token=a)[1]; check(r["plan"] == 2 and not r["renews"], "cancel keeps the paid month")

    def snapshot(): return {k: call("GET", v, token=a)[1] for k, v in dict(lib="/library", pl=f"/playlists/{p}", hist="/history", sub="/subscription", me="/users/me", conv="/messages/conversations").items()} | {"cfg": call("GET", "/admin/config", token=admin)[1]}
    def same(x, y): x["me"].pop("allowances"); y["me"].pop("allowances"); return x == y
    section("normal stop and start: everything is still there"); before = snapshot(); srv.send_signal(signal.SIGTERM); check(srv.wait(20) == 0, "clean exit"); srv = start(); check(same(before, snapshot()), "all data and the session survived")
    section("kill -9 while 20 people are writing: nothing acknowledged is lost")
    toks = [user(f"writer{i}") for i in range(20)]; acked = [[] for _ in toks]; stop = threading.Event(); call("PUT", "/admin/config", {"playlist_limit": 10000}, admin)
    pls = [call("POST", "/playlists", {"name": f"w{i}"}, t[0])[1]["id"] for i, t in enumerate(toks)]
    def work(i):
        for s in range(1, 40):
            try:
                if call("POST", f"/playlists/{pls[i]}/songs", {"songId": s}, toks[i][0])[0] == 200: acked[i].append(s)
            except Exception: return
    ts = [threading.Thread(target=work, args=(i,)) for i in range(20)]; [t.start() for t in ts]; time.sleep(.35); srv.kill(); srv.wait(); [t.join() for t in ts]; srv = start(); n = sum(map(len, acked)); lost = 0
    for i in range(20): have = {x["song"]["id"] for x in call("GET", f"/playlists/{pls[i]}", token=toks[i][0])[1]["items"]}; lost += len(set(acked[i]) - have)
    h = call("GET", "/admin/health", token=admin)[1]["startup"]; print(f"  {n} confirmed changes before the kill, {lost} lost; {h}"); check(n > 20 and lost == 0 and h["unrepairableRecords"] == 0, "no confirmed change lost"); before["me"]["allowances"] = []; x = snapshot(); x["cfg"] = before["cfg"]; check(same(before, x), "older data intact")
    srv.terminate(); srv.wait(20); r = subprocess.run([f"{BUILD}/soundwave_cli", "verify"], env=ENV, capture_output=True, text=True); check(r.returncode == 0, "verify", r.stdout + r.stderr)
    r = subprocess.run([f"{BUILD}/soundwave_cli", "find-user", "writer7"], env=ENV, capture_output=True, text=True); check("@writer7" in r.stdout, "find-user", r.stdout + r.stderr); print("  " + r.stdout.strip().replace("\n", "\n  "))
    section("tables rebuilt from the event log alone"); r = subprocess.run([f"{BUILD}/soundwave_cli", "rebuild"], env=ENV, capture_output=True, text=True); check(r.returncode == 0, "rebuild", r.stderr); srv = start(); x = snapshot(); x["cfg"] = before["cfg"]; before["me"]["allowances"] = []; check(same(before, x), "identical after rebuild")
finally:
    if srv.poll() is None: srv.terminate(); srv.wait(20)
print(f"{passed}/{passed + failed} checks passed on {BUILD}"); shutil.rmtree(DATA, ignore_errors=True); sys.exit(1 if failed else 0)
