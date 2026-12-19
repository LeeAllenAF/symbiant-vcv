#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "Server.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>

namespace el13 {

namespace {

const std::size_t kLongestHead = 64 * 1024, kLongestBody = 8 * 1024 * 1024, kMostConnections = 16;
const int kIdleSeconds = 60;

#ifdef _WIN32
using Socket = SOCKET;
void close(Socket s) { closesocket(s); }
#else
using Socket = int;
void close(Socket s) { ::close(s); }
#endif

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trimmed(const std::string& s)
{
    const auto from = s.find_first_not_of(" \t\r"), to = s.find_last_not_of(" \t\r");
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
}

// Waits a little for something to read, so that a thread notices when it should end.
bool isReady(Socket s)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    timeval wait;
    wait.tv_sec = 0;
    wait.tv_usec = 100 * 1000;
    return select(static_cast<int>(s) + 1, &set, nullptr, nullptr, &wait) > 0;
}

bool sendAll(Socket s, const std::string& text)
{
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    std::size_t sent = 0;
    while (sent < text.size())
    {
        const auto n = send(s, text.data() + sent, static_cast<int>(std::min<std::size_t>(text.size() - sent, 1 << 20)), flags);
        if (n <= 0)
            return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

const char* nameOf(int status)
{
    switch (status)
    {
        case 200: return "OK";
        case 202: return "Accepted";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 411: return "Length Required";
        case 413: return "Content Too Large";
        case 415: return "Unsupported Media Type";
        default: return "Error";
    }
}

std::string written(const Response& r, bool isLast)
{
    return "HTTP/1.1 " + std::to_string(r.status) + " " + nameOf(r.status) + "\r\nContent-Type: " + r.type + "\r\nContent-Length: " + std::to_string(r.body.size())
         + "\r\nCache-Control: no-store\r\nConnection: " + (isLast ? "close" : "keep-alive") + "\r\n\r\n" + r.body;
}

Response problem(int status, const std::string& why)
{
    Response r;
    r.status = status;
    r.body = "{\"error\": {\"code\": \"http\", \"message\": \"" + why + "\"}}";
    return r;
}

// Answers for the last time. What the other side is still sending is read and dropped, or the system would throw the answer
// away with it.
void part(Socket s, const Response& last)
{
    if (!sendAll(s, written(last, true)))
        return;
    shutdown(s, 1); // nothing more from here
    char dropped[4096];
    for (int i = 0; i < 64 && isReady(s) && recv(s, dropped, sizeof dropped, 0) > 0; ++i)
    {
    }
}

bool isFromHere(const Request& request)
{
    if (request.headers.count("origin"))
        return false;
    std::string host = lower(request.header("host"));
    const auto colon = host.find(':');
    if (colon != std::string::npos)
        host = host.substr(0, colon);
    return host == "127.0.0.1" || host == "localhost";
}

} // namespace

bool Server::start(int port, Handler handler)
{
    stop();
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        return false;
#endif
    const Socket s = socket(AF_INET, SOCK_STREAM, 0);
    const int on = 1;
#ifdef _WIN32
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&on), sizeof on); // or two programs could share it
#else
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
#endif
    sockaddr_in here {};
    here.sin_family = AF_INET;
    here.sin_port = htons(static_cast<std::uint16_t>(port));
    here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, reinterpret_cast<sockaddr*>(&here), sizeof here) != 0 || listen(s, 8) != 0)
    {
        close(s);
#ifdef _WIN32
        WSACleanup();
#endif
        return false;
    }
    socket_ = static_cast<std::intptr_t>(s);
    handler_ = std::move(handler);
    stopping_ = false;
    running_ = true;
    thread_ = std::thread([this] { accept(); });
    return true;
}

void Server::stop()
{
    if (!running_)
        return;
    stopping_ = true;
    thread_.join();
    for (auto& c : connections_)
        c.thread.join();
    connections_.clear();
    close(static_cast<Socket>(socket_));
#ifdef _WIN32
    WSACleanup();
#endif
    running_ = false;
}

void Server::accept()
{
    const Socket listening = static_cast<Socket>(socket_);
    while (!stopping_)
    {
        for (auto it = connections_.begin(); it != connections_.end();)
            if (it->isDone)
            {
                it->thread.join();
                it = connections_.erase(it);
            }
            else
                ++it;
        if (!isReady(listening))
            continue;
        const Socket s = ::accept(listening, nullptr, nullptr);
        if (s == static_cast<Socket>(-1))
            continue;
        if (connections_.size() >= kMostConnections)
        {
            close(s);
            continue;
        }
#ifdef SO_NOSIGPIPE
        const int on = 1;
        setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        connections_.emplace_back();
        Connection& c = connections_.back();
        c.thread = std::thread([this, s, &c] {
            serve(static_cast<std::intptr_t>(s));
            c.isDone = true;
        });
    }
}

void Server::serve(std::intptr_t socket)
{
    const Socket s = static_cast<Socket>(socket);
    std::string waiting; // read, and not yet used
    auto last = std::chrono::steady_clock::now();
    // Reads until `isEnough`; false when the other side has gone, is too slow, or the server ends.
    const auto readUntil = [&](const std::function<bool()>& isEnough) {
        char block[16384];
        while (!isEnough())
        {
            if (stopping_ || std::chrono::steady_clock::now() - last > std::chrono::seconds(kIdleSeconds))
                return false;
            if (!isReady(s))
                continue;
            const auto n = recv(s, block, sizeof block, 0);
            if (n <= 0)
                return false;
            waiting.append(block, static_cast<std::size_t>(n));
            last = std::chrono::steady_clock::now();
        }
        return true;
    };

    for (bool isLast = false; !isLast;)
    {
        std::size_t headEnd = std::string::npos;
        if (!readUntil([&] { return (headEnd = waiting.find("\r\n\r\n")) != std::string::npos || waiting.size() > kLongestHead; }))
            break;
        if (headEnd == std::string::npos)
        {
            part(s, problem(413, "the head is too long"));
            break;
        }
        Request request;
        const std::string head = waiting.substr(0, headEnd);
        waiting.erase(0, headEnd + 4);
        std::size_t at = head.find("\r\n");
        const std::string first = head.substr(0, at);
        const auto space = first.find(' '), second = first.find(' ', space + 1);
        if (space == std::string::npos || second == std::string::npos)
        {
            part(s, problem(400, "not HTTP"));
            break;
        }
        request.method = first.substr(0, space);
        request.path = first.substr(space + 1, second - space - 1);
        while (at != std::string::npos)
        {
            const std::size_t from = at + 2;
            at = head.find("\r\n", from);
            const std::string line = head.substr(from, at == std::string::npos ? at : at - from);
            const auto colon = line.find(':');
            if (colon != std::string::npos)
                request.headers[lower(trimmed(line.substr(0, colon)))] = trimmed(line.substr(colon + 1));
        }
        if (!isFromHere(request))
        {
            part(s, problem(403, "only programs on this computer are answered, and no web pages"));
            break;
        }
        if (request.headers.count("transfer-encoding"))
        {
            part(s, problem(411, "send the body with a Content-Length"));
            break;
        }
        const std::size_t length = std::strtoull(request.header("content-length").c_str(), nullptr, 10);
        if (length > kLongestBody)
        {
            part(s, problem(413, "the body is too long"));
            break;
        }
        if (lower(request.header("expect")) == "100-continue" && !sendAll(s, "HTTP/1.1 100 Continue\r\n\r\n"))
            break;
        if (!readUntil([&] { return waiting.size() >= length; }))
            break;
        request.body = waiting.substr(0, length);
        waiting.erase(0, length);
        isLast = lower(request.header("connection")) == "close";
        if (!sendAll(s, written(handler_(request), isLast)))
            break;
        last = std::chrono::steady_clock::now();
    }
    close(s);
}

} // namespace el13
