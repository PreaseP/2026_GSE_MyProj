#pragma once
#include "Actor.h"

class HudActor : public Actor
{
public:
    HudActor()
        : Actor("Hud", UpdatePhase::Decoration, RenderLayer::Overlay)
    {
    }

protected:
    void OnDraw(RenderContext& context) const override;
};
