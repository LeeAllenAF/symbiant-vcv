#pragma once

#include <atomic>
#include <functional>
#include <list>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace el13 {

struct Request
{
    std::string method, path, body;
    std::map<std::string, std::string> headers; // names in lower case
    std::string header(const std::string& name) const
    {
        const auto it = headers.find(name);
        return it == headers.end() ? std::string() : it->second;
    }
};

struct Response
{
    int status = 200;
    std::string type = "application/json", body;
};

// A small HTTP server for this computer's own programs. It binds to 127.0.0.1, and turns away web pages: any Origin, and a
// Host that is not this computer. It never connects to anything itself.
class Server
{
public:
    using Handler = std::function<Response(const Request&)>; // called on the thread of the connection

    ~Server() { stop(); }
    bool start(int port, Handler handler); // false when something else has the port
    void stop();                           // waits until every connection is closed
    bool isRunning() const { return running_; }

private:
    struct Connection
    {
        std::thread thread;
        std::atomic<bool> isDone { false };
    };
    void accept();
    void serve(std::intptr_t socket);

    std::intptr_t socket_ = -1;
    Handler handler_;
    std::thread thread_;
    std::atomic<bool> running_ { false }, stopping_ { false };
    std::list<Connection> connections_; // only the accepting thread touches it, until it has ended
};

} // namespace el13
