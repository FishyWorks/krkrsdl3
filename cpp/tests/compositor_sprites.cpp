#include "TVPCompositor.h"
#include <cstdio>

namespace krkrsdl3
{
TVPSprite* KRKR_Get_Current_Sprite() { return nullptr; }
}

static bool detachSecond(bool released)
{
    using namespace krkrsdl3;
    int shared = 0;
    TVPSprite first, second;
    first.texture = second.texture = &shared;
    first.borrowedTexture = second.borrowedTexture = true;
    TVPJoinTexture(&first);
    TVPJoinTexture(&second);
    if (released)
    {
        TVPDestroyTexture(&first);
        TVPDestroyTexture(&second);
    }
    TVPDepartTexture(&second);

    // Only sprites still registered should be cleared at shutdown.
    int marker = 0;
    first.texture = second.texture = &marker;
    TVPClearAllTexture();
    if (first.texture || second.texture != &marker)
    {
        std::fprintf(stderr, "Wrong sprite detached with %s textures\n",
                     released ? "released" : "shared");
        return false;
    }
    return true;
}

int main()
{
    const bool released = detachSecond(true);
    const bool shared = detachSecond(false);
    return released && shared ? 0 : 1;
}
