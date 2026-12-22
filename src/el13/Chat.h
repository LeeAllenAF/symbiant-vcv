#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace el13 {

// The talk between the player and EL13. The player types on the panel; a companion on this computer, which holds the
// conversation with the AI, asks for what was typed and brings the answer back as it is written. Knows nothing of Rack.
class Chat
{
public:
    struct Line
    {
        int id;
        bool isPlayer;
        std::string text;
        bool isOpen; // still being written
    };

    struct Typed
    {
        int id;
        std::string text;
        std::vector<std::string> selected; // what the player had selected: what "this" means
    };

    // -- from Rack's window --

    void type(const std::string& text, const std::vector<std::string>& selected)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closeLine();
            add(true, cut(text), false);
            typed_.push_back({ lines_.back().id, lines_.back().text, selected });
            if (typed_.size() > kMost)
                typed_.pop_front();
        }
        changed_.notify_all();
    }

    int version() const { return version_; }

    std::vector<Line> lines()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return std::vector<Line>(lines_.begin(), lines_.end());
    }

    std::string doing()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return doing_;
    }

    // Whether a companion is asking, or has asked a moment ago.
    bool isHeard()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return asking_ > 0 || Clock::now() - lastAsked_ < std::chrono::seconds(5);
    }

    bool wasHeard() const { return wasHeard_; } // ever, since the patch was opened

    bool isWaiting() // for an answer to what the player typed last
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return !lines_.empty() && lines_.back().isPlayer;
    }

    // -- from the connections --

    // What the player has typed after the one with this id; with -1, what no one has been given yet. Waits for it.
    std::vector<Typed> next(int after, double seconds)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto isNew = [&] { return isClosed_ || (!typed_.empty() && typed_.back().id > (after < 0 ? given_ : after)); };
        ++asking_;
        wasHeard_ = true;
        changed_.wait_for(lock, std::chrono::duration<double>(seconds), isNew);
        --asking_;
        lastAsked_ = Clock::now();
        std::vector<Typed> all;
        for (const Typed& t : typed_)
            if (t.id > (after < 0 ? given_ : after))
                all.push_back(t);
        if (!all.empty() && all.back().id > given_)
            given_ = all.back().id;
        return all;
    }

    // More of EL13's answer. `more` leaves the line open for what follows; `doing` is what it is busy with.
    void say(const std::string& text, bool more, const std::string& doing)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!text.empty())
        {
            if (lines_.empty() || lines_.back().isPlayer || !lines_.back().isOpen)
                add(false, "", true);
            if (lines_.back().text.size() + text.size() <= kLongest) // what is longer is left out
                lines_.back().text += text;
        }
        if (!more)
            closeLine();
        doing_ = doing.substr(0, 80);
        ++version_;
    }

    void close() // lets go of who waits
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            isClosed_ = true;
        }
        changed_.notify_all();
    }

private:
    using Clock = std::chrono::steady_clock;
    const std::size_t kLongest = 16 * 1024, kMost = 200;

    std::string cut(std::string s) const // to the longest, and never through the middle of a letter
    {
        if (s.size() > kLongest)
        {
            s.resize(kLongest);
            while (!s.empty() && (s.back() & 0xC0) == 0x80)
                s.pop_back();
            if (!s.empty() && (s.back() & 0x80))
                s.pop_back();
        }
        return s;
    }

    void add(bool isPlayer, const std::string& text, bool isOpen)
    {
        lines_.push_back({ ++lastId_, isPlayer, text, isOpen });
        if (lines_.size() > kMost)
            lines_.pop_front();
        ++version_;
    }

    void closeLine()
    {
        if (!lines_.empty() && lines_.back().isOpen)
        {
            lines_.back().isOpen = false;
            ++version_;
        }
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Line> lines_;
    std::deque<Typed> typed_;
    std::string doing_;
    Clock::time_point lastAsked_ = Clock::now() - std::chrono::hours(1);
    int lastId_ = 0, given_ = 0, asking_ = 0;
    std::atomic<int> version_ { 0 };
    std::atomic<bool> wasHeard_ { false };
    bool isClosed_ = false;
};

} // namespace el13
