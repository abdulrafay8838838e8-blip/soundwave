#!/usr/bin/env python3
"""Writes backend/seed/training.csv: a SYNTHETIC, reproducible training set.

Each row is a phrase and 24 attribute targets (0..1, 0.5 = not mentioned). Phrases are
assembled from a hand-written lexicon and sentence templates. This is demonstration data,
not real user queries; replace the CSV with collected, labelled queries to improve it.
"""
import csv, pathlib, random

ATTR = "happy sad calm romantic energetic intense nostalgic spiritual fast danceable acoustic instrumental electronic bright dark dreamy workout night rainy focus party travel south_asian retro".split()

# phrase group -> attributes it implies. Values are my own labels.
LEX = [
 ("happy|cheerful|joyful|feel good|upbeat|sunny|uplifting|fun|cheery|khushi|glad|smiling|positive", dict(happy=1, sad=0, bright=.9, dark=.1, energetic=.7)),
 ("sad|heartbroken|melancholic|melancholy|sorrowful|tearful|gloomy|depressing|udaas|dukhi|lonely|grief|crying|blue|tragic|painful|gham|heartbreak|breakup", dict(sad=1, happy=0, calm=.65, energetic=.2, bright=.15, dark=.7)),
 ("calm|peaceful|relaxing|soothing|gentle|soft|quiet|mellow|chill|serene|tranquil|sukoon|easygoing|laid back|slow|unwind|sleepy|bedtime|sleep", dict(calm=1, energetic=.08, intense=.05, fast=.12)),
 ("romantic|love|loving|lovers|romance|ishq|mohabbat|pyaar|intimate|affectionate|sweetheart|valentine|wedding|shaadi", dict(romantic=1, calm=.6)),
 ("energetic|high energy|lively|powerful|pumped|energizing|driving|explosive|hyped|josh", dict(energetic=1, calm=.05, fast=.85)),
 ("intense|aggressive|angry|heavy|hard|furious|rage|fierce|hardcore|epic", dict(intense=1, energetic=.9, calm=.02, dark=.65)),
 ("nostalgic|nostalgia|memories|childhood|bittersweet|wistful|yaadein|reminiscing|the old days|remember when", dict(nostalgic=1, retro=.75, sad=.6, calm=.65)),
 ("spiritual|sufi|qawwali|devotional|sacred|meditative|meditation|prayer|mystical|soulful|rooh", dict(spiritual=1, calm=.7, intense=.3)),
 ("fast|quick|rapid|uptempo|speedy|fast paced", dict(fast=1, energetic=.85, calm=.1)),
 ("danceable|dance|dancing|groovy|funky|bhangra|dhol|groove", dict(danceable=1, energetic=.85, happy=.8, party=.75)),
 ("acoustic|unplugged|guitar|soft instrumentation|strings|campfire|folk|fingerpicked|rabab", dict(acoustic=1, electronic=.03, calm=.72)),
 ("instrumental|no vocals|no lyrics|without lyrics|without vocals|without singing|wordless|background", dict(instrumental=1)),
 ("electronic|synth|edm|techno|house|computerised|electro|club beats|synthwave", dict(electronic=1, acoustic=.03, danceable=.7)),
 ("bright|warm|light|summery|summer|breezy|morning", dict(bright=1, dark=.05, happy=.75)),
 ("dark|moody|brooding|haunting|eerie|mysterious|sinister|shadowy", dict(dark=1, bright=.03, happy=.15)),
 ("dreamy|ethereal|floating|spacey|hazy|atmospheric|ambient|airy|cosmic", dict(dreamy=1, calm=.82, intense=.1)),
 ("gym|workout|working out|exercise|lifting|running|cardio|training|jogging|sweat", dict(workout=1, energetic=1, fast=.85, intense=.75, calm=.02)),
 ("night|late night|midnight|nighttime|raat|after dark|night drive|3am|stars", dict(night=1, bright=.2)),
 ("rainy|rain|monsoon|barish|raining|drizzle|storm|rainy evening|cloudy", dict(rainy=1, calm=.8, sad=.6)),
 ("study|focus|studying|concentrate|concentration|working|coding|homework|exam|reading|exams|assignments", dict(focus=1, calm=.8, instrumental=.8, intense=.05)),
 ("party|celebration|celebrate|friends over|festive|mehndi|dholki|club|eid", dict(party=1, happy=.92, energetic=.95, danceable=.95)),
 ("road trip|driving|travel|journey|long drive|highway|mountains|hunza|adventure|safar", dict(travel=1, bright=.7, energetic=.62)),
 ("pakistani|desi|urdu|punjabi|south asian|lahore|karachi|sindhi|pashto|coke studio style|eastern", dict(south_asian=1)),
 ("retro|vintage|old school|classic|eighties|80s|nineties|90s|oldies|golden era|seventies", dict(retro=1, nostalgic=.8)),
 ("indie", dict(acoustic=.72, electronic=.35, intense=.3)),
 ("lofi|lo fi", dict(calm=.95, focus=.9, instrumental=.9, electronic=.65, dreamy=.7, fast=.1)),
 ("rock", dict(energetic=.85, intense=.75, acoustic=.3)),
 ("ballad|ballads", dict(calm=.85, romantic=.8, fast=.08)),
 ("ghazal|ghazals", dict(south_asian=1, romantic=.85, sad=.7, calm=.88, acoustic=.85, retro=.7)),
 ("hip hop|rap", dict(energetic=.8, danceable=.75, electronic=.7)),
 ("hopeful|inspiring|motivational|motivating|encouraging|confident", dict(happy=.8, energetic=.8, bright=.85, sad=.1)),
]
NEG = {"happy","sad","calm","romantic","energetic","intense","nostalgic","spiritual","fast","danceable","acoustic","electronic","bright","dark","party"}
T1 = ["{a}","{a} songs","{a} music","i want {a} songs","play {a} music","give me something {a}","find {a} tracks","i need {a} music please","songs for {a}","music that sounds {a}","something {a} to listen to","i am in the mood for {a} music","put on some {a}","{a} vibes","play me a {a} song","i feel {a}","music that feels {a}"]
T2 = ["{a} {b} songs","{a} and {b} music","i want {a} songs for a {b} evening","play {a} {b} music","find {a} songs with {b} themes","something {a} but also {b}","{b} music that is {a}","give me {a} songs for {b}","{a} music for {b}","{a} tracks with a {b} feel","i want something {b} and {a}","{a} themes and {b} sound"]
T3 = ["{a} {b} songs for {c}","{a} and {b} music for {c}","i want {a} {b} {c} songs","find {a} music with {b} sound for {c}"]
TN = ["{a} songs without {b} melodies","{a} music but not {b}","{a} songs that are not {b}","{a} and not too {b}","{a} music without anything {b}","{a} tracks nothing {b}","{a} music without overly {b} melodies"]
TN1 = ["not {b}","nothing {b}","songs that are not {b}","no {b} music","i dont want {b} songs"]

def blend(groups):
    acc = {}
    for d, sign in groups:
        for k, v in d.items():
            acc.setdefault(k, []).append(v if sign else 1 - v)
    out = [0.5] * len(ATTR)
    for k, vs in acc.items():
        strong = max(vs, key=lambda v: abs(v - .5))
        out[ATTR.index(k)] = round(.7 * strong + .3 * sum(vs) / len(vs), 3)
    return out

# Ordinary words that say nothing about mood. Mixed in so unfamiliar words stay neutral.
FILLER = "table window people today tomorrow someone brother sister cousin tea coffee kitchen bus university campus house room friend family mother father teacher phone laptop water garden street city village thinking waiting sitting walking going coming cooking cleaning eating making talking getting having been with my new old little big first last next again always maybe because before after during around under over between week weekend friday sunday month year hour minute now later soon together alone everybody nobody somewhere tired bored ready happened finished started looking trying would could should must about into through same other another own".split()

def main():
    r = random.Random(2026)
    groups = [([p for p in ps.split("|")], d) for ps, d in LEX]
    rows = {}
    def put(text, target): rows.setdefault(text, target)
    for ps, d in groups:                       # every phrase appears in every simple frame
        for p in ps:
            for t in T1: put(t.format(a=p), blend([(d, True)]))
            main_attr = max(d, key=lambda k: abs(d[k] - .5))
            if main_attr in NEG:
                for t in TN1: put(t.format(b=p), blend([({main_attr: d[main_attr]}, False)]))
    def pick(n): return [(r.choice(ps), d) for ps, d in r.sample(groups, n)]
    for _ in range(9000):
        (a, da), (b, db) = pick(2); put(r.choice(T2).format(a=a, b=b), blend([(da, True), (db, True)]))
    for _ in range(3000):
        (a, da), (b, db), (c, dc) = pick(3); put(r.choice(T3).format(a=a, b=b, c=c), blend([(da, True), (db, True), (dc, True)]))
    for _ in range(3500):
        (a, da), (b, db) = pick(2); m = max(db, key=lambda k: abs(db[k] - .5))
        if m in NEG and m not in da: put(r.choice(TN).format(a=a, b=b), blend([(da, True), ({m: db[m]}, False)]))
    for t, v in r.sample(sorted(rows.items()), 9000):          # neutral-word augmentation
        words = t.split()
        for _ in range(r.randint(1, 4)): words.insert(r.choice([0, 0, len(words), len(words)]), r.choice(FILLER))
        put(" ".join(words), v)
    out = pathlib.Path(__file__).parent.parent / "backend/seed/training.csv"
    with open(out, "w", newline="") as f:
        w = csv.writer(f); w.writerow(["text"] + ATTR)
        for t, v in rows.items(): w.writerow([t] + v)
    print(len(rows), "rows ->", out)
main()
