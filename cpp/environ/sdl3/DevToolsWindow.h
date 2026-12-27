#pragma once

#include "../RuntimeSnapshot.h"
#include "../LayerSnapshot.h"
#include "../ConsoleLog.h"
#include <SDL3/SDL.h>
#ifdef _WIN32
#include <memory>
#include <vector>
#endif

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
    using LayerSource = decltype(&captureLayers);
    // Optional pixel readback happens before Present invalidates the backbuffer.
    // The caller owns the returned surface.
    void render(const RuntimeSnapshot& snapshot, LayerSource capture = nullptr,
                SDL_Surface** readback = nullptr);
    void shutdown();

private:
    void toggle();
    void releaseGraphics();
    void destroyPanel();
    void drawConsole();
    void drawLayers();
    void updateScale(bool fitWindow = false);
    void loadFonts();

    SDL_Window* game_ = nullptr;
    SDL_Window* panel_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    ImGuiContext* context_ = nullptr;
    double lastDrawMs_ = 0;
    float scale_ = 0;
    std::string fonts_;
#ifdef _WIN32
    // ImGui 1.92 reads font data on demand until the atlas is destroyed.
    std::vector<std::unique_ptr<void, void (*)(void*)>> fontViews_;
#endif
    bool fontFallback_ = false;
    ConsoleSnapshot logs_;
    char search_[256]{};
    bool importantOnly_ = false;
    std::string filtered_;
    LayerSnapshot layers_;
    LayerSelection selected_;
    std::uint64_t session_ = 0;
    Uint64 nextSample_ = 0;
    int requestedTab_ = 0;
};

DevToolsWindow& desktopTools();
}
