import { lazy, Suspense } from "react";
import { Navigate, Route, Routes, useLocation } from "react-router-dom";
import { useAuth } from "./context/Auth";
import { PlayerProvider } from "./context/Player";
import { RoomProvider } from "./context/Room";
import { SongMenuProvider } from "./components/Songs";
import { Loading, Problem } from "./components/Bits";
import Shell from "./components/Shell";
import { Forgot, Landing, Login, Register } from "./pages/Entry";
import { Album, Artist, Discover, Filtered, Genre, Home, Mood, Search, Song } from "./pages/Listen";
import { Library, Playlist, Playlists, Upload } from "./pages/Mine";
import { Friends, Messages, Profile, RoomPage, Rooms } from "./pages/People";
import { NotFound, Plans, Settings } from "./pages/Account";
const Admin = lazy(() => import("./pages/Admin"));

function Private() {
  const { state, error, refresh } = useAuth(), loc = useLocation();
  if (state === "loading") return <Loading what="Signing you in" />;
  if (state === "error") return <div className="entry"><main><Problem error={error} retry={refresh} /></main></div>;
  if (state === "out") return <Navigate to="/login" replace state={{ from: loc.pathname + loc.search }} />;
  return <Shell />;
}
const AdminOnly = () => (useAuth().me?.admin ? <Suspense fallback={<Loading />}><Admin /></Suspense> : <NotFound />);
export default function App() {
  return (
    <PlayerProvider><RoomProvider><SongMenuProvider><Routes>
      <Route path="/" element={<Landing />} /><Route path="/login" element={<Login />} /><Route path="/register" element={<Register />} /><Route path="/forgot" element={<Forgot />} />
      <Route element={<Private />}>
        <Route path="/home" element={<Home />} /><Route path="/search" element={<Search />} /><Route path="/discover" element={<Discover />} /><Route path="/mood/:key" element={<Mood />} /><Route path="/genre/:id" element={<Genre />} /><Route path="/songs" element={<Filtered />} />
        <Route path="/song/:id" element={<Song />} /><Route path="/album/:id" element={<Album />} /><Route path="/artist/:id" element={<Artist />} /><Route path="/library/:tab?" element={<Library />} /><Route path="/upload" element={<Upload />} /><Route path="/playlists" element={<Playlists />} /><Route path="/playlist/:id" element={<Playlist />} />
        <Route path="/messages/:id?" element={<Messages />} /><Route path="/friends" element={<Friends />} /><Route path="/u/:id" element={<Profile />} /><Route path="/rooms" element={<Rooms />} /><Route path="/rooms/:code" element={<RoomPage />} />
        <Route path="/settings" element={<Settings />} /><Route path="/plans" element={<Plans />} /><Route path="/admin/:tab?" element={<AdminOnly />} /><Route path="*" element={<NotFound />} />
      </Route>
    </Routes></SongMenuProvider></RoomProvider></PlayerProvider>
  );
}
