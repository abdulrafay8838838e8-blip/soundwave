import { createContext, useCallback, useContext, useEffect, useRef, useState } from "react";
import { api, post } from "../services/api";
import { usePlayer } from "./Player";
import { useUi } from "./Ui";

// Follows one listening room. Every 1.5 s it reads the room's state and nudges this browser's
// audio when it is more than a second out. Playback state is shared; the audio itself is not.
const Room = createContext(null);
export const useRoom = () => useContext(Room);
export function RoomProvider({ children }) {
  const p = usePlayer(), { say, fail } = useUi(); const [room, setRoom] = useState(null); const ref = useRef({}); ref.current = { p, room };
  const apply = useCallback((r) => {
    const { p } = ref.current; setRoom(r);
    if (!r.joined) return;
    if (!r.song) { p.audio.pause(); return; }
    if (p.song?.id !== r.song.id) { p.startAt([r.song], 0, r.positionMs, r.playing); return; }
    if (p.status === "loading") return;
    if (Math.abs(p.audio.currentTime * 1000 - r.positionMs) > 1000 && r.positionMs < r.song.durationMs) p.seek(r.positionMs);
    if (r.playing && p.audio.paused && !p.audio.ended) p.audio.play().catch(() => {}); if (!r.playing && !p.audio.paused) p.audio.pause();
  }, []);
  const leave = useCallback(async (code) => { ref.current.p.setRoom(null); setRoom(null); ref.current.p.audio.pause(); try { await post(`/rooms/${code}/leave`); } catch { /* already gone */ } }, []);
  const act = useCallback(async (code, action, extra = {}) => { try { apply(await post(`/rooms/${code}/control`, { action, ...extra })); } catch (e) { fail(e); } }, [apply, fail]);
  const code = p.room;
  useEffect(() => {
    if (!code) return;
    const tick = () => api(`/rooms/${code}`).then((r) => { if (ref.current.p.room === code) apply(r); }).catch((e) => { if (e.status === 404) { ref.current.p.setRoom(null); setRoom(null); say("That room has ended"); } });
    tick(); const t = setInterval(tick, 1500); return () => clearInterval(t);
  }, [code, apply, say]);
  useEffect(() => { p.ended.current = code ? () => { const r = ref.current.room; if (r?.isHost) act(code, "next", { songId: r.song?.id }); } : null; }, [code, act, p.ended]);
  return <Room.Provider value={{ room, apply, act, leave }}>{children}</Room.Provider>;
}
