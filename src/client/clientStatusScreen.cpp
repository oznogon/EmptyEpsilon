#include "clientStatusScreen.h"

#include "gui/gui2_label.h"

ClientStatusScreen::ClientStatusScreen(const string& message)
{
    status_label = new GuiLabel(this, "CLIENT_STATUS", message, 50.0f);
    status_label
        ->setPosition(0.0f, 300.0f, sp::Alignment::TopCenter)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
}

void ClientStatusScreen::setMessage(const string& message)
{
    status_label->setText(message);
}
