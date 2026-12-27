// Equipa de threads fixa para partir o desenho por todos os núcleos. As threads criam-se uma vez e ficam à espera; cada trabalho
// é uma contagem de fatias que todos vão tirando (quem acaba uma pega na seguinte, por isso núcleos rápidos e lentos equilibram-se).
// Quem pede também trabalha. Um pedido feito de dentro de um trabalho corre ali mesmo, sem esperar por ninguém.
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace studio::pool {

class Pool {
public:
    /** [workers] threads além de quem chama. */
    explicit Pool(unsigned workers) {
        for (unsigned i = 0; i < workers; ++i) threads_.emplace_back([this]() { loop(); });
    }
    ~Pool() {
        {
            std::lock_guard<std::mutex> g(m_);
            quit_ = true;
        }
        wake_.notify_all();
        for (auto& t : threads_) t.join();
    }
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    /** Este fio passa a fazer sozinho o que pedir: não ocupa a equipa nem lhe tira a vez. */
    static void solo() { inside() = true; }

    unsigned workers() const { return static_cast<unsigned>(threads_.size()); }

    /** Chama fn(i) para i em [0, count), em paralelo; só volta quando todas as fatias acabaram. */
    void run(size_t count, const std::function<void(size_t)>& fn) {
        if (count == 0) return;
        std::unique_lock<std::mutex> turn(turn_, std::defer_lock);
        if (count == 1 || threads_.empty() || inside() || !turn.try_lock()) {
            for (size_t i = 0; i < count; ++i) fn(i);
            return;
        }
        {
            std::lock_guard<std::mutex> g(m_);
            job_ = &fn;
            count_ = count;
            next_.store(0, std::memory_order_relaxed);
            ++generation_;
        }
        wake_.notify_all();
        take(fn, count);
        std::unique_lock<std::mutex> g(m_);
        job_ = nullptr;  // quem ainda não acordou já não entra
        done_.wait(g, [this]() { return active_ == 0; });
    }

private:
    static bool& inside() {
        static thread_local bool in = false;
        return in;
    }
    void take(const std::function<void(size_t)>& fn, size_t count) {
        inside() = true;
        for (size_t i = next_.fetch_add(1); i < count; i = next_.fetch_add(1)) fn(i);
        inside() = false;
    }
    void loop() {
        uint64_t seen = 0;
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [&]() { return quit_ || (job_ && generation_ != seen); });
            if (quit_) return;
            seen = generation_;
            const std::function<void(size_t)>& fn = *job_;
            const size_t count = count_;
            ++active_;
            g.unlock();
            take(fn, count);
            g.lock();
            if (--active_ == 0) done_.notify_all();
        }
    }

    std::vector<std::thread> threads_;
    std::mutex m_, turn_;
    std::condition_variable wake_, done_;
    const std::function<void(size_t)>* job_ = nullptr;
    size_t count_ = 0;
    std::atomic<size_t> next_{0};
    uint64_t generation_ = 0;
    unsigned active_ = 0;
    bool quit_ = false;
};

/** A equipa da aplicação: um lugar por núcleo (no máximo 8, contando quem chama). */
inline Pool& shared() {
    static Pool p(std::max(1u, std::min(8u, std::thread::hardware_concurrency())) - 1);
    return p;
}

inline void parallelFor(size_t count, const std::function<void(size_t)>& fn) { shared().run(count, fn); }

inline void solo() { Pool::solo(); }

}  // namespace studio::pool
