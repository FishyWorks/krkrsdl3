#include "LayerSnapshot.h"
#include <algorithm>
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s\n", #expr); return 1; } } while (false)

int main()
{
    using namespace krkrsdl3;
    LayerSnapshot sample{1, 10, 10, {
        {NodeKind::Window, 1, 0, 0, "Game", "Window"},
        {NodeKind::Manager, 2, 1, 1, {}, "Manager"},
        {NodeKind::Layer, 3, 2, 2, "root", "ltOpaque"},
        {NodeKind::Layer, 4, 3, 3, "Actor", "ltAlpha"},
        {NodeKind::Layer, 5, 3, 3, "Actor", "ltAlpha"}
    }};
    auto& parent = sample.nodes[2];
    parent.visible = false;
    parent.opacity = 0;
    auto& actor = sample.nodes[3];
    actor.left = -90;
    actor.inherit(parent);
    CHECK(actor.visible && actor.ancestorHidden && actor.ancestorTransparent);
    CHECK(actor.opacity == 255);
    LayerNode child{NodeKind::Layer, 6, 4, 4, "Cape", "ltAlpha"};
    child.inherit(actor);
    CHECK(child.ancestorHidden && child.ancestorTransparent);

    LayerSelection selection{sample.session, actor.id};
    std::swap(sample.nodes[3], sample.nodes[4]);
    CHECK(selection.resolve(sample) == &sample.nodes[4]);
    CHECK(selection.resolve(sample)->left == -90);
    sample.nodes[4].id = 7; // Same name, same position, new lifetime.
    CHECK(!selection.resolve(sample) && !selection.id);
    selection = {sample.session, 7};
    ++sample.session;
    CHECK(!selection.resolve(sample) && !selection.id);
    return 0;
}
