import { useEffect, useRef, useState } from "react";
import { Link, useParams, useSearchParams } from "react-router-dom";
import { Search as SearchIcon, Trash2 } from "lucide-react";
import { api, del, post } from "../services/api";
import { label, plural, time } from "../services/format";
import { useApi, useTitle } from "../hooks/useApi";
import { useAuth } from "../context/Auth";
import { useUi } from "../context/Ui";
import { Empty, Head, Load, Loading, Person, Problem } from "../components/Bits";
import { LikeButton, PlayButton, Shelf, SongList, useSongMenu } from "../components/Songs";
import { Cover } from "../components/Print";
import { useNavigate } from "react-router-dom";

export const Cards = ({ items, to, sub }) => <ul className="cards">{items.map((x) => <li key={x.id} className="tile"><Link to={to(x)}><Cover art={Array.isArray(x.art?.[0]) ? x.art : [x.art]} /><b>{x.title || x.name}</b><small>{sub(x)}</small></Link></li>)}</ul>;

export function Home() {
  const { me } = useAuth(); const q = useApi("/home"); const recent = useApi("/library/recent"), feed = useApi("/feed"); useTitle("Home"); const h = new Date().getHours();
  return <Load q={q} what="Getting your music">{(d) => <>
    <Head title={`${h < 5 ? "Still up" : h < 12 ? "Good morning" : h < 17 ? "Good afternoon" : "Good evening"}, ${me.display}`} />
    <MoodBox />
    {d.last && <section className="resume"><Cover vector={d.last.vector} /><div><small>Pick up where you left off</small><h2>{d.last.title}</h2><p>{d.last.artist.name}</p></div><PlayButton songs={[d.last]} big /></section>}
    <Shelf title={d.dailyBasis === "taste" ? "Today's mix for you" : "Start here"} songs={d.daily} lede={d.dailyBasis === "taste" ? "Built from what you like and play. New picks tomorrow." : "Like a few songs and this turns into your own daily mix."} />
    {recent.data && <Shelf title="Jump back in" songs={recent.data.songs.slice(0, 8)} />}<Shelf title="Trending" songs={d.trending} /><Shelf title="On repeat" songs={d.often} lede="Songs you've played more than once." />
    {feed.data?.events.length > 0 && <Shelf title="Friends are playing" songs={[...new Map(feed.data.events.map((e) => [e.song.id, e.song])).values()].slice(0, 8)} />}
    <Shelf title="New releases" songs={d.newest} />
    <section className="shelf"><h2>Artists</h2><Cards items={d.artists} to={(a) => `/artist/${a.id}`} sub={(a) => a.genre} /></section><section className="shelf"><h2>Albums</h2><Cards items={d.albums} to={(a) => `/album/${a.id}`} sub={(a) => a.artist.name} /></section>
  </>}</Load>;
}

const IDEAS = ["sad songs for a rainy evening", "loud music for the gym", "peaceful spiritual music at night", "dance songs for a mehndi", "background music with no vocals for studying", "nostalgic music for a long drive"];
export function MoodBox({ start = "", onGo }) {
  const [text, set] = useState(start), nav = useNavigate(); useEffect(() => set(start), [start]); const go = (t) => (onGo ? onGo(t) : nav(`/discover?q=${encodeURIComponent(t)}`));
  return <form className="mood" role="search" onSubmit={(e) => { e.preventDefault(); if (text.trim()) go(text.trim()); }}><label htmlFor="mood">How should it feel?</label><div><input id="mood" value={text} onChange={(e) => set(e.target.value)} placeholder="sad songs for a rainy evening" maxLength={200} /><button className="btn">Find music</button></div>{!start && <ul>{IDEAS.slice(1, 4).map((t) => <li key={t}><button type="button" onClick={() => go(t)}>{t}</button></li>)}</ul>}</form>;
}

export function Discover() {
  const [params, setParams] = useSearchParams(), q = params.get("q") || "", mode = params.get("mode") || "exact", metric = params.get("metric") || "cosine"; const [r, setR] = useState({}); useTitle(q ? `"${q}"` : "Discover");
  useEffect(() => { if (!q) return setR({}); let live = true; setR({ loading: true }); post("/search/semantic", { query: q, mode, metric }).then((data) => live && setR({ data })).catch((error) => live && setR({ error })); return () => { live = false; }; }, [q, mode, metric]);
  const change = (o) => setParams({ q, mode, metric, ...o }); const d = r.data;
  return <><Head title="Discover" lede={q ? undefined : "Describe a mood, a moment or a sound."} /><MoodBox start={q} onGo={(t) => change({ q: t })} />
    {r.loading && <Loading what="Reading your words" />}{r.error && <Problem error={r.error} />}
    {d && <><section className="heard"><Cover vector={d.vector} label="The sound print of your search" /><div><h2>What it heard</h2><ul className="chips">{d.heard.map((h) => <li key={h.name}>{h.value < 0.5 ? `not ${label(h.name)}` : label(h.name)} <b>{Math.round(Math.abs(h.value - 0.5) * 200)}%</b></li>)}</ul>{d.unknownWords.length > 0 && <p className="lede">It hasn't learned these words, so it ignored them: {d.unknownWords.join(", ")}.</p>}</div></section>
      {d.results.length ? <SongList songs={d.results} note={(s) => `${Math.max(0, Math.round(s.match * 100))}% match${s.why.filter((w) => !w.includes("match")).map((w) => `, ${w}`).join("")}`} /> : <Empty title="Nothing close enough">Try fewer words, or a different mood.</Empty>}
      <details className="how"><summary>How this search ran</summary><div className="inline"><label>Index <select value={mode} onChange={(e) => change({ mode: e.target.value })}><option value="exact">Exact (checks every song)</option><option value="kd">KD-tree</option><option value="ball">Ball tree</option><option value="graph">Graph</option></select></label><label>Distance <select value={metric} onChange={(e) => change({ metric: e.target.value })}><option value="cosine">Cosine</option><option value="euclidean">Euclidean</option></select></label></div>
        <p>The neural network took {d.stats.modelMs.toFixed(3)} ms{d.stats.cached ? " (answer was cached)" : ""}. The search used the {d.stats.modeUsed} method and checked {d.stats.vectorsChecked} of {d.stats.vectorsTotal} songs in {d.stats.searchMs.toFixed(3)} ms.</p>{d.stats.fallback && <p>It used exact search because {d.stats.fallback}.</p>}<p>{d.allowance.message}</p></details></>}
    {!q && <Browse />}</>;
}
function Browse() {
  const moods = useApi("/discover/moods"), daily = useApi("/discover/daily"), genres = useApi("/genres"), eras = useApi("/discover/eras");
  return <><section className="shelf"><h2>Moods</h2><Load q={moods}>{(d) => d.moods.length ? <ul className="cards">{d.moods.map((m) => <li key={m.key} className="tile"><Link to={`/mood/${m.key}`}><Cover vector={m.vector} /><b>{m.title}</b></Link></li>)}</ul> : <Empty title="The catalogue is empty">An admin can import the demo songs from the Admin page.</Empty>}</Load></section>
    {daily.data && <Shelf title="Today's discoveries" songs={daily.data.songs} />}
    <section className="shelf"><h2>Genres</h2><Load q={genres}>{(d) => <><ul className={d.tree ? "tree" : "chips links"}>{d.genres.map((g) => <li key={g.id} style={{ "--depth": g.depth }}><Link to={`/genre/${g.id}`}>{g.name}</Link></li>)}</ul>{!d.tree && <p className="lede">Shown as a flat list until the team's genre tree (GenreTree.h) is in place.</p>}</>}</Load></section>
    {eras.data?.eras.length > 0 && <section className="shelf"><h2>Eras and languages</h2><ul className="chips links">{eras.data.eras.map((e) => <li key={e.from}><Link to={`/songs?from=${e.from}&to=${e.to}&title=${e.from}s`}>{e.from}s</Link></li>)}{eras.data.languages.map((l) => <li key={l}><Link to={`/songs?language=${encodeURIComponent(l)}&title=${encodeURIComponent(l)}`}>{l}</Link></li>)}</ul></section>}
    <AtoZ /></>;
}
function AtoZ() {
  const [from, set] = useState("a"), [type, setType] = useState("songs"); const q = useApi(`/browse?type=${type}&from=${from}`);
  return <section className="shelf"><h2>A to Z</h2>{q.error ? <Problem error={q.error} /> : <><div className="inline"><label>Starts with <input value={from} onChange={(e) => set(e.target.value.slice(0, 20))} /></label><label>Show <select value={type} onChange={(e) => setType(e.target.value)}><option value="songs">Songs</option><option value="artists">Artists</option></select></label></div><Load q={q}>{(d) => d.results.length === 0 ? <p className="lede">Nothing starts with "{from}".</p> : type === "songs" ? <SongList songs={d.results} /> : <ul className="chips links">{d.results.map((a) => <li key={a.id}><Link to={`/artist/${a.id}`}>{a.name}</Link></li>)}</ul>}</Load></>}</section>;
}
const Page = ({ title, songs, sub }) => { useTitle(title); return <><Head title={title} lede={sub}>{songs.length > 0 && <PlayButton songs={songs} big />}</Head>{songs.length ? <SongList songs={songs} /> : <Empty title="No songs here yet">Try another one.</Empty>}</>; };
export const Mood = () => { const { key } = useParams(); return <Load q={useApi(`/discover/moods/${key}`)}>{(d) => <Page title={d.title} songs={d.songs} />}</Load>; };
export const Genre = () => { const { id } = useParams(); return <Load q={useApi(`/genres/${id}/songs`)}>{(d) => <Page title={d.name} songs={d.songs} sub={d.path !== d.name ? d.path : undefined} />}</Load>; };
export const Filtered = () => { const [p] = useSearchParams(); const u = new URLSearchParams({ sort: "plays", limit: 100 }); for (const k of ["from", "to", "language"]) if (p.get(k)) u.set(k, p.get(k)); return <Load q={useApi(`/songs?${u}`)}>{(d) => <Page title={p.get("title") || "Songs"} songs={d.songs} />}</Load>; };

export function Search() {
  const [params, setParams] = useSearchParams(), q = params.get("q") || ""; const [text, set] = useState(q), [only, setOnly] = useState("all"), [sort, setSort] = useState("best"), [focus, setFocus] = useState(false), [cursor, setCursor] = useState(-1), [soon, setSoon] = useState(""); const { say, fail } = useUi(); useTitle("Search");
  useEffect(() => set(q), [q]); useEffect(() => { const t = setTimeout(() => setSoon(text), 180); return () => clearTimeout(t); }, [text]);
  const sug = useApi(focus ? `/search/suggestions?q=${encodeURIComponent(soon)}` : null), res = useApi(q ? `/search?q=${encodeURIComponent(q)}&limit=20` : null); const list = sug.data?.suggestions || []; const box = useRef();
  const go = (t) => { if (!t.trim()) return; setParams({ q: t.trim() }); setFocus(false); setCursor(-1); box.current?.blur(); post("/search/history", { query: t.trim().slice(0, 110) }).catch(() => {}); };
  const keys = (e) => { if (e.key === "ArrowDown") { e.preventDefault(); setCursor(Math.min(list.length - 1, cursor + 1)); } else if (e.key === "ArrowUp") { e.preventDefault(); setCursor(Math.max(-1, cursor - 1)); } else if (e.key === "Escape") setFocus(false); };
  const show = (k) => only === "all" || only === k; const sorted = (a) => (sort === "best" ? a : [...a].sort((x, y) => (sort === "title" ? x.title.localeCompare(y.title) : sort === "plays" ? y.plays - x.plays : y.year - x.year)));
  return <><Head title="Search" />
    <form className="find" role="search" onSubmit={(e) => { e.preventDefault(); go(cursor >= 0 ? list[cursor].text : text); }}><SearchIcon aria-hidden="true" /><input ref={box} value={text} onChange={(e) => { set(e.target.value); setFocus(true); setCursor(-1); }} onFocus={() => setFocus(true)} onBlur={() => setTimeout(() => setFocus(false), 150)} onKeyDown={keys} placeholder="Songs, artists, albums, playlists or people" aria-label="Search" role="combobox" aria-expanded={focus && list.length > 0} aria-controls="suggest" aria-activedescendant={cursor >= 0 ? `s${cursor}` : undefined} autoComplete="off" maxLength={80} /><button className="btn">Search</button>
      {focus && list.length > 0 && <ul id="suggest" role="listbox">{list.map((s, i) => <li key={s.text} id={`s${i}`} role="option" aria-selected={i === cursor} onMouseDown={() => { set(s.text); go(s.text); }}>{s.text}<small>{s.kind}</small></li>)}</ul>}</form>
    {!q && <Empty title="Looking for a feeling instead?">Search finds names. To describe a mood, use <Link to="/discover">Discover</Link>. <button className="link" onClick={() => del("/search/history").then(() => say("Search history cleared"), fail)}>Clear search history</button></Empty>}
    {q && <Load q={res} what="Searching">{(d) => { const n = d.songs.length + d.artists.length + d.albums.length + d.playlists.length + d.users.length + d.genres.length; if (!n) return <Empty title={`No names match "${q}"`}>Check the spelling, or <Link to={`/discover?q=${encodeURIComponent(q)}`}>search for it as a mood</Link>.</Empty>;
      return <><div className="inline"><label>Show <select value={only} onChange={(e) => setOnly(e.target.value)}>{["all", "songs", "artists", "albums", "playlists", "people", "genres"].map((x) => <option key={x}>{x}</option>)}</select></label><label>Sort songs by <select value={sort} onChange={(e) => setSort(e.target.value)}><option value="best">best match</option><option value="title">title</option><option value="plays">most played</option><option value="year">newest</option></select></label></div>
        {show("songs") && d.songs.length > 0 && <section className="shelf"><h2>Songs</h2><SongList songs={sorted(d.songs)} /></section>}{show("artists") && d.artists.length > 0 && <section className="shelf"><h2>Artists</h2><ul className="chips links">{d.artists.map((a) => <li key={a.id}><Link to={`/artist/${a.id}`}>{a.name}</Link></li>)}</ul></section>}{show("albums") && d.albums.length > 0 && <section className="shelf"><h2>Albums</h2><Cards items={d.albums} to={(a) => `/album/${a.id}`} sub={(a) => a.artist.name} /></section>}{show("playlists") && d.playlists.length > 0 && <section className="shelf"><h2>Playlists</h2><Cards items={d.playlists} to={(a) => `/playlist/${a.id}`} sub={(a) => a.owner.display} /></section>}{show("people") && d.users.length > 0 && <section className="shelf"><h2>People</h2>{d.users.map((u) => <Person key={u.id} user={u} />)}</section>}{show("genres") && d.genres.length > 0 && <section className="shelf"><h2>Genres</h2><ul className="chips links">{d.genres.map((g) => <li key={g.id}><Link to={`/genre/${g.id}`}>{g.name}</Link></li>)}</ul></section>}</>; }}</Load>}</>;
}

export function Song() {
  const { id } = useParams(), q = useApi(`/songs/${id}`), sim = useApi(`/songs/${id}/similar`), menu = useSongMenu(), { confirm, say, fail } = useUi(), nav = useNavigate(); useTitle(q.data?.title);
  const remove = async (d) => { if (await confirm({ title: `Delete ${d.title}?`, text: "The recording is removed from SOUNDWAVE and from every playlist. This can't be undone.", yes: "Delete song" })) del(`/songs/${id}`).then(() => { say("Song deleted"); nav("/library"); }, fail); };
  return <Load q={q}>{(d) => <><section className="detail"><Cover vector={d.vector} label={`Sound print of ${d.title}`} /><div><h1>{d.title}</h1><p><Link to={`/artist/${d.artist.id}`}>{d.artist.name}</Link>, <Link to={`/album/${d.album.id}`}>{d.album.title}</Link>{d.year > 0 && `, ${d.year}`}</p><p className="lede">{d.description}</p><div className="actions"><PlayButton songs={[d, ...(sim.data?.songs || [])]} big /><LikeButton song={d} /><button className="btn quiet" onClick={() => menu(d)}>More</button>{d.mine && <button className="btn quiet" onClick={() => remove(d)}><Trash2 aria-hidden="true" />Delete</button>}</div>
      <dl className="facts"><div><dt>Genre</dt><dd><Link to={`/genre/${d.genre.id}`}>{d.genre.name}</Link></dd></div><div><dt>Length</dt><dd>{time(d.durationMs)}</dd></div>{d.language && <div><dt>Language</dt><dd>{d.language}</dd></div>}{d.bpm > 0 && <div><dt>Tempo</dt><dd>{d.bpm} BPM</dd></div>}<div><dt>Plays</dt><dd>{d.plays}</dd></div>{d.uploader && <div><dt>Uploaded by</dt><dd><Link to={`/u/${d.uploader.id}`}>{d.uploader.display}</Link></dd></div>}</dl></div></section>
    <section className="shelf"><h2>What the print shows</h2><p className="lede">{d.provenance === "curated" ? "These values were set by hand when the song was added." : "These values were predicted by our neural network from the uploader's description. The audio itself was not analysed."}</p><ul className="bars">{d.attributes.filter((a) => a.value !== 0.5).sort((a, b) => b.value - a.value).map((a) => <li key={a.name}><span>{label(a.name)}</span><meter min="0" max="1" value={a.value}>{Math.round(a.value * 100)}%</meter><b>{Math.round(a.value * 100)}%</b></li>)}</ul></section>
    {sim.data?.songs.length > 0 && <section className="shelf"><h2>Similar songs</h2><SongList songs={sim.data.songs} note={(s) => `${Math.max(0, Math.round(s.match * 100))}% alike`} /></section>}</>}</Load>;
}
function Toggle({ on, path, yes, no, done }) { const { fail } = useUi(); return <button className={on ? "btn quiet on" : "btn quiet"} aria-pressed={on} onClick={() => (on ? del(path) : post(path)).then(done, fail)}>{on ? yes : no}</button>; }
export function Album() { const { id } = useParams(), q = useApi(`/albums/${id}`); useTitle(q.data?.title); return <Load q={q}>{(d) => <><section className="detail"><Cover art={d.songs.map((s) => s.vector)} /><div><h1>{d.title}</h1><p><Link to={`/artist/${d.artist.id}`}>{d.artist.name}</Link>{d.year > 0 && `, ${d.year}`}</p><p className="lede">{plural(d.songs.length, "song")}, {time(d.songs.reduce((a, s) => a + s.durationMs, 0))}</p><div className="actions"><PlayButton songs={d.songs} big /><Toggle on={d.saved} path={`/library/albums/${id}`} yes="Saved" no="Save album" done={q.reload} /></div></div></section><SongList songs={d.songs} /></>}</Load>; }
export function Artist() {
  const { id } = useParams(), q = useApi(`/artists/${id}`); const [trail, setTrail] = useState(null); useTitle(q.data?.name); useEffect(() => setTrail(null), [id]); const dig = () => { setTrail({ loading: true }); api(`/artists/${id}/rabbit-hole`).then((data) => setTrail({ data }), (error) => setTrail({ error })); };
  return <Load q={q}>{(d) => <><section className="detail"><Cover art={d.songs.map((s) => s.vector)} /><div><h1>{d.name}</h1><p>{d.genre}{d.origin && `, ${d.origin.toLowerCase()}`}</p><p className="lede">{plural(d.followers, "follower")}</p><div className="actions"><PlayButton songs={d.songs} big /><Toggle on={d.following} path={`/artists/${id}/follow`} yes="Following" no="Follow" done={q.reload} /></div></div></section><SongList songs={d.songs} />{d.albums.length > 0 && <section className="shelf"><h2>Albums</h2><Cards items={d.albums} to={(a) => `/album/${a.id}`} sub={(a) => String(a.year || "")} /></section>}
    <section className="shelf"><h2>Similar artists</h2><ul className="chips links">{d.related.map((a) => <li key={a.id}><Link to={`/artist/${a.id}`}>{a.name}</Link></li>)}</ul></section>
    <section className="shelf"><h2>Go down the rabbit hole</h2><p className="lede">Follow one artist to the next, each a little further from {d.name}.</p>{!trail && <button className="btn quiet" onClick={dig}>Start digging</button>}{trail?.loading && <Loading />}{trail?.error && <Problem error={trail.error} />}{trail?.data && <SongList songs={trail.data.trail.filter((a) => a.song).map((a) => a.song)} note={(_, i) => { const a = trail.data.trail.filter((x) => x.song)[i]; return a.from ? `step ${a.depth}, from ${a.from}` : "start"; }} />}</section></>}</Load>;
}
