import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from "react";
import { X } from "lucide-react";

const Ui = createContext(null);
export const useUi = () => useContext(Ui);

export function Dialog({ title, onClose, children, wide }) {      // native <dialog>: focus trap and Esc come free
  const ref = useRef();
  useEffect(() => { const d = ref.current; d.showModal(); return () => d.close(); }, []);
  return (
    <dialog ref={ref} className={wide ? "dialog wide" : "dialog"} aria-label={title} onCancel={(e) => { e.preventDefault(); onClose(); }} onClick={(e) => e.target === ref.current && onClose()}>
      <div className="dialog-in"><header><h2>{title}</h2><button className="icon" onClick={onClose} aria-label="Close"><X /></button></header>{children}</div>
    </dialog>
  );
}

export function UiProvider({ children }) {
  const [toasts, setToasts] = useState([]);
  const [ask, setAsk] = useState(null);
  const say = useCallback((text, bad = false) => {
    const id = Math.random();
    setToasts((t) => [...t.slice(-2), { id, text, bad }]);
    setTimeout(() => setToasts((t) => t.filter((x) => x.id !== id)), bad ? 7000 : 3500);
  }, []);
  const fail = useCallback((e) => say(e.message || "Something went wrong. Try again.", true), [say]);
  const confirm = useCallback((o) => new Promise((done) => setAsk({ ...o, done })), []);
  const answer = (v) => { ask.done(v); setAsk(null); };
  const value = useMemo(() => ({ say, fail, confirm }), [say, fail, confirm]);
  return (
    <Ui.Provider value={value}>
      {children}
      {ask && <Dialog title={ask.title} onClose={() => answer(false)}><p>{ask.text}</p><div className="actions"><button className="btn quiet" onClick={() => answer(false)}>Keep it</button><button className="btn danger" onClick={() => answer(true)}>{ask.yes}</button></div></Dialog>}
      <div className="toasts" role="status" aria-live="polite">{toasts.map((t) => <div key={t.id} className={t.bad ? "toast bad" : "toast"}>{t.bad && <strong>Problem: </strong>}{t.text}</div>)}</div>
    </Ui.Provider>
  );
}
