#include "tjsCommHead.h"
#include "LayerSnapshot.h"
#include "WindowManager.h"
#include "LayerManager.h"
#include "tjsNativeLayer.h"
#include <algorithm>
#include <utility>

// Keep private tree access here. The normal order getters can rebuild engine caches.
class TVPLayerInspection
{
    static krkrsdl3::InspectionId identify(tjs_uint64& value)
    {
        static tjs_uint64 nextId = 0;
        if (!value)
            value = ++nextId;
        return value;
    }

    struct Pending
    {
        tTJSNI_BaseLayer* layer;
        size_t parent;
        int order;
    };

    static void tree(krkrsdl3::LayerSnapshot& out, tTJSNI_BaseLayer* root)
    {
        using namespace krkrsdl3;
        std::vector<Pending> stack{{root, out.nodes.size() - 1, 0}};
        while (!stack.empty())
        {
            const auto item = stack.back();
            stack.pop_back();
            auto* layer = item.layer;
            if (!layer || layer->Shutdown)
                continue;
            const auto& owner = out.nodes[item.parent];
            LayerNode node{NodeKind::Layer, identify(layer->InspectionId), owner.id,
                           owner.depth + 1, layer->GetName().AsStdString(), layer->GetTypeNameString()};
            node.inherit(owner);
            node.left = layer->GetLeft();
            node.top = layer->GetTop();
            node.width = layer->GetWidth();
            node.height = layer->GetHeight();
            node.visible = layer->GetVisible();
            node.opacity = layer->GetOpacity();
            node.absoluteOrder = layer->Parent && layer->Parent->GetAbsoluteOrderMode();
            node.order = node.absoluteOrder ? layer->AbsoluteOrderIndex : item.order;
            const size_t index = out.nodes.size();
            out.nodes.push_back(std::move(node));

            // Mirror DumpStructure's no-lock walk without compacting the child array.
            const auto begin = stack.size();
            int order = 0;
            for (tjs_int i = 0; i < layer->Children.GetCount(); ++i)
                if (auto* child = layer->Children[i])
                    stack.push_back({child, index, order++});
            std::reverse(stack.begin() + begin, stack.end());
        }
    }

public:
    static void collect(krkrsdl3::LayerSnapshot& out)
    {
        using namespace krkrsdl3;
        for (tjs_int i = 0; i < TVPGetWindowCount(); ++i)
        {
            auto* window = TVPGetWindowListAt(i);
            if (!window || window->IsClosed())
                continue;
            LayerNode group{NodeKind::Window, identify(window->InspectionId), 0, 0,
                            window->GetCaption(), "Window"};
            group.visible = window->GetVisible();
            out.nodes.push_back(group);
            for (auto* manager : window->LayerManagers)
            {
                if (!manager)
                    continue;
                LayerNode branch{NodeKind::Manager, identify(manager->InspectionId),
                                 group.id, 1, {}, "Manager"};
                branch.inherit(group);
                out.nodes.push_back(std::move(branch));
                if (auto* root = manager->GetPrimaryLayer())
                    tree(out, root);
            }
        }
    }
};

krkrsdl3::LayerSnapshot krkrsdl3::captureLayers(std::uint64_t session, std::uint64_t frame,
                                              std::uint64_t nowNs)
{
    LayerSnapshot result{session, frame, nowNs, {}};
    TVPLayerInspection::collect(result);
    return result;
}
