#pragma once
// A multilayer perceptron written from scratch: input -> tanh hidden layer -> sigmoid output.
//
//   h = tanh(W1 x + b1)        o = sigmoid(W2 h + b2)
//   loss = mean over outputs of binary cross-entropy(target, o)
//
// Why these choices: each output is an independent 0..1 attribute, so sigmoid + binary
// cross-entropy fits and gives the simple output gradient (o - target). tanh is centred at
// zero, which suits targets that are neutral at 0.5. Adam copes with sparse inputs, where a
// rare word's weights get few updates, far better than one fixed learning rate.
#include <random>
#include "embedding/TextPipeline.h"
#include "storage/VectorItem.h"

namespace sw {

struct Sample {
    std::vector<Feature> x;
    Vec target;
};

class NeuralNet {
public:
    NeuralNet() = default;
    NeuralNet(size_t inputs, size_t hidden, uint32_t seed);

    Vec forward(const std::vector<Feature>& x) const;
    // One pass over the data in shuffled mini-batches. Returns the mean training loss.
    double trainEpoch(std::vector<Sample>& data, size_t batch, double rate, double decay, std::mt19937& rng);
    double loss(const std::vector<Sample>& data) const;
    // Largest relative gap between backpropagation and numerical gradients (a correctness test).
    double gradientCheck(const Sample& s, int probes, uint32_t seed);

    size_t inputs() const { return in_; }
    size_t hidden() const { return hid_; }
    void encode(ByteWriter& w) const;
    static NeuralNet decode(ByteReader& r);

private:
    struct Param {
        std::vector<float> v, g, m, s;
        void init(size_t n) {
            v.assign(n, 0);
            g.assign(n, 0);
            m.assign(n, 0);
            s.assign(n, 0);
        }
    };
    void hiddenLayer(const std::vector<Feature>& x, std::vector<float>& h) const;
    void output(const std::vector<float>& h, Vec& o) const;
    double backward(const Sample& s);  // adds this sample's gradients
    void step(Param& p, double rate, double decay, double scale);
    size_t in_ = 0, hid_ = 0;
    Param w1_, b1_, w2_, b2_;  // W1 is stored input-major: w1[i * hidden + j]
    uint64_t t_ = 0;
};

}  // namespace sw
