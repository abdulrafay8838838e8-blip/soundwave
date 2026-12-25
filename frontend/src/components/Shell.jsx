import { useEffect, useState } from "react";
import { Link, NavLink, Outlet, useLocation } from "react-router-dom";
import { Compass, Home, Library, ListMusic, Menu, MessageCircle, Radio, Search, Settings, Shield, User, Users } from "lucide-react";
import { useAuth } from "../context/Auth";
import { useApi } from "../hooks/useApi";
import { APP_NAME } from "../services/api";
import PlayerBar from "./PlayerBar";
import { Avatar } from "./Bits";

const LINKS = [["/home", "Home", Home], ["/search", "Search", Search], ["/discover", "Discover", Compass], ["/library", "Your library", Library], ["/playlists", "Playlists", ListMusic], ["/messages", "Messages", MessageCircle], ["/friends", "Friends", Users], ["/rooms", "Listening rooms", Radio]];
export const Logo = () => <Link to="/home" className="logo"><img src="/icon.svg" alt="" width="30" height="30" /><span>{APP_NAME}</span></Link>;

export default function Shell() {
  const { me } = useAuth(); const [more, setMore] = useState(false); const loc = useLocation(); const { data: sync } = useApi("/sync", { poll: 3000 }); const news = (sync?.unread || 0) + (sync?.requests || 0);
  useEffect(() => { setMore(false); window.scrollTo(0, 0); document.getElementById("main")?.focus({ preventScroll: true }); }, [loc.pathname]);
  const badge = (to) => to === "/messages" && news > 0 && <span className="badge">{news}<span className="sr"> new</span></span>;
  const all = [...LINKS, [`/u/${me.id}`, "Profile", User], ["/settings", "Settings", Settings], ...(me.admin ? [["/admin", "Admin", Shield]] : [])];
  const nav = (items) => items.map(([to, t, I]) => <NavLink key={to} to={to}><I aria-hidden="true" /><span>{t}</span>{badge(to)}</NavLink>);
  return (
    <div className="shell">
      <a className="skip" href="#main">Skip to content</a>
      <aside><Logo /><nav aria-label="Main">{nav(all)}</nav><Link className="who" to={`/u/${me.id}`}><Avatar user={me} size={34} /><span>{me.display}</span></Link></aside>
      <div className="content">
        {sync?.mode === 1 && <p className="lock" role="status">Read-only right now. You can listen and browse, but changes are off.</p>}{sync?.mode === 2 && <p className="lock" role="status">{APP_NAME} is paused for everyone except admins.</p>}
        <main id="main" tabIndex={-1}><Outlet /></main>
      </div>
      <PlayerBar />
      <nav className="tabs" aria-label="Main">{nav([LINKS[0], LINKS[1], LINKS[3], LINKS[5]])}<button onClick={() => setMore(!more)} aria-expanded={more} className={more ? "active" : ""}><Menu aria-hidden="true" /><span>More</span></button></nav>
      {more && <nav className="more" aria-label="More pages">{nav(all.filter(([to]) => !["/home", "/search", "/library", "/messages"].includes(to)))}</nav>}
    </div>
  );
}
