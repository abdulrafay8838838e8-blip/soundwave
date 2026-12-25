import { useState } from "react";
import { Link, Navigate, useLocation, useNavigate } from "react-router-dom";
import { api, APP_NAME, post } from "../services/api";
import { useAuth } from "../context/Auth";
import { useTitle } from "../hooks/useApi";
import { Field } from "../components/Bits";
import Print from "../components/Print";

// Real values from the demo catalogue, so the landing page shows what the product actually makes.
const R = [.5,.88,.94,.5,.05,.04,.5,.5,.05,.5,.7,.96,.5,.5,.5,.65,.5,.6,.98,.5,.5,.5,.5,.5], P = [.95,.05,.04,.6,.97,.5,.5,.5,.9,.97,.5,.9,.5,.9,.5,.5,.7,.5,.5,.5,.97,.5,.97,.5], Q = [.5,.5,.82,.5,.3,.45,.5,.97,.5,.5,.8,.9,.05,.5,.5,.5,.5,.95,.5,.5,.5,.5,.97,.5];
const SAMPLES = [["Sad songs for a rainy evening", R, "Balcony, 6pm"], ["Something loud for the mehndi", P, "Mehndi Wali Raat"], ["Peaceful spiritual music at night", Q, "Raat Ki Dargah"]];
export function Landing() {
  const { state } = useAuth(); const [i, setI] = useState(0); useTitle("");
  if (state === "in") return <Navigate to="/home" replace />;
  return (
    <div className="landing">
      <header><span className="logo"><img src="/icon.svg" alt="" width="30" height="30" /><span>{APP_NAME}</span></span><div className="actions"><Link className="btn quiet" to="/login">Sign in</Link><Link className="btn" to="/register">Create account</Link></div></header>
      <main>
        <div className="hero"><div><h1>Say how it should feel. Hear what fits.</h1><p>{APP_NAME} reads your words, turns them into a pattern and plays the songs whose patterns match. Try one:</p><ul>{SAMPLES.map(([t], k) => <li key={t}><button aria-pressed={k === i} onClick={() => setI(k)}>{t}</button></li>)}</ul></div>
          <figure><Print vector={SAMPLES[i][1]} label={`Sound print of ${SAMPLES[i][2]}`} /><figcaption>The sound print of {SAMPLES[i][2]}, a match for "{SAMPLES[i][0].toLowerCase()}".</figcaption></figure></div>
        <div className="plain"><section><h2>Every song has a print</h2><p>Each petal is one quality: how sad, how fast, how acoustic, how much it belongs at a party. Songs that sound alike look alike.</p></section><section><h2>Listen with friends</h2><p>Open a room, share the code and hear the same song at the same time. Build playlists together and send songs in chat.</p></section><section><h2>Priced in rupees</h2><p>Listening is free. The student plan is Rs 99 a month and raises your limits. Payments are in demo mode for now.</p></section></div>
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
