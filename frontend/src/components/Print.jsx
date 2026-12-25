import { memo } from "react";

// A sound print: one petal for each of a song's 24 values, longer when the value is higher.
// Songs that sound alike look alike, and a mood search gets a print of its own to compare with.
const GROUNDS = [["#3a2170", "#e9ddff", "#f2b84b"], ["#5b2a86", "#ffd9a0", "#ff9d76"], ["#20305f", "#cfe0ff", "#a78bfa"], ["#6a2148", "#ffd3dd", "#f2b84b"], ["#1f4a4d", "#d4f3e6", "#f2b84b"], ["#33303f", "#d9ccff", "#a78bfa"]];
function ground(v) {
  const g = (i) => (v[i] ?? 0.5) - 0.5;
  const s = [g(7) + g(17) * 0.6, g(0) + g(20), g(15) + g(1) * 0.5 + g(18) * 0.5, g(5) + g(16) * 0.6 + g(3) * 0.4, g(10) + g(21) * 0.5, g(12) + g(23) * 0.4 + g(19) * 0.4];
  return GROUNDS[s.indexOf(Math.max(...s))];
}
function Print({ vector, label, className = "", plain }) {
  const v = vector?.length === 24 ? vector : Array(24).fill(0.5);
  const [bg, light, warm] = ground(v);
  return (
    <svg viewBox="0 0 100 100" className={`print ${className}`} role={label ? "img" : undefined} aria-label={label} aria-hidden={label ? undefined : true}>
      {!plain && <rect width="100" height="100" fill={bg} />}
      <circle cx="50" cy="50" r="45" fill="none" stroke={light} strokeOpacity=".22" strokeWidth=".7" />
      {v.map((x, i) => {
        const len = 7 + 27 * x;
        return <path key={i} transform={`rotate(${i * 15} 50 50)`} d={`M50 41 C${50 - 2.6 - x * 2} ${41 - len * 0.55} 50 ${41 - len} 50 ${41 - len} C50 ${41 - len} ${50 + 2.6 + x * 2} ${41 - len * 0.55} 50 41Z`} fill={i % 2 ? light : warm} fillOpacity={0.35 + 0.65 * x} />;
      })}
      <circle cx="50" cy="50" r="6.5" fill={warm} /><circle cx="50" cy="50" r="2.6" fill={bg} />
    </svg>
  );
}
export default memo(Print);

export function Cover({ vector, art, label, className = "" }) {      // a playlist shows up to four of its songs
  if (art && art.length >= 4) return <span className={`cover quad ${className}`}>{art.slice(0, 4).map((v, i) => <Print key={i} vector={v} />)}</span>;
  return <span className={`cover ${className}`}><Print vector={vector || art?.[0]} label={label} /></span>;
}
