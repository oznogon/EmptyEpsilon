#pragma once

#include "gui/gui2_canvas.h"

class GuiLabel;

// Full-screen status for browser clients. It intentionally has no menus or
// buttons: the WebClientSession owns reconnecting and must never fall through to
// the normal main menu / ship selection flow.
class ClientStatusScreen : public GuiCanvas
{
public:
    explicit ClientStatusScreen(const string& message);

    void setMessage(const string& message);

private:
    GuiLabel* status_label;
};
