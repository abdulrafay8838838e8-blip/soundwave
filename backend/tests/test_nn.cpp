// The neural network and the search built on it. Run from backend/ (it reads seed/).
#include "check.h"
#include "embedding/Embedding.h"
#include "search/SearchEngine.h"
#include "core/Store.h"
using namespace sw;
int main() {
    fs::path tmp = fs::temp_directory_path() / "soundwave_nn";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    SECTION("text pipeline");
    {
        auto t = TextPipeline::tokenize("Songs WITHOUT cheerful tunes, but calm!");
        std::string j;
        for (auto& x : t)
            j += x + "|";
        CHECK(j == "songs|without|not_cheerful|tunes|calm|" || j == "songs|without|not_cheerful|tunes|but|calm|");
    }
    SECTION("backpropagation matches numerical gradients");
    {
        NeuralNet n(40, 12, 1);
        Sample s;
        s.x = {{3, 1.f}, {17, .5f}, {30, -.7f}};
        for (size_t i = 0; i < DIM; ++i)
            s.target[i] = static_cast<float>(i % 3) / 2;
        double e = n.gradientCheck(s, 400, 2);
        std::cout << "  worst relative error " << e << "\n";
        CHECK(e < 0.02);
    }
    SECTION("training reduces the loss and is reproducible");
    {
        auto run = [] {
            NeuralNet n(20, 16, 4);
            std::vector<Sample> d;
            for (uint32_t i = 0; i < 20; ++i) {
                Sample s;
                s.x = {{i, 1.f}};
                for (size_t k = 0; k < DIM; ++k)
                    s.target[k] = (i + k) % 2 ? 1.f : 0.f;
                d.push_back(s);
            }
            std::mt19937 r(1);
            double a = n.loss(d);
            for (int e = 0; e < 60; ++e)
                n.trainEpoch(d, 4, .02, 0, r);
            return std::pair<double, double>(a, n.loss(d));
        };
        auto x = run(), y = run();
        std::cout << "  " << x.first << " -> " << x.second << "\n";
        CHECK(x.second < x.first * .1 && x == y);
    }
    Embedding m;
    m.load("seed/model_weights.bin", tmp / "cache.bin");
    SECTION("saved model reloads to identical outputs");
    {
        Embedding::save(tmp / "copy.bin", m.text(), m.net(), m.info());
        Embedding c;
        c.load(tmp / "copy.bin", tmp / "c2.bin");
        CHECK(c.embed("sad rainy evening").v == m.embed("sad rainy evening").v);
    }
    SECTION("missing and damaged models are explained");
    {
        Embedding x;
        std::string a, b;
        try {
            x.load(tmp / "none.bin", tmp / "c");
        } catch (const CorruptData& e) {
            a = e.what();
        }
        Blob f = readAll("seed/model_weights.bin");
        f[5000] ^= 1;
        atomicWrite(tmp / "bad.bin", f);
        try {
            x.load(tmp / "bad.bin", tmp / "c");
        } catch (const CorruptData& e) {
            b = e.what();
        }
        CHECK(a.find("soundwave_train") != std::string::npos && b.find("checksum") != std::string::npos && !x.ready());
    }
    SECTION("cache: miss, hit, survives restart, dropped for another model");
    {
        auto a = m.embed("calm acoustic night");
        auto b = m.embed("Calm, acoustic   NIGHT");
        CHECK(!a.cached);
        CHECK(m.embed("calm acoustic night").cached);
        (void)b;
        m.cache.save();
        EmbeddingCache c;
        c.load(tmp / "cache.bin", m.info().id);
        Vec v;
        CHECK(c.stats().entries >= 1 && c.get("calm acoustic night", v) && v == a.v);
        EmbeddingCache d;
        d.load(tmp / "cache.bin", 12345);
        CHECK(d.stats().entries == 0);
    }
    SECTION("nonsense is refused instead of guessed");
    {
        int st = 0;
        try {
            m.embed("xqzv blorp");
        } catch (const ApiError& e) {
            st = e.status;
        }
        CHECK(st == 422);
    }
    SECTION("similarity");
    {
        Vec a, b;
        a.fill(.5f);
        b.fill(.5f);
        a[0] = 1;
        b[0] = 1;
        CHECK(cosine(a, b) > .999f && euclidean(a, b) < 1e-6f);
        b[0] = 0;
        CHECK(cosine(a, b) < -.999f);
        b[0] = .5f;
        b[1] = 1;
        CHECK(std::fabs(cosine(a, b)) < 1e-6f);
    }
    SECTION("exact search order, and fallback when an index is missing");
    {
        Store s;
        s.open(tmp / "db");
        std::mt19937 r(5);
        std::uniform_real_distribution<float> u(0, 1);
        for (uint32_t i = 1; i <= 300; ++i) {
            Txn t(s, Event::SongAdd, 0);
            Vec v;
            for (float& f : v)
                f = u(r);
            t.addVector(i, v, 0);
            t.commit();
        }
        SearchEngine e(s.vectors);
        e.rebuild();
        Vec q;
        for (float& f : q)
            f = u(r);
        auto x = e.search(q, 10, Metric::Cosine, Mode::Exact);
        CHECK(x.hits.size() == 10 && x.examined == 300);
        bool ok = true;
        for (size_t i = 1; i < 10; ++i)
            ok &= x.hits[i - 1].score >= x.hits[i].score;
        for (auto& h : x.hits)
            ok &= std::fabs(h.score - cosine(q, s.vectors.find(h.vector)->v)) < 1e-4f;
        CHECK(ok);
        auto k = e.search(q, 10, Metric::Cosine, Mode::KD);
        CHECK(k.hits.size() == 10);
        bool same = true;
        for (Mode m : {Mode::KD, Mode::Ball}) {
            auto z = e.search(q, 10, Metric::Cosine, m);
            same &= z.used == m && z.fallback.empty();
            for (size_t i = 0; i < 10; ++i)
                same &= z.hits[i].song == x.hits[i].song;
        }
        CHECK(same);
        auto old = e.search(q, 10, Metric::Euclidean, Mode::Ball);
        CHECK(old.used == Mode::Exact && !old.fallback.empty());
        auto f = e.search(q, 5, Metric::Euclidean, Mode::Exact, [](uint32_t song) { return song % 2 == 0; });
        ok = f.hits.size() == 5;
        for (auto& h : f.hits)
            ok &= h.song % 2 == 0;
        CHECK(ok);
    }
    fs::remove_all(tmp);
    return finish();
}
