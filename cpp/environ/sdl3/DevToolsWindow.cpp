#include "DevToolsWindow.h"
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

namespace krkrsdl3
{
DevToolsWindow& desktopTools()
{
    static DevToolsWindow tools;
    return tools;
}

bool DevToolsWindow::visible() const
{
    return panel_ && !(SDL_GetWindowFlags(panel_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED));
}

static void drawRuntime(const RuntimeSnapshot& data, double toolsMs)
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
}

void DevToolsWindow::drawConsole()
{
    bool changed = consoleLog().refresh(logs_);
    ImGui::SetNextItemWidth((std::max)(120.0f, ImGui::GetContentRegionAvail().x - 190));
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

void DevToolsWindow::render(const RuntimeSnapshot& snapshot)
{
    if (!visible())
        return;
    const Uint64 start = SDL_GetTicksNS();
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("KRKR DevTools", nullptr, ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(ImVec4(0.36f, 0.85f, 0.76f, 1), "KRKR DevTools");
    ImGui::SameLine();
    ImGui::TextDisabled(" /  F12 to hide");
    if (ImGui::BeginTabBar("Panels"))
    {
        if (ImGui::BeginTabItem("Runtime"))
        {
            drawRuntime(snapshot, lastDrawMs_);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Console"))
        {
            drawConsole();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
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
    SDL_RenderPresent(renderer_);
    ImGui::SetCurrentContext(previous);
    lastDrawMs_ = (SDL_GetTicksNS() - start) / 1e6;
}

void DevToolsWindow::enable(SDL_Window* game)
{
    game_ = game;
    consoleLog().enable(true);
}

void DevToolsWindow::toggle()
{
    if (panel_ && !(SDL_GetWindowFlags(panel_) & SDL_WINDOW_HIDDEN))
    {
        SDL_HideWindow(panel_);
        return;
    }
    if (!panel_)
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
        // Keep the tool independent of the game's graphics context.
        if (panel_)
            renderer_ = SDL_CreateRenderer(panel_, "software");
        if (!renderer_)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DevTools: %s", SDL_GetError());
            if (panel_)
                SDL_DestroyWindow(panel_);
            panel_ = nullptr;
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
        auto& style = ImGui::GetStyle();
        style.FontSizeBase = 18;
        style.WindowPadding = ImVec2(20, 18);
        style.ItemSpacing = ImVec2(8, 10);
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.09f, 0.12f, 1);
        const bool ready = ImGui_ImplSDL3_InitForSDLRenderer(panel_, renderer_) &&
                           ImGui_ImplSDLRenderer3_Init(renderer_);
        // The SDL backend otherwise starts text input on whichever window has focus.
        ImGui::GetPlatformIO().Platform_SetImeDataFn = nullptr;
        ImGui::SetCurrentContext(previous);
        if (!ready)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DevTools: ImGui initialization failed");
            shutdown();
            return;
        }
    }
    if (!SDL_ShowWindow(panel_))
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DevTools: %s", SDL_GetError());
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
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_HIDDEN)
        SDL_StopTextInput(panel_);
    if (context_)
    {
        auto* previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(context_);
        ImGui_ImplSDL3_ProcessEvent(&event);
        ImGui::SetCurrentContext(previous);
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        SDL_HideWindow(panel_);
    return true;
}

void DevToolsWindow::shutdown()
{
    if (game_)
        consoleLog().enable(false);
    game_ = nullptr;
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
    if (renderer_)
        SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
    if (panel_)
        SDL_DestroyWindow(panel_);
    panel_ = nullptr;
}
}
