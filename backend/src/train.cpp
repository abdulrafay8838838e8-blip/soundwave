// soundwave_train: trains the query model from scratch and writes model_weights.bin.
//   soundwave_train <training.csv> <semantic_eval.csv> <out model_weights.bin> [epochs]
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include "embedding/Embedding.h"

using namespace sw;

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "usage: soundwave_train training.csv semantic_eval.csv model_weights.bin [epochs]\n";
        return 2;
    }
    int epochs = argc > 4 ? std::stoi(argv[4]) : 14;
    std::ifstream in(argv[1]);
    std::string line;
    if (!std::getline(in, line)) {
        std::cerr << "cannot read " << argv[1] << "\n";
        return 1;
    }
    std::vector<std::pair<std::string, Vec>> rows;
    while (std::getline(in, line)) {
        std::stringstream ss(line);
        std::string cell;
        std::getline(ss, cell, ',');
        Vec v;
        size_t i = 0;
        std::string t = cell;
        while (i < DIM && std::getline(ss, cell, ','))
            v[i++] = std::stof(cell);
        if (i == DIM) rows.push_back({t, v});
    }
    // Split by hashing the text, so a phrase can never be in both sets.
    std::vector<std::pair<std::string, Vec>> tr, va;
    for (auto& r : rows)
        (fnv64("split" + r.first) % 10 == 0 ? va : tr).push_back(r);

    TextPipeline text;
    std::vector<std::string> corpus;
    for (auto& r : tr)
        corpus.push_back(r.first);
    text.buildVocabulary(corpus, 2);
    auto make = [&](auto& src) {
        std::vector<Sample> s;
        for (auto& r : src)
            s.push_back({text.features(r.first), r.second});
        return s;
    };
    auto train = make(tr), val = make(va);
    std::cout << rows.size() << " phrases: " << train.size() << " train, " << val.size() << " validation. Vocabulary "
              << text.vocabulary().size() << ", input " << text.inputSize() << " -> 48 -> " << DIM << "\n";

    NeuralNet net(text.inputSize(), 48, 7);
    std::cout << "gradient check, worst relative error: " << net.gradientCheck(train[0], 200, 1) << "\n";
    std::mt19937 rng(11);
    double tl = 0, best = 1e9;
    NeuralNet keep = net;
    int bestEpoch = 0;
    for (int e = 1; e <= epochs; ++e) {
        tl = net.trainEpoch(train, 32, e > epochs * 2 / 3 ? 0.0008 : 0.003, 1e-3, rng);
        double vl = net.loss(val);
        std::cout << "epoch " << e << "  train " << tl << "  validation " << vl << std::endl;
        if (vl < best) {
            best = vl;
            keep = net;
            bestEpoch = e;
        }
    }
    double mae = 0;
    for (auto& s : val) {
        Vec o = keep.forward(s.x);
        for (size_t k = 0; k < DIM; ++k)
            mae += std::fabs(o[k] - s.target[k]) / DIM;
    }
    mae /= double(val.size());
    ModelInfo info;
    info.epochs = uint32_t(bestEpoch);
    info.trainSamples = uint32_t(train.size());
    info.valSamples = uint32_t(val.size());
    info.trainLoss = float(tl);
    info.valLoss = float(best);
    info.valMae = float(mae);
    info.trainedMs = nowMs();
    std::cout << "kept epoch " << bestEpoch << ", validation mean absolute error " << mae << "\n";

    // Hand-written queries that no template produced.
    std::ifstream ev(argv[2]);
    std::getline(ev, line);
    int pass = 0, total = 0;
    while (std::getline(ev, line)) {
        std::stringstream ss(line);
        std::string q, hi, lo, a;
        std::getline(ss, q, ',');
        std::getline(ss, hi, ',');
        std::getline(ss, lo, ',');
        Vec o = keep.forward(text.features(q));
        std::string miss;
        std::stringstream h(hi), l(lo);
        while (h >> a)
            if (o[size_t(attributeIndex(a))] < 0.62f)
                miss += " " + a + "=" + std::to_string(o[size_t(attributeIndex(a))]).substr(0, 4) + "(want high)";
        while (l >> a)
            if (o[size_t(attributeIndex(a))] > 0.45f)
                miss += " " + a + "=" + std::to_string(o[size_t(attributeIndex(a))]).substr(0, 4) + "(want low)";
        ++total;
        pass += miss.empty();
        std::cout << (miss.empty() ? "  ok    " : "  MISS  ") << q << miss << "\n";
    }
    std::cout << "hand-written evaluation: " << pass << "/" << total << "\n";
    Embedding::save(argv[3], text, keep, info);
    std::cout << "saved " << argv[3] << "\n";
}
