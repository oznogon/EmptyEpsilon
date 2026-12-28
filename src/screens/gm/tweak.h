#pragma once

#include "gui/gui2_panel.h"
#include "ecs/entity.h"
#include <vector>

class GuiButton;
class GuiLabel;
class GuiListbox;
class GuiScrollContainer;
class GuiScrollFormattedText;
class GuiTextEntry;

// A GuiElement containing controls to modify an entity's component's
// properties.
class GuiTweakPage : public GuiElement
{
public:
    GuiTweakPage(GuiContainer* owner);

    // Run when opening this tweak page, passing an entity (should be the GM
    // selection) being tweaked.
    void open(sp::ecs::Entity);
    virtual void onDraw(sp::RenderTarget& target) override;

    // Callback that returns true if this page has the tweak page's relevant
    // component.
    std::function<bool(sp::ecs::Entity)> has_component;
    // Callback run when adding the tweak page's relevant component.
    std::function<void(sp::ecs::Entity)> add_component;
    // Callback run when removing the tweak page's relevant component.
    std::function<void(sp::ecs::Entity)> remove_component;

    // Button to add or remove this tweak page's component to the selected
    // entity.
    GuiButton* add_remove_button;
    // Scrolling container for tweak properties (center column).
    GuiScrollContainer* tweaks;
    // The page's label, as used in the GuiEntityTweak vector of tweak pages.
    string label;
    // A summary of the component's function and its notable properties
    // (right column).
    string description;
    // Callbacks run when applying changes to the tweak page.
    std::vector<std::function<void()>> apply_functions;
    // Optional callback run after direct edits, for components with dirty flags.
    std::function<void()> mark_dirty;
    // Tweak rows with conditional visibility, for context-dependent properties.
    struct ConditionalTweaks
    {
        // First and last child index of the tweaks container to show or hide.
        size_t begin;
        size_t end;
        // Condition that must hold for the rows to be visible.
        std::function<bool()> condition;
    };
    std::vector<ConditionalTweaks> conditional_tweaks;

    // Entity selected for tweaking.
    sp::ecs::Entity entity;
};

// A GuiPanel for containing and navigating GuiTweakPages.
class GuiEntityTweak : public GuiPanel
{
public:
    GuiEntityTweak(GuiContainer* owner);

    void open(sp::ecs::Entity target, string select_component = "");
    virtual void onDraw(sp::RenderTarget& target) override;

private:
    // Show top-level tweak page groups.
    void showGroups();
    // Show component tweak pages related to the given group.
    void showGroupComponents(int group_index);
    // Show component tweak pages related to the given search query.
    void showSearchResults(const string& query);
    // Show the description for the given tweak page.
    void showPageDescription(int page_index);
    void setDescriptionVisible(bool visible);
    void initializeDescriptionVisibility(float virtual_width);

    // Entity selected for tweaking.
    sp::ecs::Entity entity;
    GuiElement* title_bar;
    GuiLabel* title;
    GuiElement* content;
    // All tweak pages.
    std::vector<GuiTweakPage*> pages;
    // Labels associated with each tweak page.
    // TODO: Move to GuiTweakPage?
    std::vector<string> page_labels;
    // Groups of components to organize tweak page navigation.
    struct TweakGroup {
        string name;
        std::vector<int> page_indices;
    };
    std::vector<TweakGroup> component_groups;
    // Search field for selecting a component's tweak page.
    GuiTextEntry* search_filter;
    // List of components, populated by the group or search results.
    GuiListbox* component_list;
    // A text area to display the component's description.
    GuiScrollFormattedText* component_description;
    GuiButton* description_toggle;
    bool description_visible = true;
    bool description_initialized = false;
    // Tweak page indices that match the search result.
    std::vector<int> search_result_indices;
    // Tweak page indices filtered by "Show only existing components" in group
    // view.
    std::vector<int> filtered_indices;
    // Group indices filtered by "Show only existing components" in group view.
    std::vector<int> filtered_group_indices;
    // Toggle to show only components present on the selected entity.
    GuiButton* show_existing_toggle;
    bool show_only_existing = false;
    // Flags for view modes.
    // TODO: Should be a flag or single bool instead of two bools?
    bool in_group_view = true;
    bool in_search_view = false;
    // Index of the selected component group.
    int current_group_index = -1;
};
