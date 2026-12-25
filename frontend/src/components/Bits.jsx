import { Link } from "react-router-dom";
import { Lock } from "lucide-react";
import { API } from "../services/api";

export const Loading = ({ what = "Loading" }) => <div className="loading" role="status"><span className="spin" aria-hidden="true" />{what}</div>;
export function Problem({ error, retry }) {
  if (error?.code === "needs_structure") return <Locked name={error.structure} file={error.file} />;
  return <div className="note bad" role="alert"><p>{error?.message || "Something went wrong."}</p>{retry && <button className="btn quiet" onClick={retry}>Try again</button>}</div>;
}
// Shown where a feature is waiting for one of the team's own data structures.
export const Locked = ({ name, file, children }) => <div className="note locked"><Lock aria-hidden="true" /><p>{children || "This part isn't switched on yet."} <span>It needs the team's own {name} ({(file || "").split("/").pop()}).</span></p></div>;
export const Empty = ({ title, children }) => <div className="empty"><h3>{title}</h3><p>{children}</p></div>;
export function Load({ q, children, what }) {
  if (q.loading) return <Loading what={what} />;
  if (q.error && !q.data) return <Problem error={q.error} retry={q.reload} />;
  return children(q.data);
}
export function Avatar({ user, size = 40 }) {
  const s = { width: size, height: size, fontSize: size * 0.42 };
  if (user.avatar) return <img className="avatar" style={s} src={`${API}/users/${user.id}/avatar?v=${user.avatar}`} alt="" />;
  return <span className={`avatar tone${user.id % 5}`} style={s} aria-hidden="true">{(user.display || "?").trim()[0]?.toUpperCase()}</span>;
}
export const Person = ({ user, children }) => <div className="person"><Link to={`/u/${user.id}`}><Avatar user={user} /><span><b>{user.display}</b><small>@{user.username}{user.simulated ? " (test account)" : ""}</small></span></Link>{children}</div>;
export const Head = ({ title, children, lede }) => <header className="page-head"><div><h1>{title}</h1>{lede && <p>{lede}</p>}</div>{children && <div className="actions">{children}</div>}</header>;
export const Field = ({ label, hint, children }) => <label className="field"><span>{label}</span>{children}{hint && <small>{hint}</small>}</label>;
