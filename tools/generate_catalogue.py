#!/usr/bin/env python3
"""Composes and renders SOUNDWAVE's demonstration catalogue.

Every track is original: notes are chosen by the code below and the sound is synthesized
from sine waves, plucked strings and noise. No samples and no existing melodies are used, so
the files are free to stream. Artist names are invented.
Writes backend/seed/audio/<n>.mp3 and backend/seed/catalogue.csv. Needs numpy and ffmpeg.
"""
import csv, pathlib, subprocess, sys
import numpy as np

SR = 32000
ROOT = pathlib.Path(__file__).resolve().parent.parent / "backend/seed"
ATTR = "happy sad calm romantic energetic intense nostalgic spiritual fast danceable acoustic instrumental electronic bright dark dreamy workout night rainy focus party travel south_asian retro".split()
SCALES = dict(major=[0,2,4,5,7,9,11], minor=[0,2,3,5,7,8,10], dorian=[0,2,3,5,7,9,10], bhairav=[0,1,4,5,7,8,11], pahadi=[0,2,4,7,9], phrygian=[0,1,3,5,7,8,10], lydian=[0,2,4,6,7,9,11])

# style -> (scale choices, bpm range, instruments)
STYLES = {
 "sad_acoustic": ("minor", 66, "pluck pad"), "folk": ("pahadi", 92, "pluck drone hand"), "qawwali": ("bhairav", 104, "drone lead hand clap"),
 "bhangra": ("pahadi", 148, "dhol lead bass clap"), "synthwave": ("minor", 108, "arp bass drums pad"), "ambient": ("lydian", 58, "pad bell"),
 "lofi": ("dorian", 78, "keys bass softdrums vinyl"), "rock": ("minor", 138, "dist bass drums"), "metal": ("phrygian", 164, "dist dist2 bass drums"),
 "edm": ("minor", 128, "arp bass four pad lead"), "house": ("dorian", 122, "keys bass four"), "piano": ("major", 72, "keys"), "ghazal": ("bhairav", 74, "keys drone lead softhand"),
 "indie": ("major", 112, "pluck bass softdrums"), "retro_pop": ("major", 118, "keys bass drums lead"), "rain": ("minor", 64, "keys rain pad"), "hiphop": ("minor", 90, "keys bass drums"),
}

def env(n, a, d):
    t = np.arange(n) / SR
    return np.minimum(1, t / max(a, 1e-4)) * np.exp(-t / d)
def osc(f, n, kind="sine"):
    ph = 2 * np.pi * f * np.arange(n) / SR
    if kind == "sine": return np.sin(ph)
    out = np.zeros(n)
    for h in range(1, 14):                                  # band-limited saw / square
        if f * h > SR * .45: break
        if kind == "saw": out += np.sin(ph * h) / h
        elif h % 2: out += np.sin(ph * h) / h
    return out * .6
def pluck(f, n, rng):                                       # Karplus-Strong string
    p = max(2, int(SR / f)); buf = rng.uniform(-1, 1, p); buf = np.convolve(buf, [.25, .5, .25], "same")
    out = np.empty(n)
    reps = n // p + 1
    for i in range(reps):
        a = i * p; b = min(n, a + p)
        if a >= n: break
        out[a:b] = buf[:b - a]
        buf = .497 * (buf + np.roll(buf, 1))
    return out
def drum(kind, rng):
    if kind == "kick": n = SR // 4; t = np.arange(n) / SR; return np.sin(2 * np.pi * (45 * t + 9 * (1 - np.exp(-t * 28)))) * np.exp(-t * 13)
    if kind == "snare": n = SR // 5; return (rng.normal(0, .5, n) + .5 * osc(185, n)) * env(n, .001, .05)
    if kind == "hat": n = SR // 18; x = rng.normal(0, .5, n); return np.diff(x, prepend=0) * env(n, .001, .014)
    if kind == "clap": n = SR // 7; x = rng.normal(0, .5, n); return np.diff(x, prepend=0) * (env(n, .001, .03))
    if kind == "dholL": n = SR // 3; t = np.arange(n) / SR; return np.sin(2 * np.pi * (78 * t + 4 * (1 - np.exp(-t * 20)))) * np.exp(-t * 9)
    n = SR // 9; return osc(330, n) * env(n, .001, .03) + .3 * rng.normal(0, .5, n) * env(n, .001, .012)   # dholR / tabla
def midi(m): return 440 * 2 ** ((m - 69) / 12)

def render(seed, style, bars_seconds):
    rng = np.random.default_rng(seed); scale, bpm, inst = STYLES[style]
    bpm = int(bpm * rng.uniform(.95, 1.06)); inst = inst.split(); sc = SCALES[scale]
    beat = 60 / bpm; bars = max(8, round(bars_seconds / (beat * 4) / 4) * 4); total = int((bars * 4 * beat + 2.5) * SR)
    L, R = np.zeros(total), np.zeros(total); root = int(rng.integers(45, 53))
    def note(deg, octv=0): return midi(root + 12 * (octv + deg // len(sc)) + sc[deg % len(sc)])
    def put(sig, at, g=1., pan=0.):
        i = int(at * SR); e = min(total, i + len(sig))
        if i < total: L[i:e] += sig[:e - i] * g * (1 - max(0, pan)); R[i:e] += sig[:e - i] * g * (1 + min(0, pan))
    prog = [[0, 5, 3, 4], [0, 3, 5, 4], [5, 3, 0, 4], [0, 4, 5, 3], [0, 2, 3, 4]][int(rng.integers(5))]
    motif = [int(x) for x in rng.integers(0, len(sc) + 2, 8)]; gaps = rng.random(8) < .35
    n16 = beat / 4; D = {k: drum(k, rng) for k in ("kick", "snare", "hat", "clap", "dholL", "dholR")}
    for b in range(bars):
        t0 = b * 4 * beat; ch = prog[b % 4]; full = 2 <= b < bars - 1; tri = [ch, ch + 2, ch + 4]
        if "pad" in inst:
            n = int(4.6 * beat * SR); e = np.sin(np.pi * np.linspace(0, 1, n)) ** .6
            for i, d in enumerate(tri): put((osc(note(d, 1), n) + .4 * osc(note(d, 1) * 1.004, n, "saw") * .3) * e, t0, .09, (i - 1) * .5)
        if "drone" in inst:
            n = int(4.4 * beat * SR); e = np.sin(np.pi * np.linspace(0, 1, n)) ** .3
            put((osc(note(0), n, "saw") * .5 + osc(note(4), n)) * e, t0, .07)
        if "keys" in inst:
            for q, d in ((0, 0), (1.5, 1), (2, 2), (3, 1)):
                f = note(tri[d], 1); n = int(1.8 * beat * SR); put((osc(f, n) + .35 * osc(2 * f, n) + .12 * osc(3 * f, n)) * env(n, .004, .5), t0 + q * beat, .17, .25 * (d - 1))
        if "pluck" in inst:
            pat = [0, 2, 1, 2, 0, 2, 1, 2] if bpm < 100 else [0, 1, 2, 1, 2, 1, 0, 2]
            for i, d in enumerate(pat): put(pluck(note(tri[d], 1), int(1.4 * SR), rng), t0 + i * beat / 2, .26, .3 if i % 2 else -.3)
        if "arp" in inst:
            for i in range(16): n = int(n16 * 1.5 * SR); put(osc(note(tri[i % 3], 1 + (i // 3) % 2), n, "square") * env(n, .002, .09), t0 + i * n16, .1, .5 * np.sin(i))
        if "bass" in inst:
            for q in ((0, 1.5, 2, 3.5) if bpm < 125 else np.arange(0, 4, .5)):
                n = int(beat * .8 * SR); f = note(ch, -1); put((osc(f, n) + .3 * osc(f, n, "saw")) * env(n, .004, .28), t0 + q * beat, .3 if full else .15)
        for k, oct_ in (("dist", 0), ("dist2", -1)):
            if k in inst:
                for q in np.arange(0, 4, .5):
                    n = int(beat * .48 * SR); f = note(ch, oct_); put(np.tanh(5 * (osc(f, n, "saw") + osc(f * 1.5, n, "saw"))) * env(n, .003, .22), t0 + q * beat, .15, .5 if k == "dist" else -.5)
        if "lead" in inst or "bell" in inst or style in ("piano", "rain", "indie", "sad_acoustic", "rock"):
            if b % 4 != 3 or full:
                for i in range(8):
                    if gaps[i] and b % 2 == 0: continue
                    d = motif[(i + (b % 2) * 3) % 8] + (ch if b % 4 == 2 else 0); n = int(beat * (1.4 if bpm < 90 else .7) * SR); f = note(d, 2); t = np.arange(n) / SR
                    vib = np.sin(2 * np.pi * f * t + 1.6 * np.sin(2 * np.pi * 5.2 * t) * np.minimum(1, t * 3))
                    w = vib + (.35 * osc(2 * f, n) if "lead" in inst else .1 * osc(3 * f, n)); put(w * env(n, .02 if "lead" in inst else .004, .4), t0 + i * beat / 2, .1, .2)
        if full:
            if "drums" in inst or "softdrums" in inst:
                g = .45 if "softdrums" in inst else .8
                for q in (0, 2, 2.5) if bpm < 125 else (0, 1.5, 2): put(D["kick"], t0 + q * beat, g)
                for q in (1, 3): put(D["snare"], t0 + q * beat, g * .5)
                for i in range(8): put(D["hat"], t0 + i * beat / 2, g * .35, .3)
            if "four" in inst:
                for q in range(4): put(D["kick"], t0 + q * beat, .85); put(D["hat"], t0 + (q + .5) * beat, .4, .2)
                for q in (1, 3): put(D["clap"], t0 + q * beat, .5)
            if "dhol" in inst:
                for i, c in enumerate("L.RRL.R.L.RRLRR."): 
                    if c != ".": put(D["dhol" + c], t0 + i * n16, .75 if c == "L" else .4, -.2 if c == "L" else .3)
            if "hand" in inst or "softhand" in inst:
                g = .5 if "hand" in inst else .26
                for i, c in enumerate("L..RR.R.L..RR.R." ): 
                    if c != ".": put(D["dhol" + c], t0 + i * n16, g if c == "L" else g * .6)
            if "clap" in inst:
                for q in (1, 3): put(D["clap"], t0 + q * beat, .4)
    if "rain" in inst or "vinyl" in inst:
        x = rng.normal(0, 1, total); x = np.convolve(x, np.ones(5) / 5, "same"); put(x, 0, .035 if "rain" in inst else .008)
    for ch_ in (L, R):                                       # two quick echoes stand in for a room
        for d, g in ((.031, .25), (.083, .18), (.19, .12) if bpm < 100 else (.12, .08)):
            k = int(d * SR); ch_[k:] += g * ch_[:-k]
    x = np.stack([L, R], 1); f = int(2 * SR); x[-f:] *= np.linspace(1, 0, f)[:, None]
    loud = {"ambient": .3, "piano": .45, "rain": .35}.get(style, .8)
    return np.tanh(x / np.percentile(np.abs(x), 99.7) * loud), bpm

A = lambda **k: k
# title, artist, album, genre, language label, year, style, attributes, moods, description
G = {
 "sad_acoustic": A(sad=.92, happy=.08, calm=.85, acoustic=.95, electronic=.08, energetic=.15, intense=.12, fast=.12, dark=.55, bright=.2, instrumental=.95),
 "folk": A(acoustic=.95, electronic=.05, calm=.62, happy=.62, south_asian=.9, travel=.7, bright=.7, energetic=.45, instrumental=.95, nostalgic=.6),
 "qawwali": A(spiritual=.97, south_asian=.97, acoustic=.8, calm=.55, energetic=.55, intense=.45, instrumental=.9, electronic=.05, night=.6),
 "bhangra": A(happy=.95, energetic=.97, danceable=.97, party=.97, south_asian=.97, fast=.9, calm=.04, sad=.05, bright=.9, instrumental=.9, workout=.7),
 "synthwave": A(electronic=.97, retro=.93, nostalgic=.75, night=.85, energetic=.65, dark=.55, acoustic=.03, instrumental=.95, travel=.6, danceable=.62),
 "ambient": A(calm=.98, dreamy=.97, energetic=.03, intense=.03, fast=.03, instrumental=.98, focus=.7, electronic=.72, night=.65, danceable=.04),
 "lofi": A(calm=.88, focus=.95, instrumental=.95, dreamy=.68, energetic=.2, electronic=.62, fast=.15, night=.65, rainy=.6, intense=.06),
 "rock": A(energetic=.92, intense=.82, calm=.06, fast=.8, electronic=.3, acoustic=.25, workout=.75, instrumental=.9),
 "metal": A(intense=.98, energetic=.97, dark=.88, calm=.02, fast=.95, workout=.92, happy=.15, instrumental=.9, bright=.1, romantic=.03),
 "edm": A(electronic=.98, energetic=.97, danceable=.93, party=.92, workout=.9, fast=.85, calm=.03, happy=.72, acoustic=.02, instrumental=.9),
 "house": A(electronic=.93, danceable=.95, party=.85, energetic=.8, happy=.7, night=.65, calm=.15, acoustic=.05, instrumental=.9),
 "piano": A(calm=.92, romantic=.72, acoustic=.85, instrumental=.98, energetic=.08, electronic=.06, fast=.1, focus=.68, intense=.05),
 "ghazal": A(romantic=.92, south_asian=.96, sad=.7, calm=.88, acoustic=.85, retro=.75, nostalgic=.8, happy=.2, energetic=.12, instrumental=.9, night=.7),
 "indie": A(happy=.72, acoustic=.75, calm=.6, bright=.78, energetic=.5, travel=.68, electronic=.25, instrumental=.9, sad=.25),
 "retro_pop": A(retro=.96, nostalgic=.85, happy=.9, danceable=.78, energetic=.7, bright=.88, sad=.08, calm=.3, instrumental=.9),
 "rain": A(rainy=.98, calm=.94, sad=.7, dreamy=.65, energetic=.05, instrumental=.96, intense=.04, acoustic=.7, night=.6, fast=.05),
 "hiphop": A(energetic=.7, danceable=.75, electronic=.72, dark=.6, intense=.55, calm=.25, instrumental=.9, night=.62),
}
T = [
 ("Khali Kursi","Mehr Anwari","Letters Not Sent","Acoustic","sad_acoustic",2024,{},"sad,calm","A slow guitar piece about an empty chair at the dinner table."),
 ("Platform Number Three","Mehr Anwari","Letters Not Sent","Acoustic","sad_acoustic",2024,A(nostalgic=.85,travel=.6),"sad,nostalgic","Waiting for a train that already left. Soft plucked strings."),
 ("Aakhri Khat","Mehr Anwari","Letters Not Sent","Acoustic","sad_acoustic",2025,A(romantic=.8,south_asian=.75),"sad,romantic","The last letter, never posted."),
 ("Hunza Morning","The Karakoram Letters","High Road","Folk","folk",2023,A(calm=.75),"calm,happy","Rabab-style plucks over a slow drone, first light on the peaks."),
 ("Apricot Season","The Karakoram Letters","High Road","Folk","folk",2023,A(happy=.85,energetic=.6),"happy,travel","A walking tune for orchard season."),
 ("Khunjerab","The Karakoram Letters","High Road","Folk","folk",2023,A(energetic=.68,travel=.96),"travel","Long road, thin air, steady drum."),
 ("Dam Dam","Noor-e-Sehr Ensemble","Shab","Qawwali","qawwali",2022,A(energetic=.78,intense=.62,calm=.35),"spiritual,energetic","Hand drum and claps build around a held note."),
 ("Raat Ki Dargah","Noor-e-Sehr Ensemble","Shab","Qawwali","qawwali",2022,A(calm=.82,energetic=.3,night=.95),"spiritual,calm","A quiet shrine courtyard after midnight."),
 ("Wajd","Noor-e-Sehr Ensemble","Shab","Qawwali","qawwali",2022,A(intense=.7,energetic=.75),"spiritual,intense","The turning point where the rhythm takes over."),
 ("Mehndi Wali Raat","Dhol Junction","Shor","Bhangra","bhangra",2025,A(romantic=.6),"party,happy","Full dhol for the busiest night of the wedding."),
 ("Lahore Lahore","Dhol Junction","Shor","Bhangra","bhangra",2025,{},"party,energetic","Fast, loud and proud of it."),
 ("Baraat Traffic","Dhol Junction","Shor","Bhangra","bhangra",2025,A(travel=.65),"party,happy","The whole street has stopped anyway. Dance."),
 ("Clifton 1986","Neon Rickshaw","Midnight Meter","Synthwave","synthwave",2024,A(retro=.98),"nostalgic,night","Sea wind, neon signs, an imagined eighties Karachi."),
 ("Meter Down","Neon Rickshaw","Midnight Meter","Synthwave","synthwave",2024,A(energetic=.78,fast=.7),"night,energetic","Arpeggios for an empty road at 3am."),
 ("Last Petrol Pump","Neon Rickshaw","Midnight Meter","Synthwave","synthwave",2024,A(sad=.6,travel=.88),"night,travel","Somewhere on the motorway, still two hours out."),
 ("Glacier Sleep","Saif ul Malook","Still Water","Ambient","ambient",2023,{},"calm,dreamy","Wide pads and small bells that barely move."),
 ("Lake Under Stars","Saif ul Malook","Still Water","Ambient","ambient",2023,A(night=.95,spiritual=.65),"dreamy,night","Night air over still water."),
 ("Slow Orbit","Saif ul Malook","Still Water","Ambient","ambient",2023,A(focus=.85),"calm,focus","Weightless, patient, good for reading."),
 ("Hostel Desk Lamp","Chai & Tape","Finals Week","Lo-fi","lofi",2025,{},"focus,calm","Warm keys and a soft beat for one more chapter."),
 ("Third Cup","Chai & Tape","Finals Week","Lo-fi","lofi",2025,A(happy=.65),"focus,calm","The chai is cold. The assignment is nearly done."),
 ("Library Closes at Ten","Chai & Tape","Finals Week","Lo-fi","lofi",2025,A(night=.9,nostalgic=.68),"focus,night","Dusty chords for the last hour of revision."),
 ("Load Shedding","Anaar Kali Riot","Voltage","Rock","rock",2024,A(dark=.65),"energetic,intense","Distorted guitars for when the lights go out."),
 ("Overpass","Anaar Kali Riot","Voltage","Rock","rock",2024,A(happy=.6,bright=.6,travel=.7),"energetic","Windows down, fifth gear."),
 ("Iron Bazaar","Anaar Kali Riot","Voltage","Metal","metal",2024,{},"intense,workout","Heavy, fast and unfriendly. For the last set."),
 ("Deadlift","Anaar Kali Riot","Voltage","Metal","metal",2024,A(workout=.98),"intense,workout","One riff, no rest."),
 ("Beat the Clock","PULSE 92","Cardio","EDM","edm",2025,A(workout=.98),"workout,energetic","Four on the floor at running pace."),
 ("Gaddafi Lights","PULSE 92","Cardio","EDM","edm",2025,A(party=.98,happy=.88),"party,energetic","Stadium-sized drop."),
 ("Rooftop After Eid","PULSE 92","Cardio","House","house",2025,A(happy=.88,south_asian=.6),"party,happy","Deep keys, easy groove, everyone still here."),
 ("Kal Phir Milenge","Zeb & the Quiet Hours","Slow Letters","Piano","piano",2022,A(romantic=.9,happy=.6),"romantic,calm","We will meet again tomorrow. Solo keys."),
 ("Paper Boats","Zeb & the Quiet Hours","Slow Letters","Piano","piano",2022,A(nostalgic=.92,sad=.6),"nostalgic,calm","A childhood street after rain."),
 ("Barish Ki Khushboo","Zeb & the Quiet Hours","Slow Letters","Piano","rain",2022,A(nostalgic=.7,south_asian=.65),"rainy,calm","The smell of the first monsoon rain. Keys and rainfall."),
 ("Balcony, 6pm","Zeb & the Quiet Hours","Slow Letters","Piano","rain",2022,A(sad=.88),"rainy,sad","Grey evening, nobody to call."),
 ("Shaam-e-Firaq","Ustad Haroon Baig","Purani Dilli Darwaza","Ghazal","ghazal",1998,A(sad=.88),"sad,romantic","An evening of separation, in an old style."),
 ("Chandni Raat","Ustad Haroon Baig","Purani Dilli Darwaza","Ghazal","ghazal",1998,A(sad=.4,romantic=.97,happy=.5),"romantic,night","Moonlight, harmonium-like keys, a slow tabla."),
 ("Kite String","Basant Avenue","Rooftops","Indie","indie",2024,A(happy=.86,south_asian=.7),"happy,travel","Spring wind over the old city."),
 ("Two Seats, One Bike","Basant Avenue","Rooftops","Indie","indie",2024,A(romantic=.78),"romantic,happy","Holding on for the speed breakers."),
 ("Quiet Boulevard","Basant Avenue","Rooftops","Indie","indie",2024,A(calm=.86,energetic=.25,south_asian=.82,intense=.08),"calm,happy","Peaceful Sunday, shops still shut."),
 ("PTV Goodnight","Basant Avenue","Rooftops","Retro Pop","retro_pop",2024,{},"nostalgic,happy","A made-up theme from a television childhood."),
 ("Cassette Side B","Basant Avenue","Rooftops","Retro Pop","retro_pop",2024,A(south_asian=.62),"nostalgic,happy","Rewind with a pencil."),
 ("Signal Free","Gulshan Block 7","Corner Shop","Hip-Hop","hiphop",2025,{},"night,energetic","Head-nod drums and a lonely keyboard."),
]

def main():
    (ROOT / "audio").mkdir(parents=True, exist_ok=True); rows = []
    for i, (title, artist, album, genre, style, year, extra, moods, desc) in enumerate(T, 1):
        out = ROOT / "audio" / f"{i:03d}.mp3"
        x, bpm = render(1000 + i, style, 46 + (i * 7) % 24)
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "2", "-i", "-", "-map_metadata", "-1", "-b:a", "80k", str(out)], input=x.astype("<f4").tobytes(), check=True)
        a = {**G[style], **extra}; assert set(a) <= set(ATTR)
        rows.append([out.name, title, artist, album, genre, "Instrumental", year, bpm, moods, desc] + [a.get(k, .5) for k in ATTR])
        print(i, title, f"{len(x)/SR:.0f}s", bpm, "bpm", flush=True)
    with open(ROOT / "catalogue.csv", "w", newline="") as f:
        w = csv.writer(f); w.writerow("file title artist album genre language year bpm moods description".split() + ATTR); w.writerows(rows)
main()
