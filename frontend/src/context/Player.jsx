import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from "react";
import { API, api, post } from "../services/api";
import { useAuth } from "./Auth";
import { useUi } from "./Ui";

const Player = createContext(null);
const Clock = createContext({ position: 0, duration: 0 });       // separate, so a ticking clock doesn't redraw every song row
export const usePlayer = () => useContext(Player);
export const useClock = () => useContext(Clock);
const read = (k, d) => { try { return JSON.parse(localStorage.getItem("soundwave." + k)) ?? d; } catch { return d; } };
const keep = (k, v) => { try { localStorage.setItem("soundwave." + k, JSON.stringify(v)); } catch { /* a preference, not data */ } };

export function PlayerProvider({ children }) {
  const { fail } = useUi();
  const { me } = useAuth();
  const [audio] = useState(() => { const a = new Audio(); a.preload = "auto"; return a; });
  const [queue, setQueue] = useState([]);
  const [index, setIndex] = useState(-1);
  const [status, setStatus] = useState("idle");                   // idle, loading, playing, paused, error
  const [error, setError] = useState("");
  const [volume, setVolume] = useState(() => read("volume", 0.8));
  const [muted, setMuted] = useState(false);
  const [shuffle, setShuffle] = useState(() => read("shuffle", false));
  const [repeat, setRepeat] = useState(() => read("repeat", "off"));
  const [speed, setSpeed] = useState(1);
  const [clock, setClock] = useState({ position: 0, duration: 0 });
  const [room, setRoom] = useState(null);                         // code of the room this player is following
  const song = index >= 0 ? queue[index] : null;
  const heard = useRef({ ms: 0, last: 0, sent: false });
  const ended = useRef(null);
  const live = useRef({});
  live.current = { queue, index, shuffle, repeat, song, room };

  const load = useCallback(async (s, at = 0, start = true) => {
    setStatus("loading"); setError(""); heard.current = { ms: 0, last: 0, sent: false }; setClock({ position: at, duration: s.durationMs });
    try {
      const { url } = await api(`/songs/${s.id}/stream`);
      if (live.current.song?.id !== s.id) return;
      audio.src = API + url; audio.playbackRate = live.current.room ? 1 : speed;
      if (at) audio.currentTime = at / 1000;
      if (start) await audio.play(); else setStatus("paused");
    } catch (e) {
      if (e.name === "AbortError" || live.current.song?.id !== s.id) return;
      if (e.name === "NotAllowedError") { setStatus("paused"); return; }          // browser wants a tap first
      setStatus("error"); setError(e.status ? e.message : "This song couldn't be played. Try another one.");
    }
  }, [audio, speed]);

  const startAt = useCallback((list, i, at = 0, start = true) => {
    live.current.song = list[i]; setQueue(list); setIndex(i); load(list[i], at, start);
  }, [load]);
  const play = useCallback((list, i = 0) => { setRoom(null); live.current.room = null; startAt(list, i); }, [startAt]);

  const go = useCallback((step, auto = false) => {
    const { queue: q, index: i, shuffle: sh, repeat: rp } = live.current;
    if (!q.length) return;
    if (auto && rp === "one") { audio.currentTime = 0; audio.play(); heard.current = { ms: 0, last: 0, sent: false }; return; }
    if (step < 0 && audio.currentTime > 3) { audio.currentTime = 0; return; }
    let n = i + step;
    if (sh && step > 0 && q.length > 1) { do n = Math.floor(Math.random() * q.length); while (n === i); }
    if (n >= q.length) { if (rp === "all" || !auto) n = 0; else { setStatus("paused"); return; } }
    if (n < 0) n = 0;
    startAt(q, n);
  }, [audio, startAt]);

  const toggle = useCallback(() => {
    if (!live.current.song) return;
    if (!audio.src || audio.error) { load(live.current.song, audio.currentTime * 1000); return; }
    audio.paused ? audio.play().catch(() => load(live.current.song)) : audio.pause();
  }, [audio, load]);
  const seek = useCallback((ms) => { audio.currentTime = ms / 1000; setClock((c) => ({ ...c, position: ms })); }, [audio]);
  const add = useCallback((s, next) => {
    const { queue: q, index: i } = live.current;
    if (!q.length) { startAt([s], 0); return; }
    const n = [...q]; n.splice(next ? i + 1 : n.length, 0, s); setQueue(n);
  }, [startAt]);
  const drop = useCallback((i) => { setQueue((q) => q.filter((_, k) => k !== i)); setIndex((x) => (i < x ? x - 1 : x)); }, []);
  const patch = useCallback((id, change) => setQueue((q) => q.map((s) => (s.id === id ? { ...s, ...change } : s))), []);

  useEffect(() => {
    const tick = () => {
      const now = performance.now(), h = heard.current;
      if (!audio.paused && h.last && now - h.last < 1500) h.ms += now - h.last;                 // real listening time, not position
      h.last = now;
      setClock({ position: audio.currentTime * 1000, duration: (Number.isFinite(audio.duration) ? audio.duration * 1000 : 0) || live.current.song?.durationMs || 0 });
      if (!h.sent && h.ms > 10000 && live.current.song) { h.sent = true; post("/history", { songId: live.current.song.id, playedMs: Math.round(h.ms) }).catch(() => {}); }
    };
    const on = { timeupdate: tick, playing: () => setStatus("playing"), pause: () => setStatus((s) => (s === "loading" ? s : "paused")), waiting: () => setStatus("loading"), ended: () => (ended.current ? ended.current() : go(1, true)),
      error: () => { if (audio.src && live.current.song) { setStatus("error"); setError("This song stopped loading. Press play to try again."); } } };
    Object.entries(on).forEach(([k, f]) => audio.addEventListener(k, f));
    return () => Object.entries(on).forEach(([k, f]) => audio.removeEventListener(k, f));
  }, [audio, go]);
  useEffect(() => { audio.volume = volume; audio.muted = muted; keep("volume", volume); }, [audio, volume, muted]);
  useEffect(() => { audio.playbackRate = room ? 1 : speed; }, [audio, speed, room]);
  useEffect(() => keep("shuffle", shuffle), [shuffle]);
  useEffect(() => keep("repeat", repeat), [repeat]);
  useEffect(() => { if (!me) { audio.pause(); audio.removeAttribute("src"); setQueue([]); setIndex(-1); setStatus("idle"); setRoom(null); } }, [me, audio]);
  useEffect(() => { if (status === "error") fail({ message: error }); }, [status, error, fail]);
  useEffect(() => {                                                // lock-screen and headset buttons
    if (!("mediaSession" in navigator) || !song) return;
    navigator.mediaSession.metadata = new MediaMetadata({ title: song.title, artist: song.artist.name, album: song.album.title });
    for (const [k, f] of [["play", toggle], ["pause", toggle], ["previoustrack", () => go(-1)], ["nexttrack", () => go(1)]]) try { navigator.mediaSession.setActionHandler(k, room ? null : f); } catch { /* unsupported key */ }
  }, [song, toggle, go, room]);

  const value = useMemo(() => ({ audio, queue, index, song, status, error, volume, setVolume, muted, setMuted, shuffle, setShuffle, repeat, setRepeat, speed, setSpeed, play, startAt, toggle, go, seek, add, drop, patch, room, setRoom, ended }),
    [audio, queue, index, song, status, error, volume, muted, shuffle, repeat, speed, play, startAt, toggle, go, seek, add, drop, patch, room]);
  return <Player.Provider value={value}><Clock.Provider value={clock}>{children}</Clock.Provider></Player.Provider>;
}
