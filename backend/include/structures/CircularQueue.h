#pragma once
// 3. Circular queue. Own code: C++ has no fixed-size ring buffer.
//
// head_ is the oldest item. The next free place is (head_ + size_) % capacity, so the
// indexes wrap around and nothing is ever shifted. Keeping size_ tells full from empty.
#include <cstddef>
#include <utility>
#include <vector>
namespace sw {
template <class T>
class CircularQueue {
public:
    explicit CircularQueue(size_t capacity) : slots_(capacity) {}
    bool enqueue(T v) {
        if (full()) return false;  // refuse; never overwrite a waiting item
        slots_[(head_ + size_) % slots_.size()] = std::move(v);
        ++size_;
        return true;
    }
    bool dequeue(T& out) {
        if (empty()) return false;
        out = std::move(slots_[head_]);
        slots_[head_] = T();  // let go of whatever the item was holding
        head_ = (head_ + 1) % slots_.size();
        --size_;
        return true;
    }
    size_t size() const { return size_; }
    size_t capacity() const { return slots_.size(); }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == slots_.size(); }

private:
    std::vector<T> slots_;
    size_t head_ = 0, size_ = 0;
};
}  // namespace sw
