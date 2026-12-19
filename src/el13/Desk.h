#pragma once

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <jansson.h>
#include <memory>
#include <mutex>
#include <string>

namespace el13 {

// Why something was not done: a code that stays the same, where in the request, and words.
struct Refused
{
    std::string code, where, why;
};

struct JsonDelete
{
    void operator()(json_t* j) const { json_decref(j); }
};
using Json = std::unique_ptr<json_t, JsonDelete>;

// Carries work from the threads of the connections to Rack's window, the only place where the patch may be touched.
class Desk
{
public:
    using Work = std::function<json_t*()>; // gives a new reference, or throws Refused

    // Waits for the answer. Work that has not begun after three seconds never will, so "busy" means nothing has changed.
    Json ask(Work work)
    {
        auto job = std::make_shared<Job>();
        job->work = std::move(work);
        std::unique_lock<std::mutex> lock(mutex_);
        if (isClosed_)
            throw Refused { "closed", "", "EL13 is being removed" };
        jobs_.push_back(job);
        changed_.wait_for(lock, std::chrono::seconds(3), [&] { return job->state != Job::waiting || isClosed_; });
        if (job->state == Job::waiting)
        {
            job->state = Job::dropped;
            throw Refused { "busy", "", "Rack's window is not answering: it may be closed, or a menu or a dialog open. Nothing has changed" };
        }
        changed_.wait(lock, [&] { return job->state == Job::done; });
        if (job->isRefused)
            throw job->refused;
        return std::move(job->answer);
    }

    void work() // from the window, every frame
    {
        for (;;)
        {
            std::shared_ptr<Job> job;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (jobs_.empty())
                    return;
                job = jobs_.front();
                jobs_.pop_front();
                if (job->state != Job::waiting)
                    continue;
                job->state = Job::running;
            }
            try
            {
                job->answer.reset(job->work());
            }
            catch (const Refused& r)
            {
                job->refused = r;
                job->isRefused = true;
            }
            {
                std::lock_guard<std::mutex> lock(mutex_);
                job->state = Job::done;
            }
            changed_.notify_all();
        }
    }

    void close()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            isClosed_ = true;
        }
        changed_.notify_all();
    }

private:
    struct Job
    {
        enum State { waiting, running, done, dropped } state = waiting;
        Work work;
        Json answer;
        Refused refused;
        bool isRefused = false;
    };
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::shared_ptr<Job>> jobs_;
    bool isClosed_ = false;
};

} // namespace el13
