import { createContext, useCallback, useContext, useEffect, useMemo, useState } from "react";
import { api, getToken, post, setToken, whenSignedOut } from "../services/api";

const Auth = createContext(null);
export const useAuth = () => useContext(Auth);

export function AuthProvider({ children }) {
  const [me, setMe] = useState(null);
  const [state, setState] = useState(getToken() ? "loading" : "out");
  const [error, setError] = useState(null);
  const refresh = useCallback(async () => {
    try { setMe(await api("/users/me")); setState("in"); setError(null); }
    catch (e) { if (e.status === 401) { setMe(null); setState("out"); } else { setError(e); setState((s) => (s === "loading" ? "error" : s)); } }
  }, []);
  useEffect(() => { whenSignedOut(() => { setMe(null); setState("out"); }); if (getToken()) refresh(); }, [refresh]);
  const enter = useCallback(async (token) => { setToken(token); await refresh(); }, [refresh]);
  const leave = useCallback(async () => { try { await post("/auth/logout"); } catch { /* the token is dropped here either way */ } setToken(null); setMe(null); setState("out"); }, []);
  const value = useMemo(() => ({ me, state, error, refresh, enter, leave, setMe }), [me, state, error, refresh, enter, leave]);
  return <Auth.Provider value={value}>{children}</Auth.Provider>;
}
