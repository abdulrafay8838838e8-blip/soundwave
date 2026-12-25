const cfg = window.SOUNDWAVE_CONFIG || {};
export const APP_NAME = cfg.name || "SOUNDWAVE";
export const API = (cfg.apiUrl || import.meta.env.VITE_API_URL || "").replace(/\/$/, "");
const KEY = "soundwave.token";
let token = null;
try { token = localStorage.getItem(KEY); } catch { /* private mode: stay signed in for this tab only */ }
let onSignedOut = () => {};
export const getToken = () => token;
export const whenSignedOut = (f) => { onSignedOut = f; };
export function setToken(t) {
  token = t;
  try { t ? localStorage.setItem(KEY, t) : localStorage.removeItem(KEY); } catch { /* see above */ }
}

export class ApiError extends Error {
  constructor(status, info) { super(info.message); this.status = status; Object.assign(this, info); }
}

export async function api(path, { method = "GET", body, form, signal } = {}) {
  if (!API) throw new ApiError(0, { code: "not_configured", message: "This site doesn't know where its server is yet. Set apiUrl in config.js." });
  const headers = {};
  if (token) headers.Authorization = `Bearer ${token}`;
  if (body !== undefined) headers["Content-Type"] = "application/json";
  let res;
  try {
    res = await fetch(API + path, { method, headers, body: form || (body !== undefined ? JSON.stringify(body) : undefined), signal });
  } catch (e) {
    if (e.name === "AbortError") throw e;
    throw new ApiError(0, { code: "offline", message: "Can't reach the server. Check your connection and try again." });
  }
  let data = null;
  try { data = await res.json(); } catch { /* handled below */ }
  if (!res.ok) {
    const info = data?.error || { code: "server_error", message: "The server had a problem. Try again." };
    if (res.status === 401 && info.code === "signed_out" && token) { setToken(null); onSignedOut(); }
    throw new ApiError(res.status, info);
  }
  return data;
}
export const post = (p, body = {}) => api(p, { method: "POST", body });
export const put = (p, body = {}) => api(p, { method: "PUT", body });
export const del = (p) => api(p, { method: "DELETE" });
