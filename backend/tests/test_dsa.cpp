// Behaviour every student structure must have. A section runs as soon as its file exists in
// backend/include/student; missing structures are listed, never counted as passed.
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <random>
#include <set>
#include "check.h"
#include "dsa/Contracts.h"
using namespace sw;

struct Counted {
    static int live;
    int v;
    Counted(int x = 0) : v(x) { ++live; }
    Counted(const Counted& o) : v(o.v) { ++live; }
    Counted& operator=(const Counted&) = default;
    ~Counted() { --live; }
};
int Counted::live = 0;

template <class M>
void mapLike(M& m, int n, unsigned seed) {  // random work, compared with a trusted reference
    std::map<uint32_t, uint32_t> ref;
    std::mt19937 rng(seed);
    for (int i = 0; i < n; ++i) {
        uint32_t k = rng() % 500;
        if (rng() % 3) {
            bool fresh = !ref.count(k);
            ref[k] = static_cast<uint32_t>(i);
            CHECK(m.insert(k, static_cast<uint32_t>(i)) == fresh);
        } else
            CHECK(m.erase(k) == (ref.erase(k) > 0));
    }
    CHECK(m.size() == ref.size());
    bool ok = true;
    for (uint32_t k = 0; k < 500; ++k) {
        auto* p = m.find(k);
        auto i = ref.find(k);
        ok &= (p != nullptr) == (i != ref.end()) && (!p || *p == i->second);
    }
    CHECK(ok);
}

int main() {
#ifdef SW_HAS_DYNARRAY
    SECTION("DynArray");
    {
        DynArray<Counted> a;
        for (int i = 0; i < 1000; ++i)
            a.push_back(Counted(i));
        CHECK(a.size() == 1000);
        bool ok = true;
        for (int i = 0; i < 1000; ++i)
            ok &= a[static_cast<size_t>(i)].v == i;
        CHECK(ok);
        CHECK(&a[999] - &a[0] == 999);
        DynArray<Counted> b = a;
        b[0].v = -1;
        CHECK(a[0].v == 0);
        b = a;
        CHECK(b.size() == 1000 && b[0].v == 0);
        a.pop_back();
        CHECK(a.size() == 999);
        a.push_back(a[0]);
        CHECK(a[999].v == 0);
        int s = 0;
        for (auto& x : a)
            s += x.v;
        CHECK(s == 999 * 998 / 2);
        a.clear();
        CHECK(a.empty());
        DynArray<std::unique_ptr<int>> m;
        for (int i = 0; i < 40; ++i)
            m.push_back(std::make_unique<int>(i));
        CHECK(*m[39] == 39);
    }
    CHECK(Counted::live == 0);
#endif
#ifdef SW_HAS_STACK
    SECTION("Stack");
    {
        Stack<std::string> s;
        CHECK(s.empty());
        for (int i = 0; i < 300; ++i)
            s.push(std::to_string(i));
        CHECK(s.size() == 300 && s.top() == "299");
        bool ok = true;
        for (int i = 299; i >= 0; --i)
            ok &= s.pop() == std::to_string(i);
        CHECK(ok && s.empty());
    }
#endif
#ifdef SW_HAS_CIRCULARQUEUE
    SECTION("CircularQueue");
    {
        CircularQueue<int> q(4);
        int x;
        CHECK(q.empty() && q.capacity() == 4 && !q.dequeue(x));
        for (int i = 0; i < 4; ++i)
            CHECK(q.enqueue(i));
        CHECK(q.full() && !q.enqueue(99));
        CHECK(q.dequeue(x) && x == 0);
        CHECK(q.enqueue(4));
        bool ok = true;
        for (int i = 1; i <= 4; ++i)
            ok &= q.dequeue(x) && x == i;
        CHECK(ok && q.empty());
        int in = 0, out = 0;
        for (int r = 0; r < 1000; ++r) {
            while (q.enqueue(in))
                ++in;
            for (int k = 0; k < 3; ++k) {
                ok &= q.dequeue(x) && x == out;
                ++out;
            }
        }
        CHECK(ok);
        CircularQueue<std::shared_ptr<int>> p(2);
        auto s = std::make_shared<int>(1);
        p.enqueue(s);
        std::shared_ptr<int> t;
        p.dequeue(t);
        t.reset();
        CHECK(s.use_count() == 1);
    }
#endif
#ifdef SW_HAS_SORT
    SECTION("Sort");
    {
        auto lt = [](int a, int b) {
            return a < b;
        };
        std::vector<int> e;
        sortArray(e, lt);
        CHECK(e.empty());
        std::mt19937 r(3);
        for (int mode = 0; mode < 4; ++mode) {
            std::vector<int> a;
            for (int i = 0; i < 20000; ++i)
                a.push_back(mode == 0 ? static_cast<int>(r()) : mode == 1 ? i : mode == 2 ? -i : 7);
            auto b = a;
            std::sort(b.begin(), b.end());
            sortArray(a, lt);
            CHECK(a == b);
        }
    }  // already-sorted input catches a naive quicksort pivot
#endif
#ifdef SW_HAS_HEAP
    SECTION("Heap");
    {
        auto big = [](int a, int b) {
            return a > b;
        };
        Heap<int, decltype(big)> h(big);
        std::vector<int> ref;
        std::mt19937 r(5);
        for (int i = 0; i < 3000; ++i) {
            int v = static_cast<int>(r() % 1000);
            h.push(v);
            ref.push_back(v);
        }
        std::sort(ref.rbegin(), ref.rend());
        CHECK(h.size() == 3000 && h.top() == ref[0]);
        bool ok = true;
        for (int v : ref)
            ok &= h.pop() == v;
        CHECK(ok && h.empty());
    }
#endif
#ifdef SW_HAS_LINKEDLIST
    SECTION("LinkedList");
    {
        LinkedList<int> l;
        auto* a = l.pushFront(1);
        l.pushFront(2);
        auto* c = l.pushFront(3);
        auto s = [&] {
            std::string o;
            l.forEach([&](int v) { o += std::to_string(v); });
            return o;
        };
        CHECK(s() == "321");
        l.moveToFront(a);
        CHECK(s() == "132");
        l.moveToFront(a);
        CHECK(s() == "132");
        l.erase(c);
        CHECK(s() == "12" && l.size() == 2);
        CHECK(l.popBack() == 2 && l.popBack() == 1 && l.empty());
        l.pushFront(9);
        CHECK(s() == "9");
    }
#endif
#ifdef SW_HAS_GENRETREE
    SECTION("GenreTree");
    {
        GenreTree t;
        CHECK(t.add(0, 1, "all"));
        CHECK(t.add(1, 2, "rock"));
        CHECK(t.add(1, 3, "folk"));
        CHECK(t.add(2, 4, "metal"));
        CHECK(!t.add(77, 5, "lost"));
        CHECK(!t.add(1, 4, "again"));
        std::string o;
        t.preorder(1, [&](uint32_t id, const std::string&, int d) {
            o += std::to_string(id) + ":" + std::to_string(d) + " ";
        });
        CHECK(o == "1:0 2:1 4:2 3:1 ");
        o.clear();
        t.preorder(2, [&](uint32_t id, const std::string&, int) { o += std::to_string(id); });
        CHECK(o == "24");
        CHECK(t.size() == 4);
    }
#endif
#ifdef SW_HAS_BST
    SECTION("BST");
    {
        BST<uint32_t, uint32_t> t;
        mapLike(t, 8000, 7);
        BST<std::string, uint32_t> n;
        const char* w[] = {"mango", "apple", "peach", "apricot", "zebra", "banana"};
        for (uint32_t i = 0; i < 6; ++i)
            n.insert(w[i], i);
        std::string o;
        n.range("ap", "ap\xff", [&](const std::string& k, uint32_t) {
            o += k + " ";
            return true;
        });
        CHECK(o == "apple apricot ");
        int c = 0;
        n.range("", "\xff", [&](const std::string&, uint32_t) { return ++c < 3; });
        CHECK(c == 3);
    }
#endif
#ifdef SW_HAS_AVLTREE
    SECTION("AVLTree");
    {
        AVLTree<uint32_t, uint32_t> t;
        mapLike(t, 8000, 9);
        std::vector<uint32_t> ks;
        t.inorder([&](uint32_t k, uint32_t) { ks.push_back(k); });
        CHECK(std::is_sorted(ks.begin(), ks.end()) && ks.size() == t.size());
        AVLTree<uint32_t, uint32_t> s;
        for (uint32_t i = 0; i < 4096; ++i)
            s.insert(i, i);
        CHECK(s.height() <= 18);
        for (uint32_t i = 0; i < 4000; ++i)
            s.erase(i);
        CHECK(s.size() == 96 && s.height() <= 10);
        auto copy = s;
        copy.erase(4095);
        CHECK(s.find(4095) != nullptr);
        s = AVLTree<uint32_t, uint32_t>();
        CHECK(s.size() == 0);
    }  // sorted input: only rotations keep this short
#endif
#ifdef SW_HAS_HASHTABLE
    SECTION("HashTable");
    {
        HashTable<uint32_t, uint32_t> t;
        mapLike(t, 8000, 11);
        HashTable<std::string, std::vector<uint32_t>> s;
        for (int i = 0; i < 5000; ++i)
            s.insert("user" + std::to_string(i), {static_cast<uint32_t>(i)});
        bool ok = true;
        for (int i = 0; i < 5000; ++i) {
            auto* p = s.find("user" + std::to_string(i));
            ok &= p && (*p)[0] == static_cast<uint32_t>(i);
        }
        CHECK(ok);
        CHECK(s.buckets() > 500 || s.loadFactor() < 20);
        for (int i = 0; i < 5000; i += 2)
            s.erase("user" + std::to_string(i));
        ok = true;
        for (int i = 0; i < 5000; ++i)
            ok &= (s.find("user" + std::to_string(i)) != nullptr) == (i % 2 == 1);
        CHECK(ok);
        size_t n = 0;
        s.forEach([&](const std::string&, const std::vector<uint32_t>&) { ++n; });
        CHECK(n == 2500);
        const auto& cs = s;
        CHECK(cs.find("nobody") == nullptr);
        HashTable<uint64_t, uint32_t> big;
        for (uint64_t i = 0; i < 2000; ++i)
            big.insert(i << 32, 1);
        CHECK(big.size() == 2000);
        auto copy = s;
        copy.erase("user1");
        CHECK(s.find("user1"));
        s = HashTable<std::string, std::vector<uint32_t>>();
        CHECK(s.size() == 0);
    }
#endif
#if defined(SW_HAS_BFS) || defined(SW_HAS_DFS)
    std::vector<std::vector<uint32_t>> g{{1, 2}, {3}, {3, 4}, {0, 5}, {}, {}, {0}};
    [[maybe_unused]] auto nb = [&](uint32_t u) {
        return g[u];
    };
#endif
#ifdef SW_HAS_BFS
    SECTION("BFS");
    {
        std::string o;
        bfs(0, 9, nb, [&](uint32_t u, int d, uint32_t p) {
            o += std::to_string(u) + std::to_string(d) + std::to_string(p) + " ";
            return true;
        });
        CHECK(o == "000 110 210 321 422 533 ");
        o.clear();
        bfs(0, 1, nb, [&](uint32_t u, int, uint32_t) {
            o += std::to_string(u);
            return true;
        });
        CHECK(o == "012");
        int n = 0;
        bfs(0, 9, nb, [&](uint32_t, int, uint32_t) { return ++n < 2; });
        CHECK(n == 2);
    }
#endif
#ifdef SW_HAS_DFS
    SECTION("DFS");
    {
        std::string o;
        dfs(0, 9, nb, [&](uint32_t u, int, uint32_t) {
            o += std::to_string(u);
            return true;
        });
        CHECK(o == "013524");
        int n = 0;
        dfs(0, 9, nb, [&](uint32_t, int, uint32_t) { return ++n < 3; });
        CHECK(n == 3);
        o.clear();
        dfs(0, 1, nb, [&](uint32_t u, int, uint32_t) {
            o += std::to_string(u);
            return true;
        });
        CHECK(o == "012");
    }
#endif
#ifdef SW_HAS_HUFFMAN
    SECTION("Huffman");
    {
        std::mt19937 r(13);
        std::vector<std::vector<uint8_t>> cases{{}, {42}, std::vector<uint8_t>(1000, 7)};
        std::vector<uint8_t> text, noise, all;
        for (int i = 0; i < 20000; ++i)
            text.push_back("eeeeeeettttaaoinshr "[r() % 20]);
        for (int i = 0; i < 5000; ++i)
            noise.push_back(static_cast<uint8_t>(r()));
        for (int i = 0; i < 256; ++i)
            all.push_back(static_cast<uint8_t>(i));
        cases.push_back(text);
        cases.push_back(noise);
        cases.push_back(all);
        for (auto& c : cases)
            CHECK(huffmanDecode(huffmanEncode(c), c.size()) == c);
#ifndef SW_TEST_DOUBLES
        CHECK(huffmanEncode(text).size() < text.size() * 6 / 10);
#endif
    }
#endif
#ifdef SW_HAS_BLOOMFILTER
    SECTION("BloomFilter");
    {
        BloomFilter b(5000, 0.01);
        for (int i = 0; i < 5000; ++i)
            b.add("name" + std::to_string(i));
        bool ok = true;
        for (int i = 0; i < 5000; ++i)
            ok &= b.mightContain("name" + std::to_string(i));
        CHECK(ok);
        int fp = 0;
        for (int i = 0; i < 10000; ++i)
            fp += b.mightContain("other" + std::to_string(i));
        std::cout << "  false positives: " << fp / 100.0 << "% (target 1%)\n";
        CHECK(fp < 300);
    }
#endif
#ifdef SW_HAS_SKIPLIST
    SECTION("SkipList");
    {
        SkipList<uint32_t, uint32_t> s;
        mapLike(s, 8000, 17);
        SkipList<uint64_t, uint32_t> t;
        for (uint32_t i = 0; i < 2000; ++i)
            t.insert(uint64_t((i * 7919) % 2000) * 10, i);
        std::vector<uint64_t> k;
        t.range(95, 141, [&](uint64_t x, uint32_t) {
            k.push_back(x);
            return true;
        });
        CHECK((k == std::vector<uint64_t>{100, 110, 120, 130, 140}));
        int n = 0;
        t.range(0, 99999, [&](uint64_t, uint32_t) { return ++n < 4; });
        CHECK(n == 4);
    }
#endif
#if defined(SW_HAS_KDANN) || defined(SW_HAS_BALLANN) || defined(SW_HAS_GRAPHANN)
    std::mt19937 rr(19);
    std::normal_distribution<float> nd;
    const size_t N = 3000, D = 24;
    std::vector<float> m;
    for (size_t i = 0; i < N; ++i) {
        std::vector<float> v;
        float s = 0;
        for (size_t j = 0; j < D; ++j) {
            v.push_back(nd(rr));
            s += v[j] * v[j];
        }
        for (float x : v)
            m.push_back(x / std::sqrt(s));
    }
    [[maybe_unused]] auto recall = [&](auto& ix, const char* name) {
        ix.build(m.data(), N, D);
        double hit = 0, ex = 0;
        for (size_t q = 0; q < 50; ++q) {
            std::vector<float> v(m.begin() + static_cast<long>(q * D), m.begin() + static_cast<long>((q + 1) * D));
            v[0] += .05f;
            std::vector<std::pair<float, uint32_t>> t;
            for (size_t i = 0; i < N; ++i) {
                float s = 0;
                for (size_t j = 0; j < D; ++j) {
                    float x = v[j] - m[i * D + j];
                    s += x * x;
                }
                t.push_back({s, static_cast<uint32_t>(i)});
            }
            std::partial_sort(t.begin(), t.begin() + 10, t.end());
            size_t e = 0;
            auto r = ix.query(v.data(), 10, e);
            ex += double(e) / 50;
            for (auto& n : r)
                for (int i = 0; i < 10; ++i)
                    hit += n.index == t[static_cast<size_t>(i)].second;
        }
        std::cout << "  " << name << " recall@10 " << hit / 500 << ", examined " << ex << " of " << N << "\n";
        decltype(m) none;
        ix.build(none.data(), 0, D);
        size_t e = 0;
        CHECK(ix.query(m.data(), 5, e).empty());
        return hit / 500;
    };
#endif
#ifdef SW_HAS_KDANN
    SECTION("KDANN");
    {
        KDANN x;
        CHECK(recall(x, "KD-tree") >= 0.8);
    }
#endif
#ifdef SW_HAS_BALLANN
    SECTION("BallANN");
    {
        BallANN x;
        CHECK(recall(x, "ball tree") >= 0.8);
    }
#endif
#ifdef SW_HAS_GRAPHANN
    SECTION("GraphANN");
    {
        GraphANN x;
        CHECK(recall(x, "graph") >= 0.8);
    }
#endif
    int missing = 0;
    for (auto& d : dsaTable())
        if (!d.present) {
            std::cout << "  not written yet: " << d.file << "\n";
            ++missing;
        }
#ifdef SW_TEST_DOUBLES
    std::cout << "NOTE: this build uses test doubles. It says nothing about the team's structures.\n";
#endif
    if (missing) std::cout << missing << " structures still to write (not counted as passes)\n";
    return finish();
}
