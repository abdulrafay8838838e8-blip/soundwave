import { useEffect, useRef, useState } from "react";
import { Link, Navigate, useLocation, useNavigate } from "react-router-dom";
import { API, api, APP_NAME, post } from "../services/api";
import { useAuth } from "../context/Auth";
import { useTitle } from "../hooks/useApi";
import { Field } from "../components/Bits";
import Print from "../components/Print";
import { Pause, Play } from "lucide-react";

// Real values from the demo catalogue, so the landing page shows what the product actually makes.
const R = [.5,.88,.94,.5,.05,.04,.5,.5,.05,.5,.7,.96,.5,.5,.5,.65,.5,.6,.98,.5,.5,.5,.5,.5], P = [.95,.05,.04,.6,.97,.5,.5,.5,.9,.97,.5,.9,.5,.9,.5,.5,.7,.5,.5,.5,.97,.5,.97,.5], Q = [.5,.5,.82,.5,.3,.45,.5,.97,.5,.5,.8,.9,.05,.5,.5,.5,.5,.95,.5,.5,.5,.5,.97,.5];
const SAMPLES = [["Sad songs for a rainy evening", R, "Balcony, 6pm"], ["Something loud for the mehndi", P, "Mehndi Wali Raat"], ["Peaceful spiritual music at night", Q, "Raat Ki Dargah"]];
export function Landing() {
  const { state } = useAuth(); const [pick, setPick] = useState(0), [text, setText] = useState(SAMPLES[0][0]), [live, setLive] = useState(null), [busy, setBusy] = useState(false), [error, setError] = useState(""), [playing, setPlaying] = useState(null); const audio = useRef(null); useTitle("");
  useEffect(() => { const a = new Audio(); audio.current = a; a.onended = () => setPlaying(null); a.onerror = () => { if (a.src) { setPlaying(null); setError("That song couldn't be played. Try another."); } }; return () => a.pause(); }, []);
  if (state === "in") return <Navigate to="/home" replace />;
  const find = async (q) => { if (!q.trim()) return; audio.current.pause(); setPlaying(null); setBusy(true); setError(""); try { setLive({ q: q.trim(), ...(await post("/public/mood", { query: q.trim() })) }); } catch (e) { setLive(null); setError(e.message); } finally { setBusy(false); } };
  const sample = (k) => { setPick(k); setText(SAMPLES[k][0]); find(SAMPLES[k][0]); };
  const play = (r) => { const a = audio.current; if (playing === r.url) { a.pause(); setPlaying(null); return; } a.src = API + r.url; a.play().then(() => setPlaying(r.url), () => setPlaying(null)); };
  return (
    <div className="landing">
      <header><span className="logo"><img src="/icon.svg" alt="" width="30" height="30" /><span>{APP_NAME}</span></span><div className="actions"><Link className="btn quiet" to="/login">Sign in</Link><Link className="btn" to="/register">Create account</Link></div></header>
      <main>
        <div className="hero"><div><h1>Say how it should feel. Hear what fits.</h1><p>Describe a mood in your own words. No account needed to try it.</p>
          <form className="try" role="search" onSubmit={(e) => { e.preventDefault(); setPick(-1); find(text); }}><input value={text} onChange={(e) => setText(e.target.value)} aria-label="Describe a mood" maxLength={200} /><button className="btn" disabled={busy}>{busy ? "Listening" : "Find music"}</button></form>
          {error && <p className="form-error" role="alert">{error}</p>}
          {live ? <ul className="try-results" aria-live="polite">{live.results.map((r) => <li key={r.url}><button onClick={() => play(r)} aria-label={`${playing === r.url ? "Pause" : "Play"} ${r.title}`}><Print vector={r.vector} />{playing === r.url ? <Pause fill="currentColor" /> : <Play fill="currentColor" />}</button><span><b>{r.title}</b><small>{r.artist}</small></span><em>{Math.max(0, Math.round(r.match * 100))}% match</em></li>)}<li className="more-link"><Link to="/register">Create a free account to hear the rest</Link></li></ul>
            : <ul className="samples">{SAMPLES.map(([t], k) => <li key={t}><button aria-pressed={k === pick} onClick={() => sample(k)}>{t}</button></li>)}</ul>}</div>
          <figure><Print vector={live ? live.vector : SAMPLES[Math.max(0, pick)][1]} label={live ? `The pattern of your words: ${live.q}` : `Sound print of ${SAMPLES[Math.max(0, pick)][2]}`} /><figcaption>{live ? <>This is what "{live.q}" looks like to {APP_NAME}. Songs with a similar shape fit it.</> : <>The sound print of {SAMPLES[Math.max(0, pick)][2]}.</>}</figcaption></figure></div>
        <div className="plain"><section><h2>Every song has a print</h2><p>Each petal is one quality: how sad, how fast, how acoustic, how much it belongs at a party. Songs that sound alike look alike.</p></section><section><h2>Listen with friends</h2><p>Open a room, share the code and hear the same song together. Vote for what plays next, build playlists as a group and send songs in chat.</p></section><section><h2>Priced in rupees</h2><p>Listening is free. The student plan is Rs 99 a month and raises your limits. Payments are in demo mode for now.</p></section><section><h2>Yours to upload</h2><p>Add your own recordings, keep them private or share them, and people find them by how they feel.</p></section></div>
      </main>
    </div>
  );
}

const Frame = ({ title, children, lede }) => { useTitle(title); return <div className="entry"><Link to="/" className="logo"><img src="/icon.svg" alt="" width="30" height="30" /><span>{APP_NAME}</span></Link><main><h1>{title}</h1>{lede && <p className="lede">{lede}</p>}{children}</main></div>; };
function useForm(send) { const [error, setError] = useState(""), [busy, setBusy] = useState(false); return { error, busy, submit: async (e) => { e.preventDefault(); setBusy(true); setError(""); try { await send(Object.fromEntries(new FormData(e.target))); } catch (x) { setError(x.message); } finally { setBusy(false); } } }; }
const Err = ({ text }) => text ? <p className="form-error" role="alert">{text}</p> : null;

export function Login() {
  const { enter, state } = useAuth(), nav = useNavigate(), loc = useLocation(); const f = useForm(async (d) => { const r = await post("/auth/login", d); await enter(r.token); nav(loc.state?.from || "/home", { replace: true }); });
  if (state === "in" && !f.busy) return <Navigate to={loc.state?.from || "/home"} replace />;
  return <Frame title="Sign in"><form onSubmit={f.submit}><Field label="Username"><input name="username" autoComplete="username" autoCapitalize="none" required autoFocus /></Field><Field label="Password"><input name="password" type="password" autoComplete="current-password" required /></Field><Err text={f.error} /><button className="btn" disabled={f.busy}>{f.busy ? "Signing in" : "Sign in"}</button></form><p><Link to="/forgot">Forgot your password?</Link></p><p>New here? <Link to="/register">Create an account</Link></p></Frame>;
}
function Code({ code, next }) { return <><p className="code" aria-label="Recovery code">{code}</p><p>This code is the only way back in if you forget your password. It's shown once and works once.</p><div className="actions"><button className="btn quiet" onClick={() => navigator.clipboard?.writeText(code)}>Copy code</button><button className="btn" onClick={next}>I've saved it</button></div></>; }
export function Register() {
  const { enter } = useAuth(), nav = useNavigate(); const [done, setDone] = useState(null), [free, setFree] = useState(null);
  const check = async (e) => { const n = e.target.value.trim(); if (n.length < 3) return setFree(null); try { const r = await api(`/auth/username?name=${encodeURIComponent(n)}`); setFree(r.available ? `@${r.username} is free` : `@${r.username} is taken`); } catch (x) { setFree(x.message); } };
  const f = useForm(async (d) => { if (d.password !== d.again) throw new Error("The two passwords don't match."); setDone(await post("/auth/register", { username: d.username, display: d.display, password: d.password })); });
  if (done) return <Frame title="Save your recovery code"><Code code={done.recoveryCode} next={async () => { await enter(done.token); nav("/home", { replace: true }); }} /></Frame>;
  return <Frame title="Create your account"><form onSubmit={f.submit}><Field label="Username" hint={<span aria-live="polite">{free || "3 to 24 letters, numbers, dots or underscores"}</span>}><input name="username" autoComplete="username" autoCapitalize="none" minLength={3} maxLength={24} required autoFocus onBlur={check} /></Field><Field label="Display name"><input name="display" maxLength={40} autoComplete="name" /></Field><Field label="Password" hint="At least 8 characters"><input name="password" type="password" minLength={8} autoComplete="new-password" required /></Field><Field label="Password again"><input name="again" type="password" autoComplete="new-password" required /></Field><Err text={f.error} /><button className="btn" disabled={f.busy}>{f.busy ? "Creating account" : "Create account"}</button></form><p>Already have one? <Link to="/login">Sign in</Link></p></Frame>;
}
export function Forgot() {
  const { enter } = useAuth(), nav = useNavigate(); const [done, setDone] = useState(null); const f = useForm(async (d) => setDone(await post("/auth/reset", d)));
  if (done) return <Frame title="Password changed"><p className="lede">Your other devices were signed out. Here is your new recovery code.</p><Code code={done.recoveryCode} next={async () => { await enter(done.token); nav("/home", { replace: true }); }} /></Frame>;
  return <Frame title="Reset your password" lede="Use the recovery code you were given when you signed up."><form onSubmit={f.submit}><Field label="Username"><input name="username" autoCapitalize="none" autoComplete="username" required /></Field><Field label="Recovery code"><input name="recoveryCode" placeholder="XXXX-XXXX-XXXX-XXXX" required autoComplete="off" /></Field><Field label="New password" hint="At least 8 characters"><input name="password" type="password" minLength={8} autoComplete="new-password" required /></Field><Err text={f.error} /><button className="btn" disabled={f.busy}>Change password</button></form><p>No code? An admin can't see your password or reset it, so you'd need a new account.</p><p><Link to="/login">Back to sign in</Link></p></Frame>;
}
