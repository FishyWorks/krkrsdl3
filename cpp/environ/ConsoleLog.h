#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>

namespace krkrsdl3
{
struct ConsoleEntry
{
    std::string text;
    bool important;
    bool truncated;

    bool matches(std::string_view query, bool importantOnly) const
    {
        if (importantOnly && !important)
            return false;
        // Fold ASCII only. Non-ASCII UTF-8 sequences match verbatim.
        auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : int(c); };
        return query.empty() || std::search(text.begin(), text.end(), query.begin(), query.end(),
            [fold](char a, char b) { return fold(a) == fold(b); }) != text.end();
    }
};

struct ConsoleSnapshot
{
    std::deque<ConsoleEntry> entries;
    std::uint64_t session = 0, next = 0, dropped = 0;

    void clear()
    {
        entries.clear();
        dropped = 0; // Keep the cursor. Other readers and engine logs are unchanged.
    }

    std::string filteredText(std::string_view query, bool importantOnly) const
    {
        std::string result;
        for (const auto& entry : entries)
        {
            if (!entry.matches(query, importantOnly))
                continue;
            result += entry.text;
            if (entry.truncated)
                result += " [truncated]";
            result += '\n';
        }
        return result;
    }
};

// Only formatted strings cross this boundary. No engine or UI calls under the lock.
class ConsoleLog
{
public:
    static constexpr size_t maxEntries = 2048;
    static constexpr size_t maxBytes = 1024 * 1024;
    static constexpr size_t maxLineBytes = 8192;

    void enable(bool enabled)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        enabled_ = enabled;
        entries_.clear();
        bytes_ = 0;
        next_ = 0;
        ++session_;
    }

    void append(std::string_view text, bool important)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!enabled_)
            return;
        size_t length = (std::min)(text.size(), maxLineBytes);
        if (length < text.size())
            while (length && (text[length] & 0xc0) == 0x80)
                --length;
        entries_.push_back({std::string(text.substr(0, length)), important, length < text.size()});
        bytes_ += length;
        ++next_;
        while (entries_.size() > maxEntries || bytes_ > maxBytes)
        {
            bytes_ -= entries_.front().text.size();
            entries_.pop_front();
        }
    }

    bool refresh(ConsoleSnapshot& view)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool reset = view.session != session_;
        if (reset)
        {
            view.clear();
            view.session = session_;
            view.next = 0;
        }
        if (!reset && view.next == next_)
            return false;
        const auto first = next_ - entries_.size();
        const auto start = view.next - view.entries.size();
        if (first > start)
        {
            view.dropped += first - start;
            while (!view.entries.empty() && view.next - view.entries.size() < first)
                view.entries.pop_front();
        }
        const auto offset = view.next > first ? view.next - first : 0;
        view.entries.insert(view.entries.end(), entries_.begin() + offset, entries_.end());
        view.next = next_;
        return true;
    }

private:
    std::mutex mutex_;
    std::deque<ConsoleEntry> entries_;
    size_t bytes_ = 0;
    std::uint64_t session_ = 0, next_ = 0;
    bool enabled_ = false;
};

inline ConsoleLog& consoleLog()
{
    static ConsoleLog log;
    return log;
}
}
