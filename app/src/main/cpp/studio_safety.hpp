// Cópia de segurança dos projetos, sempre a par do ficheiro: depois de cada gravação um fio à parte força o original para o disco e
// acrescenta à cópia (<ficheiro>.copia) os bytes novos. Quem desenha nunca espera por isto.
//  - A cópia só leva bytes confirmados (até ao fim do último COMMIT) e nunca se altera o que já lá está.
//  - Mesma linhagem no cabeçalho = os mesmos bytes nos mesmos sítios: a recuperação (studio_rescue.hpp) conta com isto.
//  - Depois de uma compactação (ou se a cópia não bate certo) escreve-se uma cópia nova ao lado e só no fim se troca: até lá, a
//    anterior continua inteira.
#pragma once
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "studio_pfile.hpp"

namespace studio::safety {

inline std::string copyOf(const std::string& path) { return path + ".copia"; }

namespace detail {
struct Fd {
    int fd = -1;
    Fd(const std::string& path, int flags) : fd(::open(path.c_str(), flags | O_CLOEXEC, 0600)) {}
    ~Fd() { if (fd >= 0) ::close(fd); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    bool ok() const { return fd >= 0; }
    uint64_t size() const {
        struct stat st{};
        return ::fstat(fd, &st) == 0 ? static_cast<uint64_t>(st.st_size) : 0;
    }
};
inline bool readAll(int fd, uint64_t off, uint8_t* p, size_t n) {
    while (n > 0) {
        const ssize_t k = ::pread(fd, p, n, static_cast<off_t>(off));
        if (k <= 0) return false;
        p += k; off += static_cast<uint64_t>(k); n -= static_cast<size_t>(k);
    }
    return true;
}
inline bool writeAll(int fd, uint64_t off, const uint8_t* p, size_t n) {
    while (n > 0) {
        const ssize_t k = ::pwrite(fd, p, n, static_cast<off_t>(off));
        if (k <= 0) return false;
        p += k; off += static_cast<uint64_t>(k); n -= static_cast<size_t>(k);
    }
    return true;
}
inline bool copyBytes(int from, int to, uint64_t at, uint64_t end) {
    std::vector<uint8_t> buf(1u << 18);
    while (at < end) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(buf.size(), end - at));
        if (!readAll(from, at, buf.data(), n) || !writeAll(to, at, buf.data(), n)) return false;
        at += n;
    }
    return true;
}
inline bool sameBytes(int a, int b, uint64_t end) {
    std::vector<uint8_t> x(1u << 18), y(1u << 18);
    for (uint64_t at = 0; at < end;) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(x.size(), end - at));
        if (!readAll(a, at, x.data(), n) || !readAll(b, at, y.data(), n) || std::memcmp(x.data(), y.data(), n) != 0) return false;
        at += n;
    }
    return true;
}
}  // namespace detail

/** Copia um ficheiro inteiro (até [end], ou todo), com o destino trocado só no fim. */
inline bool copyFile(const std::string& from, const std::string& to, uint64_t end = ~uint64_t{0}) {
    const std::string tmp = to + ".tmp";
    bool ok = false;
    {
        const detail::Fd a(from, O_RDONLY), b(tmp, O_RDWR | O_CREAT | O_TRUNC);
        if (!a.ok()) { ::unlink(tmp.c_str()); return false; }
        const uint64_t size = a.size();
        if (end == ~uint64_t{0}) end = size;
        ok = b.ok() && end <= size && detail::copyBytes(a.fd, b.fd, 0, end) && ::fsync(b.fd) == 0;
    }
    ok = ok && std::rename(tmp.c_str(), to.c_str()) == 0;
    if (!ok) ::unlink(tmp.c_str());
    else pfile::syncFolderOf(to);
    return ok;
}

/** Há versões anteriores do ficheiro [path] ao lado dele? */
inline bool littered(const std::string& path) { return ::access((path + ".bak").c_str(), F_OK) == 0 || ::access((path + ".compact").c_str(), F_OK) == 0; }
/** Larga as versões anteriores do ficheiro [path], se ele e a cópia estiverem inteiros e a par. */
inline void sweep(const std::string& path) {
    const std::string old[] = {path + ".bak", path + ".compact"};
    const detail::Fd a(path, O_RDONLY), b(copyOf(path), O_RDONLY);
    if (!a.ok() || !b.ok() || a.size() != b.size() || !detail::sameBytes(a.fd, b.fd, a.size())) return;
    pfile::Journal j;
    if (!j.open(path, false) || j.index().corrupt || j.index().badHeader) return;
    for (const std::string& o : old) ::unlink(o.c_str());
}

/** Deita fora uma pasta com tudo o que tiver. */
inline void clear(const std::string& folder) {
    if (DIR* d = ::opendir(folder.c_str())) {
        while (const dirent* e = ::readdir(d)) {
            const std::string n = e->d_name, path = folder + "/" + n;
            if (n == "." || n == "..") continue;
            struct stat st{};
            if (::lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) clear(path); else ::unlink(path.c_str());
        }
        ::closedir(d);
    }
    ::rmdir(folder.c_str());
}

class Keeper {
public:
    Keeper() = default;
    Keeper(const Keeper&) = delete;
    Keeper& operator=(const Keeper&) = delete;
    ~Keeper() {
        {
            std::lock_guard<std::mutex> g(m_);
            quit_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();  // acaba primeiro o que foi pedido
    }

    /** O ficheiro [path] está confirmado até [end]. */
    void follow(const std::string& path, uint64_t end, uint32_t lineage) {
        {
            std::lock_guard<std::mutex> g(m_);
            jobs_[path] = Job{end, lineage};
            if (!worker_.joinable()) worker_ = std::thread([this]() { loop(); });
        }
        wake_.notify_one();
    }
    /** O projeto [path] fechou-se: tira-lhe os ficheiros guardados [unused], que já ninguém usa, e reescreve-o sem o que ficou para trás. */
    void slim(const std::string& path, std::vector<uint64_t> unused) {
        {
            std::lock_guard<std::mutex> g(m_);
            slims_[path] = std::move(unused);
            if (!worker_.joinable()) worker_ = std::thread([this]() { loop(); });
        }
        wake_.notify_one();
    }
    /** Ao abrir a app, com o projeto fechado: larga o que uma gravação deixou a meio, e as versões antigas. */
    void tidy(const std::string& path) {
        ::unlink((copyOf(path) + ".tmp").c_str());
        if (!littered(path)) return;
        {
            std::lock_guard<std::mutex> g(m_);
            sweeps_.insert(path);
            if (!worker_.joinable()) worker_ = std::thread([this]() { loop(); });
        }
        wake_.notify_one();
    }
    /** Deita fora a pasta [folder] no fio das cópias, a seguir ao que ele estiver a fazer: nenhuma cópia reaparece depois, e ninguém espera. */
    void discard(const std::string& folder) {
        {
            std::lock_guard<std::mutex> g(m_);
            const std::string in = folder + "/";
            for (auto it = jobs_.begin(); it != jobs_.end();) if (it->first.compare(0, in.size(), in) == 0) it = jobs_.erase(it); else ++it;
            for (auto it = slims_.begin(); it != slims_.end();) if (it->first.compare(0, in.size(), in) == 0) it = slims_.erase(it); else ++it;
            drops_.push_back(folder);
            if (!worker_.joinable()) worker_ = std::thread([this]() { loop(); });
        }
        wake_.notify_one();
    }
    /** Espera que não haja nada a fazer com [path] (antes de o abrir, mudar de sítio ou recuperar). */
    void settle(const std::string& path) {
        std::unique_lock<std::mutex> g(m_);
        slims_.erase(path);  // o que não faz falta e ainda não começou não se espera: fica para quando se voltar a fechar
        sweeps_.erase(path);
        idle_.wait(g, [&]() { return !jobs_.count(path) && now_ != path && std::find(drops_.begin(), drops_.end(), path) == drops_.end(); });
        known_.erase(path);
    }
    /** A última cópia de [path] ficou por fazer? (sem espaço, por exemplo) */
    bool failing(const std::string& path) const {
        std::lock_guard<std::mutex> g(m_);
        return failed_.count(path) != 0;
    }

private:
    struct Job { uint64_t end = 0; uint32_t lineage = 0; };

    void loop() {
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [this]() { return quit_ || !jobs_.empty() || !slims_.empty() || !sweeps_.empty() || !drops_.empty(); });
            if (!drops_.empty()) {
                const std::string folder = drops_.front(), in = folder + "/";
                for (auto it = known_.begin(); it != known_.end();) if (it->first.compare(0, in.size(), in) == 0) it = known_.erase(it); else ++it;
                for (auto it = failed_.begin(); it != failed_.end();) if (it->first.compare(0, in.size(), in) == 0) it = failed_.erase(it); else ++it;
                g.unlock();
                clear(folder);
                g.lock();
                drops_.erase(drops_.begin());
                idle_.notify_all();
                continue;
            }
            if (jobs_.empty() && !slims_.empty()) {
                const auto first = slims_.begin();
                now_ = first->first;
                const std::string path = first->first;
                const std::vector<uint64_t> unused = std::move(first->second);
                slims_.erase(first);
                g.unlock();
                Job job;
                const bool changed = lighten(path, unused, &job);
                g.lock();
                if (changed && !jobs_.count(path)) jobs_[path] = job;  // a cópia a seguir, e só então se larga a anterior
                now_.clear();
                idle_.notify_all();
                continue;
            }
            if (jobs_.empty() && !sweeps_.empty()) {
                now_ = *sweeps_.begin();
                const std::string path = now_;
                sweeps_.erase(sweeps_.begin());
                g.unlock();
                sweep(path);
                g.lock();
                now_.clear();
                idle_.notify_all();
                continue;
            }
            if (jobs_.empty()) return;
            const std::string path = jobs_.begin()->first;
            const Job job = jobs_.begin()->second;
            jobs_.erase(jobs_.begin());
            now_ = path;
            const auto k = known_.find(path);
            const Job had = k == known_.end() ? Job{} : k->second;
            g.unlock();
            const bool ok = copy(path, job, had);
            g.lock();
            now_.clear();
            if (ok) { known_[path] = job; failed_.erase(path); }
            else { known_.erase(path); failed_[path] = true; }
            idle_.notify_all();
        }
    }

    /** Sem [unused] e sem versões antigas. Escreve-se ao lado e troca-se no fim: se falhar, fica tudo como estava. */
    static bool lighten(const std::string& path, const std::vector<uint64_t>& unused, Job* job) {
        pfile::Journal j;
        if (!j.open(path, false) || !j.writable()) return false;
        for (const uint64_t k : unused) j.remove(pfile::Blob, k);
        if (j.hasStaged() && !j.commit()) return false;
        const std::string tmp = path + ".compact";
        const bool made = j.compactTo(tmp);
        j.close();
        if (!made || !pfile::Journal::replaceFile(tmp, path, "")) ::unlink(tmp.c_str());
        if (!j.open(path, false)) return false;
        *job = Job{j.index().committedEnd, j.index().lineage};
        return true;
    }

    /** [had]: o que já se sabe que a cópia tem (nesta sessão); vazio = é preciso conferir. */
    static bool copy(const std::string& path, const Job& job, const Job& had) {
        const detail::Fd a(path, O_RDONLY);
        if (!a.ok()) return false;
        uint8_t h[pfile::kFileHeader];
        if (!detail::readAll(a.fd, 0, h, sizeof h) || pfile::rd32(h + 12) != job.lineage) return true;  // já é outro: vem aí outro pedido
        const bool synced = ::fsync(a.fd) == 0;
        {
            const detail::Fd b(copyOf(path), O_RDWR);
            if (b.ok()) {
                uint8_t k[pfile::kFileHeader];
                const uint64_t size = b.size();
                if (size <= job.end && detail::readAll(b.fd, 0, k, sizeof k) && std::memcmp(h, k, sizeof h) == 0 &&
                    ((had.lineage == job.lineage && had.end == size) || detail::sameBytes(a.fd, b.fd, size)))
                    return detail::copyBytes(a.fd, b.fd, size, job.end) && ::fsync(b.fd) == 0 && synced;
            }
        }
        return copyFile(path, copyOf(path), job.end) && synced;
    }

    mutable std::mutex m_;
    std::condition_variable wake_, idle_;
    std::map<std::string, Job> jobs_, known_;
    std::map<std::string, bool> failed_;
    std::map<std::string, std::vector<uint64_t>> slims_;  // projetos fechados a pôr mais leves
    std::set<std::string> sweeps_;  // projetos com versões antigas ao lado
    std::vector<std::string> drops_;  // pastas a deitar fora
    std::string now_;
    bool quit_ = false;
    std::thread worker_;
};

/** O guarda de toda a aplicação. */
inline Keeper& keeper() {
    static Keeper k;
    return k;
}

}  // namespace studio::safety
