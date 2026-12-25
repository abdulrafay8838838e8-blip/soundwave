import { useCallback, useEffect, useRef, useState } from "react";
import { api } from "../services/api";

// Loads a path, optionally refreshing every `poll` ms while the tab is visible.
export function useApi(path, { poll } = {}) {
  const [state, set] = useState({ data: null, error: null, loading: !!path });
  const current = useRef(path);
  current.current = path;
  const load = useCallback(async () => {
    if (!path) return;
    try {
      const data = await api(path);
      if (current.current === path) set({ data, error: null, loading: false });
    } catch (error) {
      if (current.current === path) set((s) => ({ data: poll ? s.data : null, error, loading: false }));
    }
  }, [path, poll]);
  useEffect(() => {
    set({ data: null, error: null, loading: !!path });
    load();
    if (!poll) return;
    const t = setInterval(() => { if (!document.hidden) load(); }, poll);
    return () => clearInterval(t);
  }, [load, path, poll]);
  return { ...state, reload: load, setData: (f) => set((s) => ({ ...s, data: typeof f === "function" ? f(s.data) : f })) };
}
export function useTitle(t) { useEffect(() => { document.title = t ? `${t} | ${(window.SOUNDWAVE_CONFIG || {}).name || "SOUNDWAVE"}` : (window.SOUNDWAVE_CONFIG || {}).name || "SOUNDWAVE"; }, [t]); }
