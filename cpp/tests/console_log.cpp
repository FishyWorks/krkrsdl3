#include "ConsoleLog.h"
#include <cstdio>
#include <thread>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s\n", #expr); return 1; } } while (false)

int main()
{
    using namespace krkrsdl3;
    ConsoleLog log;
    ConsoleSnapshot view;
    log.append("ignored", true);
    log.enable(true);
    log.append("11:00:01 First", false);
    log.append("11:00:02 Second\nnext line", true);
    CHECK(log.refresh(view));
    CHECK(view.entries.size() == 2 && !log.refresh(view));
    CHECK(view.entries.front().text == "11:00:01 First");
    CHECK(view.entries.back().important && !view.entries.front().important);
    CHECK(view.filteredText("SECOND", false) == "11:00:02 Second\nnext line\n");
    CHECK(view.filteredText("first", true).empty());
    view.clear();
    CHECK(!log.refresh(view) && view.entries.empty());
    ConsoleSnapshot independent;
    CHECK(log.refresh(independent) && independent.entries.size() == 2);
    for (size_t i = 0; i < ConsoleLog::maxEntries + 5; ++i)
        log.append("roll", false);
    CHECK(log.refresh(view) && view.entries.size() == ConsoleLog::maxEntries);
    CHECK(view.dropped == 5);
    view.clear();
    const std::string large = std::string(ConsoleLog::maxLineBytes - 1, 'x') + "\xE6\x97\xA5";
    for (size_t i = 0; i < ConsoleLog::maxBytes / ConsoleLog::maxLineBytes + 3; ++i)
        log.append(large, false);
    CHECK(log.refresh(view) && view.dropped > 0);
    CHECK(view.entries.back().text == large.substr(0, ConsoleLog::maxLineBytes - 1));
    CHECK(view.entries.back().truncated);
    CHECK(view.filteredText("", false).find("[truncated]") != std::string::npos);
    log.enable(false);
    log.enable(true);
    CHECK(log.refresh(view) && view.entries.empty() && view.dropped == 0);
    ConsoleSnapshot threads;
    auto writer = [&log]() {
        for (int i = 0; i < 500; ++i)
            log.append("background", false);
    };
    std::thread worker(writer);
    writer();
    log.refresh(threads);
    worker.join();
    log.refresh(threads);
    CHECK(threads.entries.size() == 1000 && threads.dropped == 0);
    return 0;
}
