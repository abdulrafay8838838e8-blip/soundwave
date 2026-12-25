import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import { BrowserRouter } from "react-router-dom";
import "@fontsource-variable/anybody/standard.css";
import "@fontsource-variable/figtree/wght.css";
import "./styles/base.css";
import "./styles/layout.css";
import "./styles/parts.css";
import { UiProvider } from "./context/Ui";
import { AuthProvider } from "./context/Auth";
import App from "./App";
createRoot(document.getElementById("root")).render(<StrictMode><BrowserRouter><UiProvider><AuthProvider><App /></AuthProvider></UiProvider></BrowserRouter></StrictMode>);

// Lets phones install the app and open it without a connection. Only the app's own files are kept.
if ("serviceWorker" in navigator && import.meta.env.PROD) window.addEventListener("load", () => navigator.serviceWorker.register("/sw.js").catch(() => {}));
