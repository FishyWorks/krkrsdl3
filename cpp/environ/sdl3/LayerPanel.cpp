#include "DevToolsWindow.h"
#include <imgui.h>
#include <string>

namespace krkrsdl3
{
namespace
{
const ImVec4 accent{0.36f, 0.85f, 0.76f, 1};
const ImVec4 warning{1, 0.72f, 0.40f, 1};

void drawTree(const LayerSnapshot& data, LayerSelection& selected, int expand)
{
    unsigned depth = 0;
    for (size_t i = 0; i < data.nodes.size(); ++i)
    {
        const auto& node = data.nodes[i];
        if (node.depth > depth)
            continue; // A collapsed ancestor hides this entire branch.
        while (depth > node.depth)
        {
            ImGui::TreePop();
            --depth;
        }
        const bool branch = i + 1 < data.nodes.size() && data.nodes[i + 1].depth > node.depth;
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
            ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnDoubleClick;
        if (!branch)
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        else if (expand)
            ImGui::SetNextItemOpen(expand > 0);
        else if (node.depth < 4)
            flags |= ImGuiTreeNodeFlags_DefaultOpen;
        if (node.id == selected.id)
            flags |= ImGuiTreeNodeFlags_Selected;
        const char* state = !node.visible ? "  [hidden]" : node.opacity == 0 ? "  [zero opacity]" :
            node.ancestorHidden ? "  [parent hidden]" :
            node.ancestorTransparent ? "  [parent transparent]" : "";
        const bool layer = node.kind == NodeKind::Layer;
        const auto label = layer ? (node.name.empty() ? "(unnamed)" : node.name) :
            node.type + " " + std::to_string(node.id) +
            (node.name.empty() ? "" : "   " + node.name);
        ImGui::PushStyleColor(ImGuiCol_Text, *state ? warning :
            layer ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : accent);
        const auto key = std::to_string(node.id);
        const bool open = layer ?
            ImGui::TreeNodeEx(key.c_str(), flags, "%s  #%s%s", label.c_str(), key.c_str(), state) :
            ImGui::TreeNodeEx(key.c_str(), flags, "%s%s", label.c_str(), state);
        ImGui::PopStyleColor();
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen() && layer)
            selected = {data.session, node.id};
        if (layer && node.id != selected.id && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Layer #%llu   (%d, %d)   %u x %u",
                              static_cast<unsigned long long>(node.id), node.left, node.top,
                              node.width, node.height);
        if (branch && open)
            ++depth;
    }
    while (depth)
    {
        ImGui::TreePop();
        --depth;
    }
}

void drawInspector(const LayerSnapshot& data, const LayerNode* node)
{
    ImGui::SeparatorText("Inspector");
    if (!node)
    {
        ImGui::TextDisabled("Select a layer.");
        return;
    }
    ImGui::TextColored(accent, "#%llu", static_cast<unsigned long long>(node->id));
    ImGui::SameLine();
    ImGui::TextWrapped("%s", node->name.empty() ? "(unnamed)" : node->name.c_str());
    ImGui::Text("Type       %s", node->type.c_str());
    if (const auto* parent = data.find(node->parent))
        ImGui::TextWrapped("Parent     %s #%llu  %s", parent->type.c_str(),
                           static_cast<unsigned long long>(parent->id), parent->name.c_str());
    ImGui::SeparatorText("Layout");
    ImGui::Text("Position   %d, %d", node->left, node->top);
    ImGui::Text("Size       %u x %u", node->width, node->height);
    ImGui::TextWrapped("Order      %d  (%s)", node->order, node->absoluteOrder ? "absolute" : "relative");
    ImGui::SeparatorText("Visibility");
    ImGui::Text("Visible    %s", node->visible ? "true" : "false");
    ImGui::Text("Opacity    %d / 255", node->opacity);
    if (!node->visible)
        ImGui::TextColored(warning, "Hidden here");
    if (node->opacity == 0)
        ImGui::TextColored(warning, "Zero opacity");
    if (node->ancestorHidden)
        ImGui::TextColored(warning, "Hidden by an ancestor");
    if (node->ancestorTransparent)
        ImGui::TextColored(warning, "Transparent ancestor");
}
}

void DevToolsWindow::drawLayers()
{
    int expand = 0;
    if (ImGui::Button("Expand all"))
        expand = 1;
    ImGui::SameLine();
    if (ImGui::Button("Collapse all"))
        expand = -1;
    ImGui::SameLine();
    ImGui::TextDisabled("Read only  /  Frame %llu", static_cast<unsigned long long>(layers_.frame));

    const float split = ImGui::GetContentRegionAvail().x * 0.51f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(9 * scale_, 10 * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 14 * scale_);
    if (ImGui::BeginChild("Tree", ImVec2(split, 0), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_HorizontalScrollbar))
    {
        if (layers_.nodes.empty())
            ImGui::TextDisabled("No layers available");
        drawTree(layers_, selected_, expand);
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("Properties", ImVec2(0, 0), ImGuiChildFlags_Borders))
        drawInspector(layers_, selected_.resolve(layers_));
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}
}
