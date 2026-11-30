#include "databaseScreen.h"
#include "playerInfo.h"

#include "gui/theme.h"

#include "screenComponents/alertOverlay.h"
#include "screenComponents/customShipFunctions.h"
#include "screenComponents/databaseView.h"

DatabaseScreen::DatabaseScreen(GuiContainer* owner)
: GuiOverlay(owner, "DATABASE_SCREEN", GuiTheme::getColor("background"))
{
    // Render background decorations.
    (new GuiOverlay(this, "BACKGROUND_CROSSES", glm::u8vec4{255, 255, 255, 255}))
        ->setTextureTiled("gui/background/crosses.png");

    // Render the alert level color overlay.
    new AlertLevelOverlay(this);

    // Pad top of details column if crew screen selection controls are visible.
    int details_padding = 0;
    if (my_player_info)
    {
        if (my_player_info->main_screen_control != 0) details_padding = 120;
        else if (my_player_info->countTotalPlayerPositions() > 1) details_padding = 70;
    }

    // Render database.
    DatabaseViewComponent* dvc = new DatabaseViewComponent(this);
    dvc
        ->setDetailsPadding(details_padding)
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "20");

    // Render Database View custom ship functions.
    custom_function_sidebar = new GuiCustomShipFunctions(this, CrewPosition::databaseView, "DB_CUSTOM_SHIP_FUNCTIONS");
    custom_function_sidebar
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopRight)
        ->setAttribute("padding", "0, 20, 120, 0");
    custom_function_sidebar->setVisible(custom_function_sidebar->hasEntries());
}

void DatabaseScreen::onUpdate()
{
    // The custom ship functions sidebar reserves room for a scrollbar even
    // when there are no entries, so only show it when it has something to
    // display.
    if (custom_function_sidebar)
        custom_function_sidebar->setVisible(custom_function_sidebar->hasEntries());
}
