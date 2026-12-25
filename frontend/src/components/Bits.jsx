import { Link } from "react-router-dom";
import { API } from "../services/api";

export const Loading = ({ what = "Loading" }) => <div className="loading" role="status"><span className="spin" aria-hidden="true" />{what}</div>;
export function Problem({ error, retry }) {
  return <div className="note bad" role="alert"><p>{error?.message || "Something went wrong."}</p>{retry && <button className="btn quiet" onClick={retry}>Try again</button>}</div>;
}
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
