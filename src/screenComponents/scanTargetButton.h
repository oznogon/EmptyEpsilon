#pragma once

#include "gui/gui2_element.h"

class GuiButton;
class GuiProgressbar;
class TargetsContainer;

class GuiScanTargetButton : public GuiElement
{
private:
    TargetsContainer* targets;
    GuiButton* button;
    GuiProgressbar* progress;
    bool pending_scan = false;
public:
    GuiScanTargetButton(GuiContainer* owner, string id, TargetsContainer* targets);

    void setPendingScan(bool pending) { pending_scan = pending; }

    virtual void onUpdate() override;
    virtual void onDraw(sp::RenderTarget& target) override;
};
