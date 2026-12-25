#include "embedding/NeuralNet.h"
#include <algorithm>
#include <cmath>

namespace sw {

static float sigmoid(float z) {
    return 1.0f / (1.0f + std::exp(-z));
}
static double bce(float t, float o) {
    double p = std::min(0.999999, std::max(0.000001, double(o)));
    return -(t * std::log(p) + (1 - t) * std::log(1 - p));
}

NeuralNet::NeuralNet(size_t inputs, size_t hidden, uint32_t seed) : in_(inputs), hid_(hidden) {
    w1_.init(in_ * hid_);
    b1_.init(hid_);
    w2_.init(hid_ * DIM);
    b2_.init(DIM);
    std::mt19937 rng(seed);
    std::normal_distribution<float> a(0, 0.1f),
        b(0, std::sqrt(2.0f / static_cast<float>(hid_ + DIM)));  // Xavier for the dense layer
    for (float& v : w1_.v)
        v = a(rng);
    for (float& v : w2_.v)
        v = b(rng);
}

void NeuralNet::hiddenLayer(const std::vector<Feature>& x, std::vector<float>& h) const {
    h = b1_.v;
    for (auto& f : x) {
        const float* row = &w1_.v[f.index * hid_];
        for (size_t j = 0; j < hid_; ++j)
            h[j] += f.value * row[j];
    }
    for (float& v : h)
        v = std::tanh(v);
}
void NeuralNet::output(const std::vector<float>& h, Vec& o) const {
    for (size_t k = 0; k < DIM; ++k) {
        float z = b2_.v[k];
        for (size_t j = 0; j < hid_; ++j)
            z += w2_.v[j * DIM + k] * h[j];
        o[k] = sigmoid(z);
    }
}
Vec NeuralNet::forward(const std::vector<Feature>& x) const {
    std::vector<float> h;
    Vec o;
    hiddenLayer(x, h);
    output(h, o);
    return o;
}

double NeuralNet::backward(const Sample& s) {
    std::vector<float> h;
    Vec o;
    hiddenLayer(s.x, h);
    output(h, o);
    double loss = 0;
    Vec dOut;
    std::vector<float> dHid(hid_, 0);
    for (size_t k = 0; k < DIM; ++k) {
        loss += bce(s.target[k], o[k]) / DIM;
        dOut[k] = (o[k] - s.target[k]) / DIM;
    }  // dL/dz
    for (size_t j = 0; j < hid_; ++j) {
        for (size_t k = 0; k < DIM; ++k) {
            w2_.g[j * DIM + k] += dOut[k] * h[j];
            dHid[j] += w2_.v[j * DIM + k] * dOut[k];
        }
        dHid[j] *= 1 - h[j] * h[j];  // tanh'
        b1_.g[j] += dHid[j];
    }
    for (size_t k = 0; k < DIM; ++k)
        b2_.g[k] += dOut[k];
    for (auto& f : s.x) {
        float* row = &w1_.g[f.index * hid_];
        for (size_t j = 0; j < hid_; ++j)
            row[j] += f.value * dHid[j];
    }
    return loss;
}

void NeuralNet::step(Param& p, double rate, double decay, double scale) {  // Adam with decoupled weight decay
    const double b1 = 0.9, b2 = 0.999, c1 = 1 - std::pow(b1, double(t_)), c2 = 1 - std::pow(b2, double(t_));
    for (size_t i = 0; i < p.v.size(); ++i) {
        double g = p.g[i] * scale;
        p.m[i] = static_cast<float>(b1 * p.m[i] + (1 - b1) * g);
        p.s[i] = static_cast<float>(b2 * p.s[i] + (1 - b2) * g * g);
        p.v[i] -= static_cast<float>(rate * (p.m[i] / c1 / (std::sqrt(p.s[i] / c2) + 1e-8) + decay * p.v[i]));
        p.g[i] = 0;
    }
}

double NeuralNet::trainEpoch(std::vector<Sample>& data, size_t batch, double rate, double decay, std::mt19937& rng) {
    std::shuffle(data.begin(), data.end(), rng);
    double total = 0;
    for (size_t i = 0; i < data.size(); i += batch) {
        size_t end = std::min(data.size(), i + batch);
        for (size_t k = i; k < end; ++k)
            total += backward(data[k]);
        ++t_;
        double scale = 1.0 / double(end - i);
        step(w1_, rate, decay, scale);
        step(b1_, rate, 0, scale);
        step(w2_, rate, decay, scale);
        step(b2_, rate, 0, scale);
    }
    return total / double(data.size());
}
double NeuralNet::loss(const std::vector<Sample>& data) const {
    double t = 0;
    for (auto& s : data) {
        Vec o = forward(s.x);
        for (size_t k = 0; k < DIM; ++k)
            t += bce(s.target[k], o[k]) / DIM;
    }
    return data.empty() ? 0 : t / double(data.size());
}

double NeuralNet::gradientCheck(const Sample& s, int probes, uint32_t seed) {
    std::mt19937 rng(seed);
    double worst = 0;
    std::vector<Sample> one{s};
    Param* ps[] = {&w1_, &b1_, &w2_, &b2_};
    for (Param* p : ps)
        std::fill(p->g.begin(), p->g.end(), 0.0f);
    backward(s);
    for (int n = 0; n < probes; ++n) {
        Param& p = *ps[n % 4];
        size_t i = (&p == &w1_) ? s.x[rng() % s.x.size()].index * hid_ + rng() % hid_ : rng() % p.v.size();
        const float eps = 1e-2f, keep = p.v[i];
        p.v[i] = keep + eps;
        double up = loss(one);
        p.v[i] = keep - eps;
        double down = loss(one);
        p.v[i] = keep;
        double numeric = (up - down) / (2 * eps), exact = p.g[i];
        worst = std::max(worst, std::fabs(numeric - exact) / std::max(1e-3, std::fabs(numeric) + std::fabs(exact)));
    }
    for (Param* p : ps)
        std::fill(p->g.begin(), p->g.end(), 0.0f);
    return worst;
}

void NeuralNet::encode(ByteWriter& w) const {
    w.u32(static_cast<uint32_t>(in_));
    w.u32(static_cast<uint32_t>(hid_));
    w.u32(DIM);
    for (auto* p : {&w1_, &b1_, &w2_, &b2_})
        for (float f : p->v)
            w.f32(f);
}
NeuralNet NeuralNet::decode(ByteReader& r) {
    uint32_t in = r.u32(), hid = r.u32(), out = r.u32();
    if (out != DIM || !in || !hid || in > 100000 || hid > 4096) throw CorruptData("model has an unsupported shape");
    if (r.remaining() < 4ull * (uint64_t(in) * hid + hid + uint64_t(hid) * DIM + DIM))
        throw CorruptData("model weights are incomplete");
    NeuralNet n;
    n.in_ = in;
    n.hid_ = hid;
    n.w1_.init(size_t(in) * hid);
    n.b1_.init(hid);
    n.w2_.init(size_t(hid) * DIM);
    n.b2_.init(DIM);
    for (auto* p : {&n.w1_, &n.b1_, &n.w2_, &n.b2_})
        for (float& f : p->v) {
            f = r.f32();
            if (!std::isfinite(f)) throw CorruptData("model contains invalid weights");
        }
    return n;
}

}  // namespace sw
