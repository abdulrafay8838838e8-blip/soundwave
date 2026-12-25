import { useEffect, useState } from "react";
import { Link } from "react-router-dom";
import { ChevronDown, ListMusic, MoreHorizontal, Pause, Play, Repeat, Repeat1, Shuffle, SkipBack, SkipForward, Volume2, VolumeX, X } from "lucide-react";
import { useClock, usePlayer } from "../context/Player";
import { time } from "../services/format";
import { Cover } from "./Print";
import { LikeButton, useSongMenu } from "./Songs";

function Seek() {
  const p = usePlayer(), c = useClock(); const [drag, setDrag] = useState(null); const at = drag ?? c.position;
  return <div className="seek"><span>{time(at)}</span><input type="range" min="0" max={Math.max(1, Math.round(c.duration))} step="1000" value={Math.min(at, c.duration)} disabled={!!p.room} aria-label="Position in song" aria-valuetext={`${time(at)} of ${time(c.duration)}`} style={{ "--at": `${(100 * at) / Math.max(1, c.duration)}%` }}
    onChange={(e) => { setDrag(+e.target.value); }} onPointerUp={() => { if (drag !== null) { p.seek(drag); setDrag(null); } }} onKeyUp={() => { if (drag !== null) { p.seek(drag); setDrag(null); } }} onBlur={() => setDrag(null)} /><span>{time(c.duration)}</span></div>;
}
function Controls() {
  const p = usePlayer(), next = { off: "all", all: "one", one: "off" }, names = { off: "Repeat is off", all: "Repeating the queue", one: "Repeating this song" };
  const main = <button className="icon main" onClick={p.toggle} aria-label={p.status === "playing" ? "Pause" : "Play"} disabled={!!p.room}>{p.status === "loading" ? <span className="spin" /> : p.status === "playing" ? <Pause fill="currentColor" /> : <Play fill="currentColor" />}</button>;
  if (p.room) return <div className="controls"><Link className="btn quiet" to={`/rooms/${p.room}`}>In a listening room</Link></div>;
  return <div className="controls"><button className={p.shuffle ? "icon on" : "icon"} aria-pressed={p.shuffle} onClick={() => p.setShuffle(!p.shuffle)} aria-label="Shuffle"><Shuffle /></button><button className="icon" onClick={() => p.go(-1)} aria-label="Previous"><SkipBack fill="currentColor" /></button>{main}<button className="icon" onClick={() => p.go(1)} aria-label="Next"><SkipForward fill="currentColor" /></button><button className={p.repeat !== "off" ? "icon on" : "icon"} onClick={() => p.setRepeat(next[p.repeat])} aria-label={`${names[p.repeat]}. Change`} title={names[p.repeat]}>{p.repeat === "one" ? <Repeat1 /> : <Repeat />}</button></div>;
}
const Volume = () => { const p = usePlayer(); const v = p.muted ? 0 : p.volume; return <div className="volume"><button className="icon" onClick={() => p.setMuted(!p.muted)} aria-label={p.muted ? "Unmute" : "Mute"}>{v ? <Volume2 /> : <VolumeX />}</button><input type="range" min="0" max="1" step="0.05" value={v} aria-label="Volume" style={{ "--at": `${v * 100}%` }} onChange={(e) => { p.setMuted(false); p.setVolume(+e.target.value); }} /></div>; };
const Speed = () => { const p = usePlayer(); return <select value={p.speed} onChange={(e) => p.setSpeed(+e.target.value)} aria-label="Playback speed" disabled={!!p.room}>{[0.5, 0.75, 1, 1.25, 1.5, 2].map((s) => <option key={s} value={s}>{s}x</option>)}</select>; };
function Queue() {
  const p = usePlayer(); const rest = p.queue.slice(p.index + 1);
  return <div className="queue"><h2>Up next</h2>{p.shuffle && <p className="lede">Shuffle is on, so the order will change.</p>}{rest.length ? <ol>{rest.map((s, k) => { const i = p.index + 1 + k; return <li key={i}><button className="grow" onClick={() => p.startAt(p.queue, i)}><Cover vector={s.vector} /><span><b>{s.title}</b><small>{s.artist.name}</small></span></button><button className="icon" onClick={() => p.drop(i)} aria-label={`Remove ${s.title} from the queue`}><X /></button></li>; })}</ol> : <p className="lede">Nothing queued. Use a song's menu to add some.</p>}</div>;
}

export default function PlayerBar() {
  const p = usePlayer(), menu = useSongMenu(); const [open, setOpen] = useState(false);
  useEffect(() => {
    const key = (e) => {
      if (e.target.closest("input, textarea, select, button, a, dialog") || e.ctrlKey || e.metaKey || e.altKey || p.room) { if (e.key === "Escape") setOpen(false); return; }
      if (e.key === " ") { e.preventDefault(); p.toggle(); } else if (e.key === "ArrowRight" && e.shiftKey) p.go(1); else if (e.key === "ArrowLeft" && e.shiftKey) p.go(-1); else if (e.key.toLowerCase() === "m") p.setMuted(!p.muted); else if (e.key === "Escape") setOpen(false);
    };
    window.addEventListener("keydown", key); return () => window.removeEventListener("keydown", key);
  }, [p]);
  const s = p.song;
  if (!s) return null;
  return (
    <section className={open ? "player open" : "player"} aria-label="Music player">
      {open && <button className="icon shut" onClick={() => setOpen(false)} aria-label="Close player"><ChevronDown /></button>}
      <div className="now-playing"><button className="art" onClick={() => setOpen(!open)} aria-expanded={open} aria-label="Open full player"><Cover vector={s.vector} /></button><div><Link to={`/song/${s.id}`} onClick={() => setOpen(false)}><b>{s.title}</b></Link><small>{p.status === "error" ? "Couldn't play" : s.artist.name}</small></div><LikeButton song={s} />{open && <button className="icon" onClick={() => menu(s)} aria-label="Song options"><MoreHorizontal /></button>}</div>
      <div className="middle"><Controls /><Seek /></div>
      <div className="side"><Speed /><Volume /><button className={open ? "icon on" : "icon"} onClick={() => setOpen(!open)} aria-expanded={open} aria-label="Queue"><ListMusic /></button></div>
      {open && <Queue />}
    </section>
  );
}
