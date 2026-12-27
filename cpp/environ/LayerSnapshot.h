#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace krkrsdl3
{
using InspectionId = std::uint64_t;
enum class NodeKind { Window, Manager, Layer };

// Preorder, with stable object IDs. Nothing here retains a script or renderer object.
struct LayerNode
{
    NodeKind kind;
    InspectionId id;
    InspectionId parent;
    unsigned depth;
    std::string name;
    std::string type;
    int left = 0, top = 0;
    unsigned width = 0, height = 0;
    int opacity = 255, order = 0;
    bool absoluteOrder = false;
    bool visible = true, ancestorHidden = false, ancestorTransparent = false;

    void inherit(const LayerNode& owner)
    {
        ancestorHidden = owner.ancestorHidden || !owner.visible;
        ancestorTransparent = owner.ancestorTransparent || owner.opacity == 0;
    }
};

struct LayerSnapshot
{
    std::uint64_t session = 0, frame = 0, sampledNs = 0;
    std::vector<LayerNode> nodes;

    const LayerNode* find(InspectionId id) const
    {
        if (id)
            for (const auto& node : nodes)
                if (node.id == id)
                    return &node;
        return nullptr;
    }
};

struct LayerSelection
{
    std::uint64_t session = 0;
    InspectionId id = 0;

    const LayerNode* resolve(const LayerSnapshot& snapshot)
    {
        const auto* node = session == snapshot.session ? snapshot.find(id) : nullptr;
        if (!node)
            id = 0;
        return node;
    }
};

// Called only on the main thread after the outermost game frame.
LayerSnapshot captureLayers(std::uint64_t session, std::uint64_t frame, std::uint64_t nowNs);
}
