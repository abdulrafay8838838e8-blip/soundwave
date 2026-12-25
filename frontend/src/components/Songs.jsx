import { createContext, useContext, useEffect, useState } from "react";
import { Link } from "react-router-dom";
import { Heart, MoreHorizontal, Pause, Play, Volume2 } from "lucide-react";
import { api, del, post } from "../services/api";
import { ago, time } from "../services/format";
import { usePlayer } from "../context/Player";
import { Dialog, useUi } from "../context/Ui";
import { Cover } from "./Print";
import { Avatar, Loading } from "./Bits";

const Menu = createContext(() => {});
export const useSongMenu = () => useContext(Menu);

export function LikeButton({ song, onChange }) {
  const { fail, say } = useUi(), player = usePlayer();
  const [on, setOn] = useState(song.liked);
  useEffect(() => setOn(song.liked), [song.id, song.liked]);
  const flip = async () => {
    setOn(!on);
    try { on ? await del(`/library/likes/${song.id}`) : await post(`/library/likes/${song.id}`); player.patch(song.id, { liked: !on }); say(on ? "Removed from liked songs" : "Added to liked songs"); onChange?.(!on); }
    catch (e) { setOn(on); fail(e); }
  };
  return <button className={on ? "icon on" : "icon"} onClick={flip} aria-pressed={on} aria-label={on ? `Unlike ${song.title}` : `Like ${song.title}`}><Heart fill={on ? "currentColor" : "none"} /></button>;
}

export function PlayButton({ songs, i = 0, big }) {
  const p = usePlayer(), s = songs[i], here = p.song?.id === s?.id, on = here && p.status === "playing";
  if (!s) return null;
  return <button className={big ? "btn play" : "icon play"} onClick={() => (here && !p.room ? p.toggle() : p.play(songs, i))} aria-label={on ? `Pause ${s.title}` : `Play ${s.title}`}>{on ? <Pause fill="currentColor" /> : <Play fill="currentColor" />}{big && (on ? "Pause" : "Play")}</button>;
}

export function SongRow({ songs, i, extra, note, onLike }) {
  const s = songs[i], p = usePlayer(), menu = useSongMenu(), here = p.song?.id === s.id;
  return (
    <li className={here ? "row here" : "row"}>
      <button className="row-play" onClick={() => (here && !p.room ? p.toggle() : p.play(songs, i))} aria-label={here && p.status === "playing" ? `Pause ${s.title}` : `Play ${s.title} by ${s.artist.name}`}><Cover vector={s.vector} />{here ? (p.status === "playing" ? <Pause fill="currentColor" /> : <Play fill="currentColor" />) : <Play fill="currentColor" className="hover" />}</button>
      <div className="row-text"><Link to={`/song/${s.id}`} className="row-title">{s.title}</Link><span>{here && <Volume2 className="now" aria-label="Now playing" />}<Link to={`/artist/${s.artist.id}`}>{s.artist.name}</Link>{note && <em>{note}</em>}</span></div>
      <Link className="row-album" to={`/album/${s.album.id}`}>{s.album.title}</Link>
      <span className="row-time">{time(s.durationMs)}</span>
      <div className="row-actions">{extra}<LikeButton song={s} onChange={onLike} /><button className="icon" onClick={() => menu(s)} aria-label={`More options for ${s.title}`}><MoreHorizontal /></button></div>
    </li>
  );
}
export const SongList = ({ songs, extra, note, onLike }) => <ol className="songs">{songs.map((s, i) => <SongRow key={`${s.id}-${i}`} songs={songs} i={i} extra={extra?.(s, i)} note={note?.(s, i)} onLike={onLike} />)}</ol>;

export function Shelf({ title, songs, lede }) {
  if (!songs?.length) return null;
  return <section className="shelf"><h2>{title}</h2>{lede && <p className="lede">{lede}</p>}<ul>{songs.map((s, i) => <li key={s.id} className="tile"><Link to={`/song/${s.id}`} tabIndex={-1} aria-hidden="true"><Cover vector={s.vector} /></Link><PlayButton songs={songs} i={i} /><Link to={`/song/${s.id}`}><b>{s.title}</b></Link><small>{s.artist.name}</small></li>)}</ul></section>;
}

function AddTo({ song, done }) {
  const { fail, say } = useUi(); const [lists, set] = useState(null); const [name, setName] = useState("");
  useEffect(() => { api("/playlists").then((r) => set([...r.mine, ...r.shared])).catch((e) => { fail(e); done(); }); }, []);
  const add = async (id, n) => { try { await post(`/playlists/${id}/songs`, { songId: song.id }); say(`Added to ${n}`); done(); } catch (e) { fail(e); } };
  const make = async (e) => { e.preventDefault(); try { const p = await post("/playlists", { name }); await add(p.id, p.name); } catch (x) { fail(x); } };
  if (!lists) return <Loading what="Loading your playlists" />;
  return <><ul className="menu">{lists.map((p) => <li key={p.id}><button onClick={() => add(p.id, p.name)}><Cover art={p.art} />{p.name}</button></li>)}</ul><form className="inline" onSubmit={make}><input value={name} onChange={(e) => setName(e.target.value)} placeholder="New playlist name" aria-label="New playlist name" maxLength={60} required /><button className="btn">Create and add</button></form></>;
}
export function SendTo({ body, done }) {
  const { fail, say } = useUi(); const [chats, set] = useState(null); const [to, setTo] = useState("");
  useEffect(() => { api("/messages/conversations").then((r) => set(r.conversations.filter((c) => !c.waiting))).catch((e) => { fail(e); done(); }); }, []);
  const ok = () => { say("Sent"); done(); };
  if (!chats) return <Loading what="Loading your chats" />;
  return <><ul className="menu">{chats.map((c) => <li key={c.id}><button onClick={() => post(`/messages/conversations/${c.id}/messages`, body).then(ok, fail)}>{c.title}</button></li>)}</ul><form className="inline" onSubmit={(e) => { e.preventDefault(); post("/messages/conversations", { members: [to.replace(/^@/, "")], ...body }).then(ok, fail); }}><input value={to} onChange={(e) => setTo(e.target.value)} placeholder="Or type a username" aria-label="Username" required /><button className="btn">Send</button></form></>;
}

export function SongMenuProvider({ children }) {
  const [song, setSong] = useState(null); const [view, setView] = useState("main"); const p = usePlayer(); const { say, fail } = useUi();
  const close = () => setSong(null), open = (s) => { setView("main"); setSong(s); };
  const feedback = (value, msg) => { post(`/songs/${song.id}/feedback`, { value }).then(() => say(msg), fail); close(); };
  return (
    <Menu.Provider value={open}>{children}
      {song && <Dialog title={view === "main" ? song.title : view === "add" ? "Add to a playlist" : "Send to a friend"} onClose={close}>
        {view === "add" ? <AddTo song={song} done={close} /> : view === "send" ? <SendTo body={{ songId: song.id }} done={close} /> : <ul className="menu">
          <li><button onClick={() => { p.add(song, true); say("Playing next"); close(); }}>Play next</button></li><li><button onClick={() => { p.add(song); say("Added to the queue"); close(); }}>Add to queue</button></li><li><button onClick={() => setView("add")}>Add to a playlist</button></li>{!song.private && <li><button onClick={() => setView("send")}>Send to a friend</button></li>}
          <li><Link to={`/song/${song.id}`} onClick={close}>Song details</Link></li><li><Link to={`/artist/${song.artist.id}`} onClick={close}>Go to {song.artist.name}</Link></li><li><button onClick={() => feedback(1, "You'll hear more like this")}>More like this</button></li><li><button onClick={() => feedback(-1, "You'll hear less like this")}>Less like this</button></li></ul>}
      </Dialog>}
    </Menu.Provider>
  );
}
export const Plays = ({ plays }) => <SongList songs={plays.map((p) => p.song)} note={(_, i) => ago(plays[i].atMs)} />;
export { Avatar };
