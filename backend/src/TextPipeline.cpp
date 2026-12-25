#include "embedding/TextPipeline.h"
#include <cmath>
#include <map>

namespace sw {

std::string TextPipeline::normalize(const std::string& raw) {
    std::string o;
    for (size_t i = 0; i < raw.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c >= 'A' && c <= 'Z')
            o += static_cast<char>(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            o += static_cast<char>(c);
        else if (c == '\'')
            continue;  // don't -> dont
        else if (c >= 0x80)
            o += static_cast<char>(c);  // keep Urdu script intact
        else if (c == '.' || c == ',' || c == ';' || c == '!' || c == '?')
            o += " . ";
        else
            o += ' ';
    }
    return o;
}

bool TextPipeline::isStopword(const std::string& t) {
    static const char* s[] = {
        "i",     "a",      "an",        "the",      "me",     "my",     "for",     "of",       "to",     "in",
        "on",    "and",    "or",        "with",     "some",   "that",   "is",      "are",      "it",     "its",
        "this",  "want",   "find",      "play",     "give",   "show",   "songs",   "song",     "music",  "tracks",
        "track", "tunes",  "something", "anything", "please", "need",   "get",     "like",     "sounds", "sound",
        "feel",  "feels",  "feeling",   "very",     "really", "so",     "too",     "be",       "can",    "you",
        "im",    "am",     "at",        "while",    "when",   "from",   "as",      "by",       "just",   "more",
        "good",  "best",   "similar",   "themes",   "theme",  "overly", "session", "melodies", "vibes",  "vibe",
        "mood",  "listen", "listening", "put",      "give",   "make",   "makes",   "where",    "here",   "there",
        "kind",  "type",   "sort",      "bit",      "lot",    "any",    "all"};
    for (auto* w : s)
        if (t == w) return true;
    return false;
}

std::vector<std::string> TextPipeline::tokenize(const std::string& raw) {
    static const char* negators[] = {"not",   "no",  "without", "never", "dont",   "isnt",
                                     "arent", "non", "less",    "avoid", "except", "nothing"};
    static const char* enders[] = {".", "but", "and", "with", "just", "only", "instead"};
    std::vector<std::string> out;
    std::string n = normalize(raw), w;
    int scope = 0;
    auto push = [&] {
        if (w.empty()) return;
        bool neg = false, end = false;
        for (auto* x : negators)
            neg |= w == x;
        for (auto* x : enders)
            end |= w == x;
        if (neg) {
            out.push_back(w);
            scope = 4;
        }  // applies to the next few words
        else if (end) {
            scope = 0;
            if (w != ".") out.push_back(w);
        } else if (scope > 0) {
            out.push_back(isStopword(w) ? w : "not_" + w);
            --scope;
        } else
            out.push_back(w);
        w.clear();
    };
    for (char c : n) {
        if (c == ' ')
            push();
        else if (c == '.') {
            push();
            w = ".";
            push();
        } else
            w += c;
    }
    push();
    return out;
}

void TextPipeline::buildVocabulary(const std::vector<std::string>& texts, int minCount) {
    std::map<std::string, int> count;  // training tool only, never the server
    for (auto& t : texts) {
        auto tok = tokenize(t);
        for (size_t i = 0; i < tok.size(); ++i) {
            if (!isStopword(tok[i])) ++count[tok[i]];
            if (i && !(isStopword(tok[i]) && isStopword(tok[i - 1]))) ++count[tok[i - 1] + " " + tok[i]];
        }
    }
    std::vector<std::string> words;
    for (auto& [w, c] : count)
        if (c >= (w.find(' ') == std::string::npos ? minCount : minCount * 4)) words.push_back(w);
    setVocabulary(std::move(words));
}
void TextPipeline::setVocabulary(std::vector<std::string> words) {
    words_ = std::move(words);
    id_ = HashTable<std::string, uint32_t>();
    for (uint32_t i = 0; i < words_.size(); ++i)
        id_.insert(words_[i], i);
}

std::vector<Feature> TextPipeline::features(const std::string& raw) const {
    std::vector<Feature> f;
    auto tok = tokenize(raw);
    auto add = [&](uint32_t i, float v) {
        for (auto& e : f)
            if (e.index == i) {
                e.value += v;
                return;
            }
        f.push_back({i, v});
    };
    for (size_t i = 0; i < tok.size(); ++i) {
        if (auto* id = id_.find(tok[i])) add(*id, 1.0f);
        if (i)
            if (auto* id = id_.find(tok[i - 1] + " " + tok[i])) add(*id, 0.5f);
        if (isStopword(tok[i])) continue;
        // Letter trigrams let "melancholy" borrow from "melancholic". Negated words hash separately.
        bool neg = tok[i].rfind("not_", 0) == 0;
        std::string p = "<" + (neg ? tok[i].substr(4) : tok[i]) + ">";
        if (p.size() < 5) continue;
        float v = 0.6f / static_cast<float>(p.size() - 2);
        for (size_t k = 0; k + 3 <= p.size(); ++k)
            add(static_cast<uint32_t>(words_.size() + fnv64((neg ? "!" : "") + p.substr(k, 3)) % TRIGRAM_BUCKETS), v);
    }
    return f;
}
std::vector<std::string> TextPipeline::unknownWords(const std::string& raw) const {
    std::vector<std::string> u;
    for (auto& t : tokenize(raw))
        if (!isStopword(t) && !id_.find(t)) u.push_back(t.rfind("not_", 0) == 0 ? t.substr(4) : t);
    return u;
}
size_t TextPipeline::knownWords(const std::string& raw) const {
    size_t n = 0;
    for (auto& t : tokenize(raw))
        if (!isStopword(t) && id_.find(t)) ++n;
    return n;
}

}  // namespace sw
