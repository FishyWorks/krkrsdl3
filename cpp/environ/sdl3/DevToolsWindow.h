#pragma once

#include "../RuntimeSnapshot.h"
#include "../ConsoleLog.h"
#include <SDL3/SDL.h>

struct ImGuiContext;

namespace krkrsdl3
{
class DevToolsWindow
{
public:
    DevToolsWindow() = default;
    DevToolsWindow(const DevToolsWindow&) = delete;
    DevToolsWindow& operator=(const DevToolsWindow&) = delete;
    ~DevToolsWindow() { shutdown(); }

    // The game owns its window. Call shutdown before tearing down SDL.
    void enable(SDL_Window* game);
    // True only for events that must not reach the game or its input dialog.
    bool handleEvent(const SDL_Event& event);
    bool visible() const;
    void render(const RuntimeSnapshot& snapshot);
    void shutdown();

private:
    void toggle();
    void drawConsole();

    SDL_Window* game_ = nullptr;
    SDL_Window* panel_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    ImGuiContext* context_ = nullptr;
    double lastDrawMs_ = 0;
    ConsoleSnapshot logs_;
    char search_[256]{};
    bool importantOnly_ = false;
    std::string filtered_;
};

DevToolsWindow& desktopTools();
}
