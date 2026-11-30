#pragma once

#include "gui/gui2_overlay.h"

class GuiCustomShipFunctions;

class DatabaseScreen : public GuiOverlay
{
private:
    GuiCustomShipFunctions* custom_function_sidebar = nullptr;
public:
    DatabaseScreen(GuiContainer* owner);

    virtual void onUpdate() override;
};
