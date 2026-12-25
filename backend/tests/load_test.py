#!/usr/bin/env python3
"""Many people at once, then a restart, then an exact count of what was saved.
   python3 tests/load_test.py [build dir] [users] [seconds]     (run from backend/)"""
import http.client, json, os, pathlib, random, shutil, signal, subprocess, sys, tempfile, threading, time
B = sys.argv[1] if len(sys.argv) > 1 else "build"; N = int(sys.argv[2]) if len(sys.argv) > 2 else 40; SEC = float(sys.argv[3]) if len(sys.argv) > 3 else 15
PORT = 18081; DATA = pathlib.Path(tempfile.mkdtemp(prefix="sw_load_"))
ENV = {**os.environ, "SOUNDWAVE_PORT": str(PORT), "SOUNDWAVE_HOST": "127.0.0.1", "SOUNDWAVE_DATA_DIR": str(DATA), "SOUNDWAVE_SEED_DIR": "seed", "SOUNDWAVE_ADMIN_USER": "boss", "SOUNDWAVE_ADMIN_PASSWORD": "test-only-password"}
class Client:
    def __init__(s): s.c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=60); s.t = None
    def __call__(s, m, p, b=None):
        h = {"Content-Type": "application/json"}
        if s.t: h["Authorization"] = "Bearer " + s.t
        for again in (1, 0):
            try: s.c.request(m, p, json.dumps(b) if b is not None else None, h); r = s.c.getresponse(); return r.status, json.loads(r.read())
            except (http.client.RemoteDisconnected, BrokenPipeError, ConnectionResetError):       # idle keep-alive closed; safe to resend only reads
                s.c.close()
                if m != "GET" or not again: raise
def start():
    p = subprocess.Popen([f"{B}/soundwave_server"], env=ENV, stderr=open(DATA / "log.txt", "a"))
    for _ in range(600):
        try: Client()("GET", "/status"); return p
        except OSError: time.sleep(.05)
    raise SystemExit((DATA / "log.txt").read_text())
srv = start(); boss = Client(); boss.t = boss("POST", "/auth/login", {"username": "boss", "password": "test-only-password"})[1]["token"]; boss("POST", "/admin/import", {})
while boss("GET", "/admin/import")[1]["state"] == "running": time.sleep(.1)
boss("PUT", "/admin/config", {"message_limit": 10000, "playlist_limit": 10000, "search_limit": 10000})
people = [Client() for _ in range(N)]; gate = threading.Barrier(N); lat = {}; lock = threading.Lock(); errors = []; done = [dict(likes=set(), songs=[], msgs=0, plays=0) for _ in range(N)]
def timed(i, name, m, p, b=None):
    t = time.perf_counter(); st, r = people[i](m, p, b); d = (time.perf_counter() - t) * 1000
    with lock:
        lat.setdefault(name, []).append(d)
        if st >= 400 and st != 409: errors.append((name, st, r))
    return st, r
def sign_up(i): gate.wait(); st, r = timed(i, "sign up (all at once)", "POST", "/auth/register", {"username": f"load{i}", "password": "correct horse"}); people[i].t = r["token"]; people[i].id = r["user"]["id"]
def sign_in(i): gate.wait(); st, r = timed(i, "sign in (all at once)", "POST", "/auth/login", {"username": f"load{i}", "password": "correct horse"}); people[i].t = r["token"]
def everyone(f): ts = [threading.Thread(target=f, args=(i,)) for i in range(N)]; [t.start() for t in ts]; [t.join() for t in ts]
everyone(sign_up); everyone(sign_in)
shared = people[0]("POST", "/playlists", {"name": "Everyone", "collaborative": True})[1]["id"]
for i in range(1, N): people[0]("POST", f"/playlists/{shared}/editors", {"username": f"load{i}"}); people[i]("POST", f"/users/{people[0].id}/follow", {}); people[0]("POST", f"/users/{people[i].id}/follow", {})
group = people[0]("POST", "/messages/conversations", {"members": [f"load{i}" for i in range(1, min(N, 30))], "group": True, "title": "Load"})[1]["id"]; talkers = min(N, 30)
def busy(i):
    rng = random.Random(i); d = done[i]; own = people[i]("POST", "/playlists", {"name": f"mine {i}"})[1]["id"]; d["pl"] = own; pool = list(range(1, 41)); rng.shuffle(pool); gate.wait(); end = time.time() + SEC
    while time.time() < end:
        x = rng.random()
        if x < .18: s = rng.randint(1, 40); timed(i, "like", "POST", f"/library/likes/{s}", {}); d["likes"].add(s)
        elif x < .34 and pool: s = pool.pop(); d["songs"] += [s] if timed(i, "playlist add", "POST", f"/playlists/{own}/songs", {"songId": s})[0] == 200 else []
        elif x < .42: timed(i, "shared playlist add", "POST", f"/playlists/{shared}/songs", {"songId": rng.randint(1, 40)})
        elif x < .55 and i < talkers: d["msgs"] += timed(i, "message", "POST", f"/messages/conversations/{group}/messages", {"text": f"{i}:{d['msgs']}"})[0] == 200
        elif x < .65: s = rng.randint(1, 40); d["plays"] += timed(i, "play", "POST", "/history", {"songId": s, "playedMs": 12000})[1].get("counted", False)
        elif x < .78: timed(i, "mood search", "POST", "/search/semantic", {"query": rng.choice(["calm night", "party dance", "sad rain", "gym", "sufi peace", "study focus"])})
        elif x < .88: timed(i, "name search", "GET", "/search?q=" + rng.choice(["ra", "ki", "night", "a"]))
        else: timed(i, "home page", "GET", "/home")
        time.sleep(rng.random() * .1)
t0 = time.time(); everyone(busy); took = time.time() - t0; h = boss("GET", "/admin/health")[1]["queue"]
def verify(label):
    bad = 0; msgs = {}
    for i in range(N):
        d = done[i]; g = people[i]; bad += {s["id"] for s in g("GET", "/library")[1]["liked"]} != d["likes"]; bad += [x["song"]["id"] for x in g("GET", f"/playlists/{d['pl']}")[1]["items"]] != d["songs"]; bad += g("GET", "/history")[1]["total"] != d["plays"]
    before = 0x7fffffff; seen = []
    while True:
        m = people[0]("GET", f"/messages/conversations/{group}?before={before}")[1]["messages"]
        if not m: break
        seen = m + seen; before = m[0]["id"]
        if before == 1: break
    for x in seen:
        if not x["system"]: who, k = x["text"].split(":"); msgs.setdefault(int(who), []).append(int(k))
    for i in range(talkers): bad += msgs.get(i, []) != list(range(done[i]["msgs"]))          # every message, once, in order
    it = [x["song"]["id"] for x in people[0]("GET", f"/playlists/{shared}")[1]["items"]]; bad += len(it) != len(set(it)); print(f"{label}: {bad} mismatches"); return bad
bad = verify("after the run"); srv.send_signal(signal.SIGTERM); srv.wait(60); srv = start(); bad += verify("after a restart"); srv.terminate(); srv.wait(60)
total = sum(map(len, lat.values())); print(f"{N} users, {SEC:.0f} s on {B}: {total} requests ({(total - 2 * N) / took:.0f}/s), {len(errors)} errors {errors[:2]}, queue peak {h['peak']} of {h['capacity']}, {h['processed']} changes in {h['batches']} disk syncs")
for k, v in sorted(lat.items()): v.sort(); print(f"  {k:24} n={len(v):5}  median {v[len(v)//2]:7.1f} ms   95% {v[int(len(v)*.95)]:7.1f} ms")
print("saved:", sum(len(d["songs"]) for d in done), "playlist songs,", sum(d["msgs"] for d in done), "messages,", sum(d["plays"] for d in done), "plays,", sum(len(d["likes"]) for d in done), "likes"); shutil.rmtree(DATA, ignore_errors=True); sys.exit(1 if bad or errors else 0)
