#pragma once
// FROST PEDAL -- the smallest web server that can serve the phone page and answer its calls. POSIX sockets only, so it
// is the same file on the Mac and on the box. One connection at a time, "Connection: close"; a phone page needs no more.
#include <arpa/inet.h>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <netinet/in.h>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>

namespace frostpedal {

struct Request { std::string method, path; std::map<std::string, std::string> query; };
struct Response { int code = 200; std::string type = "application/json"; std::string body; };
using Handler = std::function<Response(const Request &)>;

inline std::string urlDecode(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            o += (char)std::stoi(s.substr(i + 1, 2), nullptr, 16); i += 2;
        } else o += s[i];
    }
    return o;
}

inline const char *mimeOf(const std::string &path) {
    auto ends = [&](const char *e) { size_t n = std::strlen(e); return path.size() >= n && path.compare(path.size() - n, n, e) == 0; };
    if (ends(".html")) return "text/html; charset=utf-8";
    if (ends(".js")) return "text/javascript; charset=utf-8";
    if (ends(".css")) return "text/css; charset=utf-8";
    if (ends(".json")) return "application/json";
    if (ends(".png")) return "image/png";
    if (ends(".jpg") || ends(".jpeg")) return "image/jpeg";
    if (ends(".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

// a file under root, or 404; nothing outside root is ever read
inline Response serveFile(const std::string &root, std::string path) {
    if (path.empty() || path == "/") path = "/index.html";
    if (path.find("..") != std::string::npos || path.find('\\') != std::string::npos) return {403, "text/plain", "no"};
    std::ifstream f(root + path, std::ios::binary);
    if (!f) return {404, "text/plain", "not found"};
    std::ostringstream ss; ss << f.rdbuf();
    return {200, mimeOf(path), ss.str()};
}

class Server {
public:
    ~Server() { stop(); }
    // bindAddr "127.0.0.1" = this computer only; "0.0.0.0" = anything on the same wifi (the phone)
    bool start(const char *bindAddr, int port, Handler h) {
        std::signal(SIGPIPE, SIG_IGN);
        handler = std::move(h);
        fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return false;
        int one = 1; ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port);
        if (::inet_pton(AF_INET, bindAddr, &a.sin_addr) != 1) return false;
        if (::bind(fd, (sockaddr *)&a, sizeof a) != 0 || ::listen(fd, 16) != 0) { ::close(fd); fd = -1; return false; }
        running = true;
        th = std::thread([this] { loop(); });
        return true;
    }
    void stop() {
        if (!running.exchange(false)) return;
        if (fd >= 0) { ::shutdown(fd, SHUT_RDWR); ::close(fd); fd = -1; }
        if (th.joinable()) th.join();
    }

private:
    void loop() {
        while (running) {
            int c = ::accept(fd, nullptr, nullptr);
            if (c < 0) { if (!running) break; continue; }
            timeval tv{2, 0}; ::setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            std::string req; char buf[4096];
            while (req.find("\r\n\r\n") == std::string::npos && req.size() < 16384) {
                ssize_t n = ::recv(c, buf, sizeof buf, 0);
                if (n <= 0) break;
                req.append(buf, (size_t)n);
            }
            Response r = answer(req);
            const char *msg = r.code == 200 ? "OK" : r.code == 404 ? "Not Found" : r.code == 400 ? "Bad Request" : "Error";
            char head[256];
            int hn = std::snprintf(head, sizeof head,
                "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                r.code, msg, r.type.c_str(), r.body.size());
            sendAll(c, head, (size_t)hn);
            sendAll(c, r.body.data(), r.body.size());
            ::close(c);
        }
    }
    Response answer(const std::string &req) {
        size_t e = req.find("\r\n");
        if (e == std::string::npos) return {400, "text/plain", "bad request"};
        std::istringstream line(req.substr(0, e));
        Request q; std::string target;
        line >> q.method >> target;
        size_t qm = target.find('?');
        q.path = urlDecode(target.substr(0, qm));
        if (qm != std::string::npos) {
            std::istringstream qs(target.substr(qm + 1)); std::string kv;
            while (std::getline(qs, kv, '&')) {
                size_t eq = kv.find('=');
                q.query[urlDecode(kv.substr(0, eq))] = eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
            }
        }
        return handler(q);
    }
    static void sendAll(int c, const char *p, size_t n) {
        while (n > 0) { ssize_t w = ::send(c, p, n, 0); if (w <= 0) return; p += w; n -= (size_t)w; }
    }
    int fd = -1;
    std::atomic<bool> running{false};
    std::thread th;
    Handler handler;
};

}  // namespace frostpedal
