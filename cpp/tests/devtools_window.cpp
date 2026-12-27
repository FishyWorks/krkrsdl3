#include "DevToolsWindow.h"

#include <imgui.h>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#endif

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #condition, SDL_GetError()); \
    return false; } } while (false)

static SDL_Event key(SDL_WindowID id, SDL_EventType type, bool repeat = false)
{
    SDL_Event e{};
    e.key.type = type;
    e.key.windowID = id;
    e.key.scancode = SDL_SCANCODE_F12;
    e.key.repeat = repeat;
    return e;
}

#ifdef _WIN32
static bool nativeClose(SDL_Window* window, krkrsdl3::DevToolsWindow& tools, bool expectQuit)
{
    auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    CHECK(hwnd);
    std::printf("Sending WM_CLOSE to %s\n", SDL_GetWindowTitle(window));
    SendMessageW(hwnd, WM_CLOSE, 0, 0);
    SDL_PumpEvents();
    SDL_Event e{};
    int requests = 0, quits = 0;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1)
    {
        const bool consumed = tools.handleEvent(e);
        if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            CHECK(SDL_GetWindowFromEvent(&e) == window);
            CHECK(consumed == !expectQuit);
            ++requests;
        }
        if (e.type == SDL_EVENT_QUIT)
        {
            CHECK(!consumed);
            ++quits;
        }
    }
    CHECK(requests == 1 && quits == (expectQuit ? 1 : 0));
    std::printf("Close requests: %d, quit events: %d\n", requests, quits);
    return true;
}
#endif

static Uint64 engineHash(SDL_Window* panel)
{
    SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(panel), nullptr);
    if (!frame)
        return 0;
    Uint64 hash = 0;
    // Compare only the engine rows. The frame timings change on every draw.
    for (int y = 0; y < frame->h / 3; ++y)
    {
        const auto* pixels = static_cast<Uint8*>(frame->pixels) + y * frame->pitch;
        for (int x = 0; x < frame->w * SDL_BYTESPERPIXEL(frame->format); ++x)
            hash = hash * 31 + pixels[x];
    }
    SDL_DestroySurface(frame);
    return hash;
}

// Only run on the dummy driver, whose clipboard is local to the test process.
static bool exerciseConsole(krkrsdl3::DevToolsWindow& tools, SDL_WindowID id,
                            const krkrsdl3::RuntimeSnapshot& sample)
{
    auto draw = [&]() {
        for (int i = 0; i < 3; ++i)
            tools.render(sample);
    };
    auto click = [&](float x, float y) {
        SDL_Event e{};
        e.motion.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.windowID = id;
        e.motion.x = x;
        e.motion.y = y;
        CHECK(tools.handleEvent(e));
        draw();
        e = {};
        e.button.windowID = id;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        CHECK(tools.handleEvent(e));
        draw();
        e.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
        CHECK(tools.handleEvent(e));
        draw();
        return true;
    };
    auto copy = [&]() {
        CHECK(click(68, 128));
        return true;
    };
    auto copied = []() {
        char* value = SDL_GetClipboardText();
        std::string text = value ? value : "";
        SDL_free(value);
        return text;
    };
    auto& log = krkrsdl3::consoleLog();
    log.append("12:00:00 Load 100%", false);
    log.append("12:00:01 Load map", true);
    log.append("12:00:02 Other", true);
    CHECK(click(145, 56)); // Console tab
    CHECK(copy());
    CHECK(copied() == "12:00:00 Load 100%\n12:00:01 Load map\n12:00:02 Other\n");
    CHECK(click(55, 94)); // Search
    SDL_Event text{};
    text.text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = id;
    text.text.text = "load";
    CHECK(tools.handleEvent(text));
    draw();
    CHECK(copy());
    CHECK(copied() == "12:00:00 Load 100%\n12:00:01 Load map\n");
    CHECK(click(610, 94)); // Important only
    CHECK(copy());
    CHECK(copied() == "12:00:01 Load map\n");
    CHECK(click(210, 128)); // Clear view
    log.append("12:00:03 Load again", true);
    draw();
    CHECK(copy());
    CHECK(copied() == "12:00:03 Load again\n");
    return true;
}

static bool exercise(SDL_Window* game)
{
    using krkrsdl3::DevToolsWindow;
    const auto gameId = SDL_GetWindowID(game);
    DevToolsWindow tools;
    CHECK(!tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
    tools.enable(game);
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    CHECK(windows && count == 2);
    auto* panel = windows[0] == game ? windows[1] : windows[0];
    SDL_free(windows);
    const auto panelId = SDL_GetWindowID(panel);
    CHECK(panelId != gameId && SDL_GetRenderer(panel));
    krkrsdl3::RuntimeSnapshot sample{"0.0.7", "vulkan", 320, 180, 640, 360};
    tools.render(sample);
    tools.render(sample);
    const auto first = engineHash(panel);
    CHECK(first);
    tools.render(sample);
    CHECK(first == engineHash(panel));
    sample.backend = "software";
    tools.render(sample);
    const auto changed = engineHash(panel);
    CHECK(changed && first != changed);
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0)
        CHECK(exerciseConsole(tools, panelId, sample));
    CHECK(ImGui::GetCurrentContext() == nullptr);
    CHECK(tools.handleEvent(key(panelId, SDL_EVENT_KEY_DOWN, true)));
    CHECK(tools.handleEvent(key(panelId, SDL_EVENT_KEY_UP)));
    CHECK(!(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN));
    // A second top-level window suppresses SDL's last-window quit event.
    CHECK(SDL_GetWindowParent(panel) == game);
    CHECK(SDL_HideWindow(game));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(SDL_ShowWindow(game));
    CHECK(!(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN));

    auto* dialog = SDL_CreateWindow("Input", 160, 90, SDL_WINDOW_HIDDEN);
    CHECK(dialog);
    CHECK(!tools.handleEvent(key(SDL_GetWindowID(dialog), SDL_EVENT_KEY_DOWN)));
    SDL_DestroyWindow(dialog);
    auto ordinary = key(panelId, SDL_EVENT_KEY_DOWN);
    ordinary.key.scancode = SDL_SCANCODE_A;
    CHECK(tools.handleEvent(ordinary));
    ordinary.key.windowID = gameId;
    CHECK(!tools.handleEvent(ordinary));

    SDL_Event click{};
    click.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.windowID = panelId;
    CHECK(tools.handleEvent(click));
    click.button.windowID = gameId;
    CHECK(!tools.handleEvent(click));
    SDL_Event text{};
    text.text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = panelId;
    text.text.text = "search";
    CHECK(tools.handleEvent(text));
    text.text.windowID = gameId;
    CHECK(!tools.handleEvent(text));

    SDL_Event close{};
    close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = gameId;
    CHECK(!tools.handleEvent(close));
    close.window.windowID = panelId;
    CHECK(tools.handleEvent(close));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(SDL_HideWindow(game) && SDL_ShowWindow(game));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(SDL_GetWindowFromID(gameId) == game);
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
    CHECK(!(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN));
    CHECK(tools.handleEvent(key(panelId, SDL_EVENT_KEY_DOWN)));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_UP)));
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
#ifdef _WIN32
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "windows") == 0)
    {
        CHECK(nativeClose(panel, tools, false));
        CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
        CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
        CHECK(!(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN));
        CHECK(nativeClose(game, tools, true));
    }
#endif
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    CHECK(!tools.handleEvent(quit));
    tools.shutdown();
    CHECK(SDL_GetWindowFromID(panelId) == nullptr);
    CHECK(SDL_GetWindowFromID(gameId) == game);
    CHECK(!tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
    return true;
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const char* driver = SDL_GetCurrentVideoDriver();
    std::printf("SDL video driver: %s\n", driver);
    if (argc > 1 && SDL_strcmp(driver, argv[1]) != 0)
    {
        SDL_Quit();
        return 1;
    }
    SDL_Window* game = SDL_CreateWindow("Game", 320, 180, 0);
    const bool ok = game && exercise(game);
    SDL_DestroyWindow(game);
    SDL_Quit();
    std::puts(ok ? "Window test passed" : "Window test failed");
    return ok ? 0 : 1;
}
