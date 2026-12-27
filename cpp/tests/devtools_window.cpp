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

static Uint64 regionHash(krkrsdl3::DevToolsWindow& tools, const krkrsdl3::RuntimeSnapshot& sample,
                         krkrsdl3::DevToolsWindow::LayerSource source = nullptr)
{
    SDL_Surface* frame = nullptr;
    tools.render(sample, source, &frame);
    if (!frame)
        return 0;
    Uint64 hash = 0;
    // Exclude changing frame numbers and timings from both regions.
    const bool inspector = source != nullptr;
    const int bpp = SDL_BYTESPERPIXEL(frame->format);
    const int start = inspector ? frame->w * 55 / 100 : 0;
    for (int y = inspector ? 130 : 0; y < (inspector ? frame->h : frame->h / 3); ++y)
    {
        const auto* pixels = static_cast<Uint8*>(frame->pixels) + y * frame->pitch;
        for (int x = start * bpp; x < frame->w * bpp; ++x)
            hash = hash * 31 + pixels[x];
    }
    SDL_DestroySurface(frame);
    return hash;
}

// Only run on the dummy driver, whose clipboard is local to the test process.
static bool exercisePanels(krkrsdl3::DevToolsWindow& tools, SDL_WindowID id,
                            const krkrsdl3::RuntimeSnapshot& sample)
{
    using namespace krkrsdl3;
    static int samples = 0;
    static bool replaced = false;
    auto source = [](std::uint64_t session, std::uint64_t frame, std::uint64_t now) {
        ++samples;
        return LayerSnapshot{session, frame, now, {
            {NodeKind::Window, 1, 0, 0, "Game", "Window"},
            {NodeKind::Manager, 2, 1, 1, {}, "Manager"},
            {NodeKind::Layer, 3, 2, 2, "Scene", "opaque"},
            {NodeKind::Layer, 4, 3, 3, "Cast", "alpha"},
            {NodeKind::Layer, replaced ? 9u : 5u, 4, 4, "Actor", "alpha"},
            {NodeKind::Layer, 6, 4, 4, "Actor", "alpha"},
            {NodeKind::Manager, 7, 1, 1, {}, "Manager"},
            {NodeKind::Layer, 8, 7, 2, "Overlay", "alpha"}
        }};
    };
    auto draw = [&]() {
        for (int i = 0; i < 3; ++i)
            tools.render(sample, source);
    };
    auto move = [&](float x, float y) {
        SDL_Event e{};
        e.motion.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.windowID = id;
        e.motion.x = x;
        e.motion.y = y;
        CHECK(tools.handleEvent(e));
        draw();
        return true;
    };
    auto click = [&](float x, float y) {
        CHECK(move(x, y));
        SDL_Event e{};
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
    CHECK(samples == 0);
    // The native candidate window should follow the caret in the tool, never the game.
    auto* panel = SDL_GetWindowFromID(id);
    auto* game = SDL_GetWindowParent(panel);
    const SDL_Rect original{11, 12, 13, 14};
    CHECK(SDL_SetTextInputArea(game, &original, 5));
    CHECK(click(250, 94));
    SDL_Rect start{}, end{}, untouched{};
    int cursor = 0;
    CHECK(SDL_GetTextInputArea(panel, &start, &cursor));
    const int x = start.x + cursor;
    CHECK(x > 0 && start.y > 56 && start.y < 128 && start.h > 0);
    SDL_Event editing{};
    editing.edit.type = SDL_EVENT_TEXT_EDITING;
    editing.edit.windowID = id;
    editing.edit.text = "zhong";
    CHECK(tools.handleEvent(editing));
    draw();
    CHECK(SDL_GetTextInputArea(panel, &end, &cursor));
    CHECK(end.x + cursor == x);
    // The first key after refocusing can arrive before the next UI frame
    // restarts SDL text input. A digit still belongs to the search field.
    SDL_Event focus{};
    focus.window.windowID = id;
    focus.window.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    CHECK(tools.handleEvent(focus));
    CHECK(!SDL_TextInputActive(panel));
    focus.window.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    CHECK(tools.handleEvent(focus));
    auto digit = key(id, SDL_EVENT_KEY_DOWN);
    digit.key.scancode = SDL_SCANCODE_3;
    digit.key.key = SDLK_3;
    CHECK(tools.handleEvent(digit));
    digit.type = SDL_EVENT_KEY_UP;
    CHECK(tools.handleEvent(digit));
    draw();
    CHECK(samples == 0);
    text.text.text = u8"3\u4e2d\u3042";
    CHECK(tools.handleEvent(text));
    draw();
    CHECK(SDL_GetTextInputArea(panel, &end, &cursor));
    CHECK(end.x + cursor > x && end.y == start.y);
    CHECK(SDL_GetTextInputArea(game, &untouched, &cursor));
    CHECK(SDL_RectsEqual(&original, &untouched) && cursor == 5);
    // A queued commit after F12 must not edit an invisible field on the next frame.
    CHECK(tools.handleEvent(key(id, SDL_EVENT_KEY_DOWN)));
    CHECK(!tools.visible() && !SDL_TextInputActive(panel));
    text.text.text = "late";
    CHECK(tools.handleEvent(text));
    CHECK(tools.handleEvent(key(SDL_GetWindowID(game), SDL_EVENT_KEY_DOWN)));
    log.append(u8"Load3\u4e2d\u3042", true);
    draw();
    CHECK(copy());
    CHECK(copied() == u8"Load3\u4e2d\u3042\n");
    CHECK(SDL_SetTextInputArea(game, nullptr, 0));
    auto select = [&](SDL_Scancode code) {
        auto e = key(id, SDL_EVENT_KEY_DOWN);
        e.key.scancode = code;
        CHECK(tools.handleEvent(e));
        draw();
        return true;
    };
    CHECK(select(SDL_SCANCODE_3));
    CHECK(samples > 0);
    // Move away before comparing the inspector so a layer tooltip can't overlap it.
    auto inspector = [&]() -> Uint64 {
        if (!move(20, 20))
            return 0;
        return regionHash(tools, sample, source);
    };
    const auto empty = inspector();
    CHECK(empty);
    CHECK(click(165, 252)); // First actor
    const auto actor = inspector();
    CHECK(actor && actor != empty);
    CHECK(click(165, 280)); // Same name, different ID
    const auto second = inspector();
    CHECK(second && second != actor && second != empty);
    CHECK(click(165, 252));
    CHECK(inspector() == actor);
    CHECK(click(168, 92)); // Collapse and expand without losing selection
    CHECK(click(165, 280));
    CHECK(inspector() == actor);
    CHECK(click(60, 92));
    CHECK(click(165, 280));
    CHECK(inspector() == second);
    CHECK(click(165, 252));
    CHECK(inspector() == actor);
    CHECK(tools.handleEvent(key(id, SDL_EVENT_KEY_DOWN)));
    const auto hidden = samples;
    replaced = true;
    SDL_Delay(210);
    draw();
    CHECK(samples == hidden);
    CHECK(tools.handleEvent(key(id, SDL_EVENT_KEY_DOWN)));
    draw();
    CHECK(samples > hidden && inspector() == empty);
    CHECK(select(SDL_SCANCODE_1));
    const auto stopped = samples;
    SDL_Delay(210);
    draw();
    CHECK(samples == stopped);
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
    std::printf("Tool renderer: %s\n", SDL_GetRendererName(SDL_GetRenderer(panel)));
    krkrsdl3::RuntimeSnapshot sample{"0.0.7", "vulkan", 320, 180, 640, 360};
    tools.render(sample);
    const auto first = regionHash(tools, sample);
    CHECK(first);
    CHECK(first == regionHash(tools, sample));
    sample.backend = "software";
    const auto changed = regionHash(tools, sample);
    CHECK(changed && first != changed);
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0)
        CHECK(exercisePanels(tools, panelId, sample));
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
    krkrsdl3::consoleLog().append("before close", false);
    CHECK(SDL_StartTextInput(panel));
    CHECK(tools.handleEvent(close));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(!SDL_TextInputActive(panel));
    CHECK(!SDL_GetRenderer(panel));
    CHECK(!tools.visible() && !regionHash(tools, sample));
    krkrsdl3::consoleLog().append("while closed", false);
    CHECK(SDL_HideWindow(game) && SDL_ShowWindow(game));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(SDL_GetWindowFromID(gameId) == game);
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
    CHECK(!(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN));
    auto* reopened = SDL_GetRenderer(panel);
    CHECK(reopened && regionHash(tools, sample));
    krkrsdl3::ConsoleSnapshot history;
    CHECK(krkrsdl3::consoleLog().refresh(history));
    CHECK(history.filteredText("", false).find("before close\nwhile closed\n") != std::string::npos);
    CHECK(tools.handleEvent(key(panelId, SDL_EVENT_KEY_DOWN)));
    CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
    CHECK(SDL_GetRenderer(panel) == reopened);
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_UP)));
    CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
#ifdef _WIN32
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "windows") == 0)
    {
        CHECK(nativeClose(panel, tools, false));
        CHECK(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN);
        CHECK(!SDL_GetRenderer(panel));
        CHECK(tools.handleEvent(key(gameId, SDL_EVENT_KEY_DOWN)));
        CHECK(!(SDL_GetWindowFlags(panel) & SDL_WINDOW_HIDDEN));
        CHECK(regionHash(tools, sample));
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
