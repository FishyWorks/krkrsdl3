#include "DevToolsWindow.h"
#include <climits>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#ifdef _WIN32
#include <filesystem>
#include <windows.h>
#endif

namespace krkrsdl3
{
DevToolsWindow& desktopTools()
{
    static DevToolsWindow tools;
    return tools;
}

bool DevToolsWindow::visible() const
{
    return context_ && !(SDL_GetWindowFlags(panel_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED));
}

#ifdef _WIN32
static auto mapSystemFont(const std::string& path, Uint64 size)
{
    std::unique_ptr<void, void (*)(void*)> view(nullptr, [](void* p) { UnmapViewOfFile(p); });
    const auto file = CreateFileW(std::filesystem::u8path(path).c_str(), GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return view;
    const auto mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    CloseHandle(file);
    if (mapping)
    {
        view.reset(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, static_cast<SIZE_T>(size)));
        CloseHandle(mapping);
    }
    return view;
}
#endif

void DevToolsWindow::loadFonts()
{
    auto* atlas = ImGui::GetIO().Fonts;
    auto* font = atlas->AddFontDefaultVector();
    fonts_.clear();
    auto merge = [&](const std::string& path, [[maybe_unused]] bool systemFont = false) {
        SDL_PathInfo info{};
        if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE ||
            !info.size || info.size > INT_MAX)
            return false;
        ImFontConfig config;
        config.MergeMode = true;
        ImFont* merged = nullptr;
#ifdef _WIN32
        if (systemFont)
        {
            if (auto view = mapSystemFont(path, info.size))
            {
                auto mapped = config;
                mapped.FontDataOwnedByAtlas = false;
                merged = atlas->AddFontFromMemoryTTF(view.get(), static_cast<int>(info.size),
                                                     0, &mapped);
                if (merged)
                    fontViews_.push_back(std::move(view));
            }
        }
#endif
        if (!merged && !atlas->AddFontFromFileTTF(path.c_str(), 0, &config))
            return false;
        if (!fonts_.empty())
            fonts_ += ", ";
        fonts_ += path.substr(path.find_last_of("/\\") + 1);
        return true;
    };
    const char* custom = SDL_getenv("KRKR_DEVTOOLS_FONT");
    fontFallback_ = custom && *custom && !merge(custom);
#ifdef _WIN32
    const char* root = SDL_getenv("WINDIR");
    if (!root)
        root = SDL_getenv("windir");
    if (root)
    {
        const auto dir = std::string(root) + "/Fonts/";
        merge(dir + "msyh.ttc", true);
        merge(dir + "meiryo.ttc", true);
    }
#else
    if (!merge("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"))
        merge("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc");
#endif
    if (!font->IsGlyphInFont(0x4e2d) || !font->IsGlyphInFont(0x3042))
        if (const auto* base = SDL_GetBasePath())
            merge(std::string(base) + "Res/DroidSansFallback.ttf");
}

void DevToolsWindow::updateScale(bool fitWindow)
{
    // The renderer already applies framebuffer density. Only scale UI coordinates here.
    const float density = SDL_GetWindowPixelDensity(panel_);
    float scale = SDL_GetWindowDisplayScale(panel_);
    if (density > 0)
        scale /= density;
    if (scale <= 0)
        scale = 1;
    if (scale == scale_)
        return;
    auto& style = ImGui::GetStyle();
    style = ImGuiStyle{};
    style.FontSizeBase = 18;
    style.WindowPadding = ImVec2(20, 18);
    style.ItemSpacing = ImVec2(8, 10);
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.09f, 0.12f, 1);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(0.36f, 0.85f, 0.76f, 1);
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    if (fitWindow)
    {
        SDL_Rect area{};
        int width = int(800 * scale), height = int(560 * scale);
        if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(panel_), &area))
        {
            width = (std::min)(width, area.w * 9 / 10);
            height = (std::min)(height, area.h * 9 / 10);
        }
        SDL_SetWindowSize(panel_, width, height);
    }
    scale_ = scale;
}

static void drawRuntime(const RuntimeSnapshot& data, double toolsMs, float scale,
                        const std::string& fonts, bool fallback)
{
    ImGui::SeparatorText("Engine");
    ImGui::Text("KRKRSDL3 %s", data.version.c_str());
    ImGui::Text("Renderer     %s", data.backend.c_str());
    ImGui::Text("Window       %d x %d", data.width, data.height);
    ImGui::Text("Output       %d x %d px", data.pixelWidth, data.pixelHeight);
    ImGui::Spacing();
    ImGui::SeparatorText("Game frame");
    if (data.frameMs > 0)
        ImGui::Text("%.1f FPS    %.2f ms", 1000.0 / data.frameMs, data.frameMs);
    else
        ImGui::TextDisabled("Waiting for frame samples");
    ImGui::Text("Logic        %.2f ms", data.logicMs);
    ImGui::Text("Render (CPU) %.2f ms", data.renderMs);
    ImGui::Text("Tools (CPU)  %.2f ms", toolsMs);
    ImGui::SeparatorText("Display");
    ImGui::Text("UI scale     %.0f%%", scale * 100);
    ImGui::TextWrapped("Fonts        %s", fonts.empty() ? "ImGui default" : fonts.c_str());
    if (fallback)
        ImGui::TextDisabled("Custom font unavailable. Using fallback fonts.");
    auto* font = ImGui::GetFont();
    if (!font->IsGlyphInFont(0x4e2d) || !font->IsGlyphInFont(0x3042))
        ImGui::TextWrapped("Missing CJK glyphs. Set KRKR_DEVTOOLS_FONT to a local font.");
}

void DevToolsWindow::drawConsole()
{
    bool changed = consoleLog().refresh(logs_);
    ImGui::SetNextItemWidth((std::max)(120.0f, ImGui::GetContentRegionAvail().x - 190 * scale_));
    changed |= ImGui::InputTextWithHint("##search", "Search logs", search_, sizeof(search_));
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Important only", &importantOnly_);
    if (changed)
        filtered_ = logs_.filteredText(search_, importantOnly_);

    ImGui::BeginDisabled(filtered_.empty());
    if (ImGui::Button("Copy filtered"))
        ImGui::SetClipboardText(filtered_.c_str());
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Clear view"))
    {
        logs_.clear();
        filtered_.clear();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%zu entries  /  %llu expired", logs_.entries.size(),
                        static_cast<unsigned long long>(logs_.dropped));

    if (ImGui::BeginChild("Log entries", ImVec2(0, 0), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_HorizontalScrollbar))
    {
        const bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
        if (filtered_.empty())
            ImGui::TextDisabled(logs_.entries.empty() ? "Waiting for logs" : "No matches");
        else
            ImGui::TextUnformatted(filtered_.data(), filtered_.data() + filtered_.size());
        if (follow && changed)
            ImGui::SetScrollHereY(1);
    }
    ImGui::EndChild();
}

void DevToolsWindow::render(const RuntimeSnapshot& snapshot, LayerSource capture,
                            SDL_Surface** readback)
{
    if (readback)
        *readback = nullptr;
    if (!visible())
        return;
    const Uint64 start = SDL_GetTicksNS();
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    updateScale();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("KRKR DevTools", nullptr, ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(ImVec4(0.36f, 0.85f, 0.76f, 1), "KRKR DevTools");
    ImGui::SameLine();
    ImGui::TextDisabled(" /  F12 to hide    1-3 to switch panels");
    bool inspecting = false;
    if (ImGui::BeginTabBar("Panels"))
    {
        auto tab = [this](const char* title, int number) {
            return ImGui::BeginTabItem(title, nullptr,
                requestedTab_ == number ? ImGuiTabItemFlags_SetSelected : 0);
        };
        if (tab("Runtime", 1))
        {
            drawRuntime(snapshot, lastDrawMs_, scale_, fonts_, fontFallback_);
            ImGui::EndTabItem();
        }
        if (tab("Console", 2))
        {
            drawConsole();
            ImGui::EndTabItem();
        }
        if (tab("Layers", 3))
        {
            inspecting = true;
            if (capture && start >= nextSample_)
            {
                layers_ = capture(session_, snapshot.frame, start);
                nextSample_ = start + 200000000; // At most 5 snapshots per second.
            }
            drawLayers();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    requestedTab_ = 0;
    if (!inspecting)
        nextSample_ = 0;
    ImGui::End();
    ImGui::Render();
    const bool wantsText = SDL_GetKeyboardFocus() == panel_ && ImGui::GetIO().WantTextInput;
    if (wantsText != SDL_TextInputActive(panel_))
    {
        if (wantsText)
            SDL_StartTextInput(panel_);
        else
            SDL_StopTextInput(panel_);
    }
    SDL_SetRenderDrawColor(renderer_, 24, 28, 36, 255);
    SDL_RenderClear(renderer_);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
    if (readback)
        *readback = SDL_RenderReadPixels(renderer_, nullptr);
    SDL_RenderPresent(renderer_);
    ImGui::SetCurrentContext(previous);
    lastDrawMs_ = (SDL_GetTicksNS() - start) / 1e6;
}

void DevToolsWindow::enable(SDL_Window* game)
{
    static std::uint64_t nextSession = 0;
    session_ = ++nextSession;
    game_ = game;
    consoleLog().enable(true);
}

void DevToolsWindow::toggle()
{
    if (context_ && !(SDL_GetWindowFlags(panel_) & SDL_WINDOW_HIDDEN))
    {
        SDL_StopTextInput(panel_);
        SDL_HideWindow(panel_);
        return;
    }
    const bool firstOpen = !panel_;
    if (firstOpen)
    {
        // Keep the game as the last top-level window for SDL_EVENT_QUIT.
        const SDL_PropertiesID props = SDL_CreateProperties();
        if (props && SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, game_))
        {
            SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "KRKR DevTools");
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, 800);
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 560);
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                  SDL_WINDOW_HIDDEN);
            panel_ = SDL_CreateWindowWithProperties(props);
        }
        if (props)
            SDL_DestroyProperties(props);
    }
    if (!context_)
    {
        // Keep the tool independent of the game's graphics context.
        if (panel_)
        {
#ifdef _WIN32
            // Accelerate the UI without binding a second OpenGL context.
            renderer_ = SDL_CreateRenderer(panel_, "direct3d11,software");
#else
            renderer_ = SDL_CreateRenderer(panel_, "software");
#endif
        }
        if (!renderer_)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DevTools: %s", SDL_GetError());
            destroyPanel();
            return;
        }
        auto* previous = ImGui::GetCurrentContext();
        IMGUI_CHECKVERSION();
        context_ = ImGui::CreateContext();
        ImGui::SetCurrentContext(context_);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        loadFonts();
        updateScale(firstOpen);
        const bool ready = ImGui_ImplSDL3_InitForSDLRenderer(panel_, renderer_) &&
                           ImGui_ImplSDLRenderer3_Init(renderer_);
        // The default backend may start text input on the game after a focus change.
        // Keep caret placement and text input ownership local to this panel.
        auto& platform = ImGui::GetPlatformIO();
        platform.Platform_ImeUserData = panel_;
        platform.Platform_SetImeDataFn = [](ImGuiContext*, ImGuiViewport* viewport,
                                            ImGuiPlatformImeData* data) {
            auto* window = static_cast<SDL_Window*>(ImGui::GetPlatformIO().Platform_ImeUserData);
            // Both APIs use logical window coordinates, including on HiDPI displays.
            const SDL_Rect caret{int(data->InputPos.x - viewport->Pos.x),
                                 int(data->InputPos.y - viewport->Pos.y),
                                 1, int(data->InputLineHeight)};
            SDL_SetTextInputArea(window, data->WantVisible ? &caret : nullptr, 0);
        };
        ImGui::SetCurrentContext(previous);
        if (!ready)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DevTools: ImGui initialization failed");
            destroyPanel();
            return;
        }
    }
    nextSample_ = 0;
    if (!SDL_ShowWindow(panel_))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DevTools: %s", SDL_GetError());
        destroyPanel();
    }
}

bool DevToolsWindow::handleEvent(const SDL_Event& event)
{
    if (!game_)
        return false;
    SDL_Window* target = SDL_GetWindowFromEvent(&event);
    if (!target || (target != game_ && target != panel_))
        return false;

    // Opening the panel may transfer focus before the matching key-up.
    if ((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
        event.key.scancode == SDL_SCANCODE_F12)
    {
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
            toggle();
        return true;
    }
    if (target != panel_)
        return false;
    // Don't replay queued edits when a hidden panel next runs an ImGui frame.
    // Key releases and focus notifications still need to reach the backend.
    if ((event.type == SDL_EVENT_TEXT_INPUT || event.type == SDL_EVENT_TEXT_EDITING ||
         event.type == SDL_EVENT_KEY_DOWN) && !visible())
        return true;
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_HIDDEN)
        SDL_StopTextInput(panel_);
    if (context_)
    {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context_);
        // SDL stops text input on blur, but the search field can still be active.
        // Restore it before queued keystrokes are dispatched, without waiting for render().
        const bool editing = ImGui::GetIO().WantTextInput;
        if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && editing && visible() &&
            SDL_GetKeyboardFocus() == panel_ && !SDL_TextInputActive(panel_))
            SDL_StartTextInput(panel_);
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
            event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_3 &&
            !editing && !SDL_TextInputActive(panel_))
            requestedTab_ = event.key.scancode - SDL_SCANCODE_1 + 1;
        else
            ImGui_ImplSDL3_ProcessEvent(&event);
        ImGui::SetCurrentContext(previous);
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
    {
        SDL_StopTextInput(panel_);
        // F12 keeps the UI warm. Closing releases graphics but keeps the log session
        // and the hidden SDL window's identity, size and position for the next F12.
        if (SDL_HideWindow(panel_))
            releaseGraphics();
    }
    return true;
}

void DevToolsWindow::releaseGraphics()
{
    layers_ = {};
    selected_ = {};
    nextSample_ = 0;
    requestedTab_ = 0;
    lastDrawMs_ = 0;
    scale_ = 0;
    if (context_)
    {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context_);
        if (ImGui::GetIO().BackendRendererUserData)
            ImGui_ImplSDLRenderer3_Shutdown();
        if (ImGui::GetIO().BackendPlatformUserData)
            ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(context_);
        ImGui::SetCurrentContext(previous == context_ ? nullptr : previous);
        context_ = nullptr;
    }
#ifdef _WIN32
    fontViews_.clear();
#endif
    if (renderer_)
        SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
}

// Failed opens must discard the partial window without ending the game session.
void DevToolsWindow::destroyPanel()
{
    releaseGraphics();
    if (panel_)
        SDL_DestroyWindow(panel_);
    panel_ = nullptr;
}

void DevToolsWindow::shutdown()
{
    if (game_)
        consoleLog().enable(false);
    game_ = nullptr;
    destroyPanel();
}
}
