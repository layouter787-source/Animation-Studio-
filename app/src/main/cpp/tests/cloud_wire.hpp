// Pedidos HTTP a esta máquina, para os testes da nuvem falarem com a cópia do servidor (servidor/testes/copia.mjs).
#pragma once
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>
#include <string>
#include "studio_cloud.hpp"
namespace wire {
inline studio::cloud::Reply send(const studio::cloud::Ask& a) {
    studio::cloud::Reply r;
    const std::string pre = "http://127.0.0.1:";
    if (a.url.compare(0, pre.size(), pre) != 0) return r;
    const size_t sl = a.url.find('/', pre.size());
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1;
    struct Close { int fd; ~Close() { ::close(fd); } } c{fd};
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    sockaddr_in to{};
    to.sin_family = AF_INET; to.sin_port = htons(static_cast<uint16_t>(std::atoi(a.url.c_str() + pre.size()))); to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&to), sizeof to) != 0) return r;
    std::string h = a.method + " " + a.url.substr(sl) + " HTTP/1.1\r\nHost: " + a.url.substr(7, sl - 7) + "\r\nConnection: close\r\n";
    for (const auto& [k, v] : a.heads) h += k + ": " + v + "\r\n";
    if (a.body) h += "Content-Length: " + std::to_string(a.body->size()) + "\r\n";
    h += "\r\n";
    if (a.body) h.append(reinterpret_cast<const char*>(a.body->data()), a.body->size());
    for (size_t at = 0; at < h.size();) { const ssize_t n = ::send(fd, h.data() + at, h.size() - at, MSG_NOSIGNAL); if (n <= 0) return r; at += static_cast<size_t>(n); }
    std::string in;
    char buf[65536];
    for (ssize_t n; (n = ::recv(fd, buf, sizeof buf, 0)) > 0;) in.append(buf, static_cast<size_t>(n));
    const size_t e = in.find("\r\n\r\n"), cl = in.find("content-length: ");
    if (e == std::string::npos || in.size() < 12) return r;
    if (cl != std::string::npos && cl < e && in.size() - e - 4 != std::strtoull(in.c_str() + cl + 16, nullptr, 10)) return r;
    r.code = std::atoi(in.c_str() + 9);
    r.body.assign(in.begin() + static_cast<std::ptrdiff_t>(e) + 4, in.end());
    return r;
}
inline std::string post(const std::string& base, const std::string& path, const std::string& body) { const studio::cloud::Bytes b(body.begin(), body.end()); const auto r = send({"POST", base + path, {}, &b}); return std::string(r.body.begin(), r.body.end()); }
}  // namespace wire
