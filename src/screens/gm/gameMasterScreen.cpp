#include "gameMasterScreen.h"
#include <algorithm>
#include <utility>
#include <vector>
#include "i18n.h"
#include "main.h"
#include "vectorUtils.h"
#include "multiplayer_server.h"
#include "gameGlobalInfo.h"
#include "objectCreationView.h"
#include "globalMessageEntryView.h"
#include "tweak.h"
#include "clipboard.h"
#include "chatDialog.h"
#include "ecs/query.h"

#include "components/ai.h"
#include "components/collision.h"
#include "components/comms.h"
#include "components/database.h"
#include "components/docking.h"
#include "components/faction.h"
#include "components/hull.h"
#include "components/missileWeaponData.h"
#include "components/name.h"
#include "components/player.h"
#include "components/prefab.h"
#include "components/radar.h"
#include "components/rendering.h"
#include "components/shields.h"
#include "components/teleporter.h"

#include "systems/collision.h"

#include "screenComponents/helpOverlay.h"
#include "screenComponents/radarView.h"
#include "screenComponents/radarZoomSlider.h"
#include "screenComponents/viewport3d.h"

#include "preferenceManager.h"

#include "gui/mouseRenderer.h"
#include "gui/gui2_keyvaluedisplay.h"
#include "gui/gui2_label.h"
#include "gui/gui2_listbox.h"
#include "gui/gui2_panel.h"
#include "gui/gui2_selector.h"
#include "gui/gui2_textentry.h"
#include "gui/gui2_togglebutton.h"
#include "gui/gui2_tooltip.h"
#include <components/target.h>
#include <components/missile.h>

namespace
{
    constexpr float game_speed_values[] = {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f};

    // Renders the GM radar's view as a top-down orthographic 3D scene. The
    // radar itself remains the interactive element, so all mouse and keyboard
    // handling stays identical to the 2D view.
    class GMViewport3D : public GuiViewport3D
    {
    public:
        GMViewport3D(GuiContainer* owner, string id, GuiRadarView* radar)
        : GuiViewport3D(owner, id), radar(radar)
        {
            hideHeadings();
            hideSpacedust();
            setCallsignVisibility(false);
            setProjectionType(ProjectionType::Orthographic);
            setStarboxEnabled(false);
            setFogEnabled(false);
            setIgnoreNebulaOcclusion(true);
            setBackgroundColor(glm::u8vec4(0, 0, 0, 255));
        }

        virtual void onDraw(sp::RenderTarget& renderer) override
        {
            if (!radar || rect.size.x <= 0.0f || rect.size.y <= 0.0f)
                return;

            const float aspect = rect.size.x / rect.size.y;
            const float half_height = radar->getDistance() * std::max(1.0f, 1.0f / aspect);
            const float camera_height = std::max(20000.0f, half_height * 0.5f);

            camera_position = glm::vec3(radar->getViewPosition(), camera_height);
            camera_yaw = -radar->getViewRotation() - 90.0f;
            camera_pitch = 90.0f;
            camera_roll = 0.0f;

            setOrthographicViewHeight(half_height);
            setFarPlaneOverride(camera_height * 2.0f + 10000.0f);

            GuiViewport3D::onDraw(renderer);
        }

    private:
        GuiRadarView* radar;
    };

    // A listbox that rebuilds its entries from a callback while visible. Used
    // by the component browsers so creating or removing a component updates
    // the list without requiring the browser to be reopened.
    class GuiAutoRefreshListbox : public GuiListbox
    {
    public:
        using entry_list_t = std::vector<std::pair<string, string>>;

        GuiAutoRefreshListbox(GuiContainer* owner, string id, GuiListbox::func_t func)
        : GuiListbox(owner, id, func)
        {
        }

        virtual void onUpdate() override
        {
            if (!isEffectivelyVisible()) return;
            if (engine->getElapsedTime() - last_refresh_time < 0.25f) return;
            refresh();
        }

        void refresh()
        {
            last_refresh_time = engine->getElapsedTime();
            if (!refresh_func) return;

            auto entries = refresh_func();
            bool changed = entries.size() != static_cast<size_t>(entryCount());
            for (size_t i = 0; !changed && i < entries.size(); i++)
            {
                if (getEntryName(i) != entries[i].first
                    || getEntryValue(i) != entries[i].second)
                {
                    changed = true;
                }
            }
            if (!changed) return;

            string selected_value = getSelectionValue();
            setOptions({});
            setSelectionIndex(-1);
            for (const auto& [name, value] : entries)
                addEntry(name, value);
            if (!selected_value.empty())
            {
                int index = indexByValue(selected_value);
                if (index >= 0)
                    setSelectionIndex(index);
            }
        }

        std::function<entry_list_t()> refresh_func;

    private:
        float last_refresh_time = -1000.0f;
    };
}

static std::vector<std::pair<string, string>> getGMInfo(sp::ecs::Entity entity)
{
    std::vector<std::pair<string, string>> result;
    if (auto cs = entity.getComponent<CallSign>())
        result.emplace_back(trMark("gm_info", "Callsign"), cs->callsign);
    if (entity.hasComponent<Faction>())
        result.emplace_back(trMark("gm_info", "Faction"), Faction::getInfo(entity).locale_name);
    if (auto prefab = entity.getComponent<Prefab>())
        result.emplace_back(trMark("gm_info", "Prefab"), prefab->name);
    if (auto tn = entity.getComponent<TypeName>())
        result.emplace_back(trMark("gm_info", "Type"), tn->localized);
    if (auto shields = entity.getComponent<Shields>())
        for (size_t n = 0; n < shields->entries.size(); n++)
            result.emplace_back(tr("gm_info", "Shield {n}").format({{"n", string(static_cast<int>(n) + 1)}}), string(shields->entries[n].level) + "/" + string(shields->entries[n].max));
    if (auto hull = entity.getComponent<Hull>())
        result.emplace_back(trMark("gm_info", "Hull"), string(hull->current) + "/" + string(hull->max));
    if (auto ai = entity.getComponent<AIController>())
    {
        result.emplace_back(trMark("gm_info", "Orders"), AIController::getAIOrderString(ai->orders));
        if (ai->orders == AIOrder::Attack || ai->orders == AIOrder::DefendTarget)
        {
            if (auto ot = ai->order_target)
            {
                if (auto ot_cs = ai->order_target.getComponent<CallSign>())
                    result.emplace_back(trMark("gm_info", "Order target"), ot_cs->callsign);
            }
        }
    }
    if (auto tgt = entity.getComponent<Target>())
    {
        if (auto tgt_e = tgt->entity)
        {
            if (auto tgt_cs = tgt_e.getComponent<CallSign>())
                result.emplace_back(trMark("gm_info", "Weapons target"), tgt_cs->callsign);
        }
    }
    /* from missile weapons
    if (owner)
    {
        //ret[trMark("gm_info", "Owner")] = owner->getCallSign();
    }

    P<SpaceObject> target = game_server->getObjectById(target_id);
    if (target)
    {
        ret[trMark("gm_info", "Target")] = target->getCallSign();
    }
    ret[trMark("gm_info", "Faction")] = getLocaleFaction();
    ret[trMark("gm_info", "Lifetime")] = lifetime;
    ret[trMark("gm_info", "Size")] = getMissileSize();
    */
    return result;
}

GameMasterScreen::GameMasterScreen(RenderLayer* render_layer)
: GuiCanvas(render_layer)
{
    main_radar = new GuiRadarView(this, "MAIN_RADAR", LONG_RANGE_DISTANCE, &targets);
    main_radar
        ->setStyle(GuiRadarView::Rectangular)
        ->longRange()
        ->gameMaster()
        ->enableTargetProjections(nullptr)
        ->setAutoCentering(false)
        ->setCallbacks(
            [this](sp::io::Pointer::Button button, glm::vec2 position) { this->onMouseDown(button, position); },
            [this](glm::vec2 position) { this->onMouseDrag(position); },
            [this](glm::vec2 position) { this->onMouseUp(position); },
            [this](float value, glm::vec2 position) { this->onMouseWheel(value, position); }
        )
        ->setOverlayCallback(
            [this](sp::RenderTarget& renderer)
            {
                const bool is_short_range = main_radar->getDistance() <= SHORT_RANGE_DISTANCE;
                float bar_width = is_short_range ? 60.0f : 30.0f;
                float bar_height = is_short_range ? 5.0f : 2.0f;
                float bar_offset = bar_width * 0.5f;

                // Draw a dot for entities without a radar trace, and fade it
                // out as the radar zooms out past 1x.
                float zoom = LONG_RANGE_DISTANCE / main_radar->getDistance();
                uint8_t dot_alpha = static_cast<uint8_t>(std::max(128.0f, std::min(255.0f, zoom * 255.0f)));
                if (view_3d_enabled) dot_alpha = static_cast<uint8_t>(dot_alpha * 0.1f);

                for (auto [entity, transform, trace] : sp::ecs::Query<sp::Transform, sp::ecs::optional<RadarTrace>>())
                {
                    if (trace) continue;

                    renderer.fillCircle(main_radar->worldToScreen(transform.getPosition()), 2.0f, glm::u8vec4(128, 128, 128, dot_alpha));
                }

                // Draw hull health bars
                if (show_health_bars)
                {
                    for (auto [entity, hull, transform, trace] : sp::ecs::Query<Hull, sp::Transform, sp::ecs::optional<RadarTrace>>())
                    {
                        if (hull.max <= 1) continue;
                        const float hull_norm = hull.current / hull.max;
                        float bar_distance = bar_height * 4.0f;
                        if (trace) bar_distance = std::clamp(trace->radius * main_radar->getScale() * 2.0f, trace->min_size, trace->max_size) * 0.75f;

                        if (hull_norm < 0.9f || is_short_range)
                        {
                            glm::vec2 screen_pos = main_radar->worldToScreen(transform.getPosition());
                            const float health_bar_width = bar_width * hull_norm;
                            // Scale color from green to yellow to red with damage.
                            uint8_t bar_r, bar_g;
                            if (hull_norm >= 0.5f)
                            {
                                float t = (hull_norm - 0.5f) / 0.5f;
                                bar_r = static_cast<uint8_t>(255.0f * (1.0f - t));
                                bar_g = 255;
                            }
                            else if (hull_norm >= 0.2f)
                            {
                                float t = (hull_norm - 0.2f) / 0.3f;
                                bar_r = 255;
                                bar_g = static_cast<uint8_t>(255.0f * t);
                            }
                            else
                            {
                                bar_r = 255;
                                bar_g = 0;
                            }
                            renderer.fillRect(sp::Rect(screen_pos.x - bar_offset, screen_pos.y + bar_distance, health_bar_width, bar_height), glm::u8vec4(bar_r, bar_g, 0, 192));
                            renderer.drawRectOutline(sp::Rect(screen_pos.x - bar_offset, screen_pos.y + bar_distance, bar_width, bar_height), 1.0f, glm::u8vec4(255, 255, 255, 128));
                        }
                    }
                }

                if (gm_cursor_mode != GMCursorMode::CreateEntity && gm_cursor_mode != GMCursorMode::SetDirection) return;
                if (!gameGlobalInfo->on_gm_preview_trace) return;
                const RadarTrace& trace = *gameGlobalInfo->on_gm_preview_trace;
                if (trace.icon.empty()) return;

                float scale = main_radar->getScale();
                float size = std::clamp(trace.radius * scale * 2.0f, trace.min_size, trace.max_size);

                glm::u8vec4 color = (trace.flags & RadarTrace::ColorByFaction)
                    ? gameGlobalInfo->on_gm_preview_faction_color
                    : trace.color;
                color.a /= 2;

                glm::vec2 screen_pos;
                float rotation = 0.0f;
                if (gm_cursor_mode == GMCursorMode::SetDirection)
                {
                    screen_pos = main_radar->worldToScreen(drag_start_position);
                    rotation = vec2ToAngle(drag_previous_position - drag_start_position);
                }
                else
                {
                    P<MouseRenderer> mouse_renderer = engine->getObject("mouseRenderer");
                    if (!mouse_renderer) return;
                    screen_pos = mouse_renderer->getPosition();
                }

                if ((trace.flags & RadarTrace::BlendAdd) && (trace.flags & RadarTrace::Rotate))
                    renderer.drawRotatedSpriteBlendAdd(trace.icon, screen_pos, size, rotation);
                else if (trace.flags & RadarTrace::BlendAdd)
                    renderer.drawRotatedSpriteBlendAdd(trace.icon, screen_pos, size, 0);
                else if (trace.flags & RadarTrace::Rotate)
                    renderer.drawRotatedSprite(trace.icon, screen_pos, size, rotation, color);
                else
                    renderer.drawSprite(trace.icon, screen_pos, size, color);
            }
        )
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);
    box_selection_overlay = new GuiOverlay(main_radar, "BOX_SELECTION", glm::u8vec4(255, 255, 255, 32));
    box_selection_overlay->getLayout().fill_height = false;
    box_selection_overlay->getLayout().fill_width = false;
    box_selection_overlay->hide();

    // Optional 3D viewport behind the radar. The radar remains responsible for
    // all interaction, so this element never handles input.
    view_3d_available = PreferencesManager::get("gm_3d_view", "1") == "1";
    if (view_3d_available)
    {
        auto gm_viewport = new GMViewport3D(this, "GM_VIEWPORT_3D", main_radar);
        gm_viewport
            ->setPosition(0.0f, 0.0f, sp::Alignment::TopLeft)
            ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
            ->hide();
        gm_viewport->moveToBack();
        viewport_3d = gm_viewport;
    }

    auto left_sidebar = new GuiElement(this, "");
    left_sidebar
        ->setSize(250.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    left_sidebar
        ->setAttribute("padding", "20, 0, 20, 20");

    auto left_sidebar_upper = new GuiElement(left_sidebar, "");
    left_sidebar_upper
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");

    auto left_sidebar_lower = new GuiElement(left_sidebar, "");
    left_sidebar_lower
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow * 4.0f)
        ->setAttribute("layout", "verticalbottom");

    auto pause_row = new GuiElement(left_sidebar_upper, "");
    pause_row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    pause_button = new GuiToggleButton(pause_row, "PAUSE_BUTTON", tr("button", "Pause"),
        [this](bool value)
        {
            if (!value) engine->setGameSpeed(game_speed_values[game_time_scale->getSelectionIndex()]);
            else engine->setGameSpeed(0.0f);
        }
    );
    pause_button
        ->setValue(engine->getGameSpeed() == 0.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(pause_button, "PAUSE_BUTTON_TIP", tr("gm_tooltip", "Toggle pausing the game simulation.")))->setWidth();

    game_time_scale = new GuiSelector(pause_row, "GAME_TIME_SCALE_SELECTOR",
        [](int index, string value)
        { engine->setGameSpeed(game_speed_values[index]); }
    );
    game_time_scale
        ->setOptions({"0.1x", "0.25x", "0.5x", "1x", "2x", "4x", "8x"})
        ->setSelectionIndex(3)
        ->setSize(100.0f, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(game_time_scale, "GAME_TIME_SCALE_TIP", tr("gm_tooltip", "Set the game simulation speed multiplier.")))->setWidth();

    intercept_comms_button = new GuiToggleButton(this, "INTERCEPT_COMMS_BUTTON", tr("button", "Intercept all comms"),
        [](bool value)
        { gameGlobalInfo->intercept_all_comms_to_gm = value; }
    );
    intercept_comms_button
        ->setValue(gameGlobalInfo->intercept_all_comms_to_gm)
        ->setTextSize(20.0f)
        ->setPosition(300.0f, 20.0f, sp::Alignment::TopLeft)
        ->setSize(200.0f, 25.0f);
    (new GuiTextTooltip(intercept_comms_button, "INTERCEPT_COMMS_TIP", tr("gm_tooltip", "Toggle intercepting all player communications.")))->setWidth();

    faction_selector = new GuiSelector(left_sidebar_upper, "FACTION_SELECTOR",
        [this](int index, string value)
        {
            for (auto obj : targets.getTargets())
                obj.getOrAddComponent<Faction>().entity = Faction::find(value);
        }
    );
    faction_selector->setSortByName(true);
    for (auto [entity, info] : sp::ecs::Query<FactionInfo>())
        faction_selector->addEntry(info.locale_name, info.name);
    faction_selector
        ->setSelectionIndex(0)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(faction_selector, "FACTION_SELECTOR_TIP", tr("gm_tooltip", "Change the faction of selected objects.")))->setWidth();

    gm_script_options = new GuiListbox(left_sidebar_upper, "GM_SCRIPT_OPTIONS",
        [this](int index, string value)
        {
            gm_script_options->setSelectionIndex(-1);
            int n = 0;
            for (GMScriptCallback& callback : gameGlobalInfo->gm_callback_functions)
            {
                if (n == index)
                {
                    auto cb = callback.callback;
                    cb.call<void>();
                    return;
                }
                n++;
            }
        }
    );
    gm_script_options
        ->setSize(GuiElement::GuiSizeMax, 500.0f);

    global_message_button = new GuiButton(left_sidebar_lower, "GLOBAL_MESSAGE_BUTTON", tr("button", "Global message"),
        [this]() { global_message_entry->show(); }
    );
    global_message_button
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(global_message_button, "GLOBAL_MESSAGE_TIP", tr("gm_tooltip", "Broadcast a message to all players.")))->setWidth();

    create_button = new GuiButton(left_sidebar_lower, "CREATE_OBJECT_BUTTON", tr("button", "Create..."),
        [this]() { object_creation_view->show(); }
    );
    create_button
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(create_button, "CREATE_OBJECT_TIP", tr("gm_tooltip", "Open the object creation menu to spawn new entities.")))->setWidth();

    cancel_action_button = new GuiButton(left_sidebar_lower, "CANCEL_CREATE_BUTTON", tr("button", "Cancel"),
        []()
        {
            gameGlobalInfo->on_gm_click = nullptr;
            gameGlobalInfo->on_gm_preview_trace = std::nullopt;
        }
    );
    cancel_action_button
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->hide();
    (new GuiTextTooltip(cancel_action_button, "CANCEL_CREATE_TIP", tr("gm_tooltip", "Cancel the current creation action.")))->setWidth();

    tweak_button = new GuiButton(left_sidebar_lower, "TWEAK_OBJECT", tr("button", "Tweak"),
        [this]()
        {
            for (auto entity : targets.getTargets())
            {
                tweak_dialog->open(entity);
                break;
            }
        }
    );
    tweak_button
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->hide();
    (new GuiTextTooltip(tweak_button, "TWEAK_OBJECT_TIP", tr("gm_tooltip", "Edit properties of the selected entity.")))->setWidth();

    // Player ship hailing controls
    player_comms_hail = new GuiButton(left_sidebar_lower, "HAIL_PLAYER", tr("button", "Hail ship"), 
        [this]()
        {
            for (auto obj : targets.getTargets())
            {
                if (obj.hasComponent<CommsTransmitter>())
                {
                    auto cd = getChatDialog(obj);
                    if (auto transform = obj.getComponent<sp::Transform>())
                    {
                        cd
                            ->show()
                            ->setPosition(main_radar->worldToScreen(transform->getPosition()))
                            ->setSize(300.0f, 300.0f);
                    }
                }
            }
        }
    );
    player_comms_hail
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->hide();
    (new GuiTextTooltip(player_comms_hail, "HAIL_PLAYER_TIP", tr("gm_tooltip", "Open a communication channel with the selected player ship.")))->setWidth();

    auto positionless_entity_row = new GuiElement(left_sidebar_lower, "");
    positionless_entity_row
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow)
        ->setAttribute("layout", "horizontal");

    // Database browser button and panel
    auto database_browser_panel = new GuiPanel(this, "DATABASE_BROWSER");
    database_browser_panel
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(500.0f, 600.0f)
        ->hide();

    (new GuiButton(database_browser_panel, "", tr("button", "X"),
        [database_browser_panel]() { database_browser_panel->hide(); }
    ))
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopRight)
        ->setSize(GuiElement::GuiSizeRow, GuiElement::GuiSizeRow);

    GuiElement* database_container = new GuiElement(database_browser_panel, "");
    database_container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    database_container
        ->setAttribute("padding", "20");

    (new GuiLabel(database_container, "", tr("Database entries")))
        ->setAlignment(sp::Alignment::TopCenter)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    auto db_listbox = new GuiAutoRefreshListbox(database_container, "",
        [this, database_browser_panel](int index, string value)
        {
            auto entity = sp::ecs::Entity::fromString(value);
            if (entity)
            {
                tweak_dialog->open(entity, tr("tweak-tab", "Database"));
                database_browser_panel->hide();
            }
        }
    );
    db_listbox->refresh_func = []() -> GuiAutoRefreshListbox::entry_list_t
    {
        GuiAutoRefreshListbox::entry_list_t entries;
        for (auto [entity, db] : sp::ecs::Query<Database>())
        {
            string display_name = db.name.empty()
                ? tr("(unnamed)")
                : db.name;

            // Show parent name if available
            if (db.parent)
            {
                if (auto parent_db = db.parent.getComponent<Database>())
                    display_name = parent_db->name + " > " + display_name;
            }

            entries.emplace_back(display_name, entity.toString());
        }
        return entries;
    };
    db_listbox
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "0, 20");

    (new GuiButton(database_container, "DATABASE_NEW_BTN", tr("button", "+ Create new entry"),
        [db_listbox]()
        {
            auto entity = sp::ecs::Entity::create();
            entity.addComponent<Database>();
            db_listbox->refresh();
            int index = db_listbox->indexByValue(entity.toString());
            if (index >= 0)
            {
                db_listbox->setSelectionIndex(index);
                db_listbox->scrollTo(index);
            }
        }
    ))
        ->setTextSize(30.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    (new GuiButton(positionless_entity_row, "DATABASE_BROWSER_BTN", tr("button", "DB"),
        [db_listbox, database_browser_panel]()
        {
            db_listbox->refresh();
            database_browser_panel->show();
        }
    ))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    // Missile weapon data browser button and panel
    auto mwd_browser_panel = new GuiPanel(this, "MISSILE_WEAPON_DATA_BROWSER");
    mwd_browser_panel
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(500.0f, 600.0f)
        ->hide();

    (new GuiButton(mwd_browser_panel, "", tr("button", "X"),
        [mwd_browser_panel]() { mwd_browser_panel->hide(); }
    ))
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopRight)
        ->setSize(GuiElement::GuiSizeRow, GuiElement::GuiSizeRow);

    GuiElement* mwd_container = new GuiElement(mwd_browser_panel, "");
    mwd_container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    mwd_container
        ->setAttribute("padding", "20");

    (new GuiLabel(mwd_container, "", tr("Missile weapon types")))
        ->setAlignment(sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    auto mwd_listbox = new GuiAutoRefreshListbox(mwd_container, "",
        [this, mwd_browser_panel](int index, string value)
        {
            auto entity = sp::ecs::Entity::fromString(value);
            if (entity)
            {
                tweak_dialog->open(entity, tr("tweak-tab", "Missile weapon data"));
                mwd_browser_panel->hide();
            }
        }
    );
    mwd_listbox->refresh_func = []() -> GuiAutoRefreshListbox::entry_list_t
    {
        // Keep the game-facing registry in sync with component edits made in
        // this browser. Components without a name remain visible here so the
        // GM can name them, but are not registered as usable missile types.
        MissileWeaponDataRegistry::instance().rebuild();

        GuiAutoRefreshListbox::entry_list_t entries;
        for (auto [entity, data] : sp::ecs::Query<MissileWeaponData>())
        {
            string display_name = data.locale_name.empty()
                ? (data.name.empty() ? tr("(unnamed)") : data.name)
                : data.locale_name;
            entries.emplace_back(display_name, entity.toString());
        }
        std::sort(entries.begin(), entries.end(),
            [](const auto& a, const auto& b)
            {
                return a.first.lower() < b.first.lower();
            }
        );
        return entries;
    };
    mwd_listbox
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "0, 20");

    (new GuiButton(mwd_container, "MISSILE_WEAPON_DATA_NEW_BTN", tr("button", "+ Create new missile weapon data"),
        [mwd_listbox]()
        {
            auto entity = sp::ecs::Entity::create();
            auto& data = entity.addComponent<MissileWeaponData>();

            // Give the new type a unique internal name so it is registered as
            // a usable type and appears in missile system and mount tweaks.
            const string base_name = "New missile type";
            string name = base_name;
            auto name_taken = [](const string& candidate)
            {
                if (MissileWeaponDataRegistry::instance().getIndexForName(candidate) != MW_None)
                    return true;
                for (auto [other_entity, other_data] : sp::ecs::Query<MissileWeaponData>())
                {
                    if (other_data.name == candidate)
                        return true;
                }
                return false;
            };
            for (int suffix = 2; name_taken(name); suffix++)
                name = base_name + " " + string(suffix);
            data.name = name;

            MissileWeaponDataRegistry::instance().rebuild();
            mwd_listbox->refresh();
            int index = mwd_listbox->indexByValue(entity.toString());
            if (index >= 0)
            {
                mwd_listbox->setSelectionIndex(index);
                mwd_listbox->scrollTo(index);
            }
        }
    ))
        ->setTextSize(30.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    (new GuiButton(positionless_entity_row, "MISSILE_WEAPON_DATA_BROWSER_BTN", tr("button", "MWD"),
        [mwd_listbox, mwd_browser_panel]()
        {
            mwd_listbox->refresh();
            mwd_browser_panel->show();
        }
    ))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    // Faction info browser button and panel
    auto faction_browser_panel = new GuiPanel(this, "FACTION_INFO_BROWSER");
    faction_browser_panel
        ->setPosition(0.0f, 0.0f, sp::Alignment::Center)
        ->setSize(500.0f, 600.0f)
        ->hide();

    (new GuiButton(faction_browser_panel, "", tr("button", "X"),
        [faction_browser_panel]() { faction_browser_panel->hide(); }
    ))
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopRight)
        ->setSize(GuiElement::GuiSizeRow, GuiElement::GuiSizeRow);

    GuiElement* faction_container = new GuiElement(faction_browser_panel, "");
    faction_container
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    faction_container
        ->setAttribute("padding", "20");

    (new GuiLabel(faction_container, "", tr("Factions")))
        ->setAlignment(sp::Alignment::Center)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    auto faction_listbox = new GuiAutoRefreshListbox(faction_container, "",
        [this, faction_browser_panel](int index, string value)
        {
            auto entity = sp::ecs::Entity::fromString(value);
            if (entity)
            {
                tweak_dialog->open(entity, tr("tweak-tab", "Faction info"));
                faction_browser_panel->hide();
            }
        }
    );
    faction_listbox->refresh_func = []() -> GuiAutoRefreshListbox::entry_list_t
    {
        GuiAutoRefreshListbox::entry_list_t entries;
        for (auto [entity, info] : sp::ecs::Query<FactionInfo>())
        {
            string display_name = info.locale_name.empty()
                ? (info.name.empty() ? tr("(unnamed)") : info.name)
                : info.locale_name;
            entries.emplace_back(display_name, entity.toString());
        }
        std::sort(entries.begin(), entries.end(),
            [](const auto& a, const auto& b)
            {
                return a.first.lower() < b.first.lower();
            }
        );
        return entries;
    };
    faction_listbox
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("padding", "0, 20");

    (new GuiButton(faction_container, "FACTION_INFO_NEW_BTN", tr("button", "+ Create new faction"),
        [faction_listbox]()
        {
            auto entity = sp::ecs::Entity::create();
            entity.addComponent<FactionInfo>();
            faction_listbox->refresh();
            int index = faction_listbox->indexByValue(entity.toString());
            if (index >= 0)
            {
                faction_listbox->setSelectionIndex(index);
                faction_listbox->scrollTo(index);
            }
        }
    ))
        ->setTextSize(30.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    (new GuiButton(positionless_entity_row, "FACTION_INFO_BROWSER_BTN", tr("button", "Fac"),
        [faction_listbox, faction_browser_panel]()
        {
            faction_listbox->refresh();
            faction_browser_panel->show();
        }
    ))
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeRow);

    player_ship_selector = new GuiSelector(this, "PLAYER_SHIP_SELECTOR",
        [this](int index, string value)
        {
            auto ship = sp::ecs::Entity::fromString(value);
            if (ship) target = ship;

            if (auto transform = target.getComponent<sp::Transform>())
                main_radar->setViewPosition(transform->getPosition());

            targets.set(ship);
        }
    );
    player_ship_selector
        ->setPosition(270.0f, -20.0f, sp::Alignment::BottomLeft)
        ->setSize(350.0f, GuiElement::GuiSizeRow);
    (new GuiTextTooltip(player_ship_selector, "PLAYER_SHIP_SELECTOR_TIP", tr("gm_tooltip", "Select a player ship to track on the map.")))->setWidth();

    select_more_toggle = new GuiToggleButton(this, "SEL_MORE", tr("button", "M"),
        [](bool value){}
    );
    select_more_toggle
        ->setPosition(640.0f, -20.0f, sp::Alignment::BottomLeft)
        ->setSize(GuiElement::GuiSizeRow, GuiElement::GuiSizeRow);

    select_stbo_toggle = new GuiToggleButton(this, "SEL_STBO", tr("button", "S"),
        [](bool value){}
    );
    select_stbo_toggle
        ->setPosition(640.0f + GuiElement::GuiSizeRow, -20.0f, sp::Alignment::BottomLeft)
        ->setSize(GuiElement::GuiSizeRow, GuiElement::GuiSizeRow);

    select_faction_toggle = new GuiToggleButton(this, "SEL_FAC", tr("button", "F"),
        [](bool value){}
    );
    select_faction_toggle
        ->setPosition(640.0f + 2.0f * GuiElement::GuiSizeRow, -20.0f, sp::Alignment::BottomLeft)
        ->setSize(GuiElement::GuiSizeRow, GuiElement::GuiSizeRow);

    auto right_column = new GuiElement(this, "RIGHT_COLUMN");
    right_column
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopRight)
        ->setSize(300.0f, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");
    right_column
        ->setAttribute("padding", "0, 20, 20, 20");

    info_layout = new GuiScrollContainer(right_column, "INFO_LAYOUT");
    info_layout
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("layout", "vertical");

    info_clock = new GuiKeyValueDisplay(info_layout, "INFO_CLOCK", 0.3f, tr("Clock"), "");
    info_clock->setSize(GuiElement::GuiSizeMax, 30.0f);

    order_layout = new GuiElement(right_column, "ORDER_LAYOUT");
    order_layout
        ->setSize(GuiElement::GuiSizeMax, 180.0f)
        ->setAttribute("layout", "verticalbottom");

    (new GuiLabel(order_layout, "ORDERS_HELP", tr("Right click to issue movement/target orders"), 20.0f))->setSize(GuiElement::GuiSizeMax, 30.0f);

    GuiButton* order_defend = new GuiButton(order_layout, "ORDER_DEFEND_LOCATION", tr("Defend location"),
        [this]()
        {
        for (auto target : targets.getTargets())
        {
            if (auto ai = target.getComponent<AIController>())
            {
                if (auto transform = target.getComponent<sp::Transform>())
                {
                    ai->orders = AIOrder::DefendLocation;
                    ai->order_target_location = transform->getPosition();
                }
            }
        }
    });
    order_defend
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);
    (new GuiTextTooltip(order_defend, "ORDER_DEFEND_TIP", tr("gm_tooltip", "Order selected AI entities to defend their current location.")))->setWidth();

    GuiButton* order_stand_ground = new GuiButton(order_layout, "ORDER_STAND_GROUND", tr("Stand ground"), [this]()
    {
        for (auto obj : targets.getTargets())
        {
            if (auto ai = obj.getComponent<AIController>())
                ai->orders = AIOrder::StandGround;
        }
    });
    order_stand_ground
        ->setTextSize(20)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);
    (new GuiTextTooltip(order_stand_ground, "ORDER_STAND_GROUND_TIP", tr("gm_tooltip", "Order selected AI entities to hold position and attack nearby enemies.")))->setWidth();

    GuiButton* order_roaming = new GuiButton(order_layout, "ORDER_ROAMING", tr("Roaming"), [this]()
    {
        for (auto obj : targets.getTargets())
        {
            if (auto ai = obj.getComponent<AIController>())
            {
                ai->orders = AIOrder::Roaming;
                ai->order_target_location = {0, 0};
            }
        }
    });
    order_roaming
        ->setTextSize(20)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);
    (new GuiTextTooltip(order_roaming, "ORDER_ROAMING_TIP", tr("gm_tooltip", "Order selected AI entities to roam freely and engage enemies.")))->setWidth();

    GuiButton* order_idle = new GuiButton(order_layout, "ORDER_IDLE", tr("Idle"), [this]()
    {
        for (auto obj : targets.getTargets())
        {
            if (auto ai = obj.getComponent<AIController>())
                ai->orders = AIOrder::Idle;
        }
    });
    order_idle
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);
    (new GuiTextTooltip(order_idle, "ORDER_IDLE_TIP", tr("gm_tooltip", "Order selected AI entities to stop all actions.")))->setWidth();

    (new GuiLabel(order_layout, "ORDERS_LABEL", tr("Orders"), 20.0f))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    // Player ship waypoint controls (shown when a player ship is selected)
    gm_player_waypoint_layout = new GuiElement(right_column, "GM_WP_LAYOUT");
    gm_player_waypoint_layout
        ->setSize(GuiElement::GuiSizeMax, 180.0f)
        ->setAttribute("layout", "verticalbottom");

    gm_delete_waypoint_button = new GuiToggleButton(gm_player_waypoint_layout, "GM_WP_DELETE", tr("button", "Delete waypoint"),
        [this](bool value)
        {
            // Cancel add mode when entering delete mode.
            gm_delete_waypoint_mode = value;
            if (value && gm_add_waypoint_mode)
            {
                gm_add_waypoint_mode = false;
                gm_waypoint_target_ship = {};
                gm_add_waypoint_button->setValue(false);
            }
        }
    );
    gm_delete_waypoint_button
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    // Toggle button to enter/exit waypoint placement mode for the selected player ship.
    gm_add_waypoint_button = new GuiToggleButton(gm_player_waypoint_layout, "GM_WP_ADD", tr("button", "Add waypoint"),
        [this](bool value)
        {
            if (value)
            {
                // Enter waypoint placement mode for the selected player ship.
                for (auto entity : targets.getTargets())
                {
                    if (entity.hasComponent<PlayerControl>())
                    {
                        gm_waypoint_target_ship = entity;
                        gm_add_waypoint_mode = true;
                        // Cancel delete mode if active.
                        if (gm_delete_waypoint_mode)
                        {
                            gm_delete_waypoint_mode = false;
                            gm_delete_waypoint_button->setValue(false);
                        }
                        return;
                    }
                }
                // No player ship found; revert toggle.
                gm_add_waypoint_button->setValue(false);
            }
            else
            {
                gm_add_waypoint_mode = false;
                gm_waypoint_target_ship = {};
            }
        }
    );
    gm_add_waypoint_button
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    gm_route_toggle = new GuiToggleButton(gm_player_waypoint_layout, "GM_WP_ROUTE", tr("Draw route for this waypoint set"),
        [this](bool value)
        {
            for (auto entity : targets.getTargets())
            {
                if (entity.hasComponent<PlayerControl>())
                {
                    if (auto wp = entity.getComponent<Waypoints>())
                        wp->setRoute(value, gm_waypoint_set);
                    break;
                }
            }
        }
    );
    gm_route_toggle
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    gm_waypoint_set_selector = new GuiSelector(gm_player_waypoint_layout, "GM_WP_SET",
        [this](int index, string value)
        {
            gm_waypoint_set = index + 1;
            // Sync route toggle when set changes
            for (auto entity : targets.getTargets())
            {
                if (entity.hasComponent<PlayerControl>())
                {
                    if (auto wp = entity.getComponent<Waypoints>())
                        gm_route_toggle->setValue(wp->is_route[gm_waypoint_set - 1]);
                    break;
                }
            }
        }
    );
    gm_waypoint_set_selector
        ->setTextSize(20.0f)
        ->setOptions({
            tr("Waypoint set 1"),
            tr("Waypoint set 2"),
            tr("Waypoint set 3"),
            tr("Waypoint set 4")
        })
        ->setSelectionIndex(0)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    // Toggle button to show waypoints.
    gm_show_waypoints_button = new GuiToggleButton(gm_player_waypoint_layout, "GM_WP_SHOW", tr("button", "Show waypoints"),
        [this](bool value)
        {
            if (value) main_radar->enableWaypoints();
            else main_radar->disableWaypoints();
        }
    );
    gm_show_waypoints_button
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    (new GuiLabel(gm_player_waypoint_layout, "GM_WP_LABEL", tr("Waypoints"), 20.0f))
        ->addBackground()
        ->setSize(GuiElement::GuiSizeMax, 30.0f);

    auto map_controls = new GuiElement(right_column, "MAP_CONTROLS");
    map_controls
        ->setPosition(0.0f, 0.0f, sp::Alignment::BottomRight)
        ->setSize(GuiElement::GuiSizeMax, 75.0f)
        ->setAttribute("layout", "verticalbottom");

    auto map_controls_row = new GuiElement(map_controls, "");
    map_controls_row
        ->setSize(GuiElement::GuiSizeMax, 50.0f)
        ->setAttribute("layout", "horizontalright");

    zoom_slider = new GuiRadarZoomSlider(map_controls_row, "ZOOM_SLIDER", MIN_ZOOM_DISTANCE, MAX_ZOOM_DISTANCE, LONG_RANGE_DISTANCE, main_radar);
    zoom_slider
        ->setZoomReference(LONG_RANGE_DISTANCE)
        ->setLabelPrecision(3)
        ->setSize(250.0f, GuiElement::GuiSizeMax);

    if (view_3d_available)
    {
        view_3d_button = new GuiToggleButton(map_controls_row, "GM_3D_VIEW_BUTTON", tr("button", "3D"),
            [this](bool value) { set3DViewEnabled(value); }
        );
        view_3d_button
            ->setSize(50.0f, GuiElement::GuiSizeMax);
        (new GuiTextTooltip(view_3d_button, "GM_3D_VIEW_TIP", tr("gm_tooltip", "Toggle rendering the map as a 3D viewport.")))->setWidth();
    }

    map_controls_row = new GuiElement(map_controls, "");
    map_controls_row
        ->setSize(GuiElement::GuiSizeMax, 25.0f)
        ->setAttribute("layout", "horizontalright");

    copy_scenario_button = new GuiButton(map_controls_row, "COPY_SCENARIO_BUTTON", tr("button", "Copy scenario"),
        [this]() { Clipboard::setClipboard(getScriptExport(false)); }
    );
    copy_scenario_button
        ->setTextSize(20.0f)
        ->setSize(125.0f, 25.0f);
    (new GuiTextTooltip(copy_scenario_button, "COPY_SCENARIO_TIP", tr("gm_tooltip", "Copy all entities as a Lua script to the clipboard.")))->setWidth();

    copy_selected_button = new GuiButton(map_controls_row, "COPY_SELECTED_BUTTON", tr("button", "Copy selected"),
        [this]() { Clipboard::setClipboard(getScriptExport(true)); }
    );
    copy_selected_button
        ->setTextSize(20.0f)
        ->setSize(125.0f, 25.0f);
    (new GuiTextTooltip(copy_selected_button, "COPY_SELECTED_TIP", tr("gm_tooltip", "Copy only selected entities as a Lua script to the clipboard.")))->setWidth();

    chat_layer = new GuiElement(this, "");
    chat_layer
        ->setPosition(0.0f, 0.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax);

    tweak_dialog = new GuiEntityTweak(this);
    tweak_dialog->hide();

    global_message_entry = new GuiGlobalMessageEntryView(this);
    global_message_entry->hide();

    object_creation_view = new GuiObjectCreationView(this);
    object_creation_view->hide();

    message_frame = new GuiPanel(this, "");
    message_frame
        ->setPosition(0.0f, 0.0f, sp::Alignment::TopCenter)
        ->setSize(900.0f, 240.0f)
        ->hide()
        ->setAttribute("padding", "20");
    message_frame
        ->setAttribute("layout", "vertical");

    message_text = new GuiScrollFormattedText(message_frame, "", "");
    message_text
        ->setTextSize(20.0f)
        ->setSize(GuiElement::GuiSizeMax, GuiElement::GuiSizeMax)
        ->setAttribute("margin", "0, 20, 0, 0");

    message_close_button = new GuiButton(message_frame, "", tr("button", "Close"),
        [this]()
        {
            if (!gameGlobalInfo->gm_messages.empty())
                gameGlobalInfo->gm_messages.pop_front();
            message_text->scrollToFraction(0.0f);
        }
    );
    message_close_button
        ->setTextSize(30.0f)
        ->setPosition(0.0f, 0.0f, sp::Alignment::BottomRight)
        ->setSize(150.0f, 50.0f);

    keyboard_help = new GuiHotkeyHelpOverlay(this, {
        tr("hotkey_menu", "General"),
        tr("hotkey_menu", "GM screen")
    });

    gameGlobalInfo->on_gm_click = nullptr;
}

// Due to a suspected compiler bug, this deconstructor must be explicitly
// defined.
GameMasterScreen::~GameMasterScreen()
{
    if (P<MouseRenderer> mouse_renderer = engine->getObject("mouseRenderer"))
    {
        mouse_renderer->setPrimary("cursors/mouse.png");
        mouse_renderer->setCursorHotspotTopLeft();
    }
}

void GameMasterScreen::set3DViewEnabled(bool enabled)
{
    if (!viewport_3d) return;

    view_3d_enabled = enabled;
    viewport_3d->setVisible(enabled);
    main_radar->setBackgroundAlpha(enabled ? 0 : 255);
    main_radar->setSectorGridOpacity(enabled ? 0.4f : 1.0f);
    main_radar->setRadarTraceOpacity(enabled ? 0.1f : 1.0f);
    if (view_3d_button) view_3d_button->setValue(enabled);
}

void GameMasterScreen::update(float delta)
{
    float mouse_wheel_delta = keys.zoom_in.getContinuousValue() + keys.zoom_in.getAxis0Value() + keys.zoom_in.getAxis1Value() - keys.zoom_out.getContinuousValue() - keys.zoom_out.getAxis0Value() - keys.zoom_out.getAxis1Value();

    if (mouse_wheel_delta != 0.0f)
    {
        float view_distance = std::clamp(main_radar->getDistance() * (1.0f - (mouse_wheel_delta * 0.1f)), MIN_ZOOM_DISTANCE, MAX_ZOOM_DISTANCE);
        main_radar->setDistance(view_distance);

        if (view_distance <= SHORT_RANGE_DISTANCE) main_radar->shortRange();
        else main_radar->longRange();
    }
    if (keys.zoom_in.isDiscreteStepDown() || keys.zoom_in.isRepeatReady())
    {
        float view_distance = std::clamp(main_radar->getDistance() * 0.9f, 5000.0f, 1000000.0f);
        main_radar->setDistance(view_distance);

        if (view_distance < 10000.0f) main_radar->shortRange();
        else main_radar->longRange();
    }
    if (keys.zoom_out.isDiscreteStepDown() || keys.zoom_out.isRepeatReady())
    {
        float view_distance = std::clamp(main_radar->getDistance() * 1.1f, 5000.0f, 1000000.0f);
        main_radar->setDistance(view_distance);

        if (view_distance < 10000.0f) main_radar->shortRange();
        else main_radar->longRange();
    }

    if (keys.gm_delete.isDiscreteStepDown())
        for (auto obj : targets.getTargets()) obj.destroy();

    if (keys.gm_clipboardcopy.isDiscreteStepDown())
        Clipboard::setClipboard(getScriptExport(false));

    // Toggle keyboard help.
    if (keys.help.getDown())
        keyboard_help->frame->setVisible(!keyboard_help->frame->isVisible());

    if (keys.escape.getDown())
    {
        destroy();
        returnToShipSelection(getRenderLayer());
    }

    const float game_speed = engine->getGameSpeed();
    if (keys.pause.getDown())
    {
        if (game_server && !gameGlobalInfo->getVictoryFaction())
        {
            engine->setGameSpeed(
                game_speed > 0.0f
                    ? 0.0f
                    : game_speed_values[game_time_scale->getSelectionIndex()]
            );
        }
    }

    if (game_speed == 0.0f)
    {
        pause_button->setValue(true);
        game_time_scale
            ->setSelectionIndex(3)
            ->disable();
    }
    else
    {
        pause_button->setValue(false);
        game_time_scale->enable();

        {
            int idx = -1;
            for (int i = 0; i < static_cast<int>(sizeof(game_speed_values) / sizeof(game_speed_values[0])); i++)
            {
                if (fabsf(game_speed - game_speed_values[i]) < 0.01f)
                {
                    idx = i;
                    break;
                }
            }

            if (idx >= 0) game_time_scale->setSelectionIndex(idx);
        }
    }

    // Toggle callsigns.
    if (keys.gm_show_callsigns.isDiscreteStepDown())
        main_radar->showCallsigns(!main_radar->getCallsigns());

    // Toggle waypoint visibility.
    if (keys.gm_show_waypoints.isDiscreteStepDown())
    {
        if (main_radar->getWaypoints()) main_radar->disableWaypoints();
        else main_radar->enableWaypoints();
    }

    // Toggle health bars.
    if (keys.gm_show_health_bars.isDiscreteStepDown())
        show_health_bars = !show_health_bars;

    // Toggle shields, beam arcs, and AI targeting overlays.
    if (keys.gm_show_shields.isDiscreteStepDown())
    {
        show_shield_segments = !show_shield_segments;
        main_radar->setShieldsVisible(show_shield_segments);
    }
    if (keys.gm_show_beam_arcs.isDiscreteStepDown())
    {
        show_beam_arcs = !show_beam_arcs;
        main_radar->setBeamArcsVisible(show_beam_arcs);
    }
    if (keys.gm_show_ai_targets.isDiscreteStepDown())
    {
        show_ai_targets = !show_ai_targets;
        main_radar->setAITargetsVisible(show_ai_targets);
    }

    // Toggle 3D view.
    if (view_3d_available && keys.gm_toggle_3d.isDiscreteStepDown())
        set3DViewEnabled(!view_3d_enabled);

    bool has_object = false;
    has_cpu_ship = false;
    has_player_ship = false;
    has_teleporter = false;

    // Add and remove entries from the player ship list.
    for (auto [entity, pc] : sp::ecs::Query<PlayerControl>())
    {
        string ship_name;
        if (auto tn = entity.getComponent<TypeName>())
            ship_name += " " + tn->type_name;
        if (auto cs = entity.getComponent<CallSign>())
            ship_name += " " + cs->callsign;
        if (player_ship_selector->indexByValue(entity.toString()) == -1)
            player_ship_selector->addEntry(ship_name, entity.toString());
        else
            player_ship_selector->setEntryName(player_ship_selector->indexByValue(entity.toString()), ship_name);

        auto transmitter = entity.getComponent<CommsTransmitter>();
        if (transmitter && (transmitter->state == CommsTransmitter::State::BeingHailedByGM || transmitter->state == CommsTransmitter::State::ChannelOpenGM))
        {
            auto cd = getChatDialog(entity);
            if (!cd->isVisible())
            {
                if (auto transform = entity.getComponent<sp::Transform>())
                    cd->show()->setPosition(main_radar->worldToScreen(transform->getPosition()))->setSize(300, 300);
            }
        }
    }
    for (int n = 0; n < player_ship_selector->entryCount(); n++)
    {
        if (!sp::ecs::Entity::fromString(player_ship_selector->getEntryValue(n)))
            player_ship_selector->removeEntry(n);
    }

    // Record object type.
    for (auto entity : targets.getTargets())
    {
        if (entity.hasComponent<AIController>()) has_cpu_ship = true;
        if (entity.hasComponent<PlayerControl>()) has_player_ship = true;
        if (entity.hasComponent<Teleporter>() && !entity.hasComponent<AIController>())
            has_teleporter = true;
        has_object = true;
    }

    // Show player ship selector only if there are player ships.
    player_ship_selector->setVisible(player_ship_selector->entryCount() > 0);

    // Show tweak button.
    tweak_button->setVisible(has_object);

    order_layout->setVisible(has_cpu_ship);
    player_comms_hail->setVisible(has_player_ship);

    // Manage waypoint mode state.
    if (!has_player_ship && gm_delete_waypoint_mode)
    {
        gm_delete_waypoint_mode = false;
        gm_delete_waypoint_button->setValue(false);
    }
    gm_player_waypoint_layout->setVisible(has_player_ship);
    gm_add_waypoint_button->setVisible(main_radar->getWaypoints());
    gm_delete_waypoint_button->setVisible(main_radar->getWaypoints());
    gm_route_toggle->setVisible(gameGlobalInfo->enable_waypoint_routes && main_radar->getWaypoints());
    gm_waypoint_set_selector->setVisible(gameGlobalInfo->enable_multiple_waypoint_sets && main_radar->getWaypoints());

    if (!gameGlobalInfo->enable_multiple_waypoint_sets && gm_waypoint_set != 1)
    {
        gm_waypoint_set = 1;
        gm_waypoint_set_selector->setSelectionIndex(0);
    }

    // Sync route toggle from the selected player ship.
    if (has_player_ship)
    {
        for (auto entity : targets.getTargets())
        {
            if (entity.hasComponent<PlayerControl>())
            {
                if (auto wp = entity.getComponent<Waypoints>())
                    gm_route_toggle->setValue(wp->is_route[gm_waypoint_set - 1]);
                break;
            }
        }
    }

    // Update mission clock
    info_clock->setValue(gameGlobalInfo->getMissionTime());

    // Store k/vs in order.
    std::vector<std::pair<string, string>> selection_info;
    // Track selection indices to determine "*mixed*" state.
    std::unordered_map<string, size_t> selection_info_index;

    // List position if only one entity is selected.
    if (targets.getTargets().size() == 1)
    {
        if (auto t = targets.get().getComponent<sp::Transform>())
        {
            string pos_key = trMark("gm_info", "Position");
            string pos_val = string(t->getPosition().x, 0) + "," + string(t->getPosition().y, 0);
            auto it = selection_info_index.find(pos_key);
            if (it == selection_info_index.end())
            {
                selection_info_index[pos_key] = selection_info.size();
                selection_info.emplace_back(pos_key, pos_val);
            }
            else selection_info[it->second].second = pos_val;
        }
    }

    // For each selected object, determine and report their type.
    for (auto entity : targets.getTargets())
    {
        for (auto& [key, value] : getGMInfo(entity))
        {
            auto it = selection_info_index.find(key);
            if (it == selection_info_index.end())
            {
                selection_info_index[key] = selection_info.size();
                selection_info.emplace_back(key, value);
            }
            else if (selection_info[it->second].second != value)
                selection_info[it->second].second = tr("*mixed*");
        }
    }

    // List GM info items for selection, if any.
    unsigned int cnt = 0;
    for (auto& [key, value] : selection_info)
    {
        if (cnt == info_items.size())
        {
            info_items.push_back(new GuiKeyValueDisplay(info_layout, "INFO_" + string(cnt), 0.3f, key, value));
            info_items[cnt]->setSize(GuiElement::GuiSizeMax, 30.0f);
        }
        else
        {
            info_items[cnt]
                ->setKey(tr("gm_info", key))
                ->setValue(value)
                ->show();
        }
        cnt++;
    }

    while (cnt < info_items.size())
    {
        info_items[cnt]->hide();
        cnt++;
    }

    bool gm_functions_changed = gm_script_options->entryCount() != static_cast<int>(gameGlobalInfo->gm_callback_functions.size());
    auto it = gameGlobalInfo->gm_callback_functions.begin();
    for (int n = 0; !gm_functions_changed && n<gm_script_options->entryCount(); n++)
    {
        if (gm_script_options->getEntryName(n) != it->name)
            gm_functions_changed = true;
        it++;
    }

    if (gm_functions_changed)
    {
        gm_script_options->setOptions({});
        for (const GMScriptCallback& callback : gameGlobalInfo->gm_callback_functions)
            gm_script_options->addEntry(callback.name, callback.name);
    }

    if (!gameGlobalInfo->gm_messages.empty())
    {
        const auto& message = gameGlobalInfo->gm_messages.front();
        message_text->setText(message);
        message_frame->show();
    }
    else message_frame->hide();

    P<MouseRenderer> mouse_renderer = engine->getObject("mouseRenderer");

    if (gameGlobalInfo->on_gm_click)
    {
        create_button->hide();
        object_creation_view->hide();
        cancel_action_button->show();
    }
    else
    {
        create_button->show();
        cancel_action_button->hide();
    }

    // Set cursor mode from the combination of drag state, GM screen state, and
    // held modifier keys. Modifier flags are OR'd so combos set multiple flags
    // simultaneously.
    auto mods = SDL_GetModState();
    if (click_and_drag_state == ClickAndDragState::None
        || click_and_drag_state == ClickAndDragState::ClickSelectOrBoxSelect)
    {
        /*
        if (mouse_wheel_delta != 0.0f)
            gm_cursor_mode = GMCursorMode::ZoomCamera;
        else */ if (gameGlobalInfo->on_gm_click)
            gm_cursor_mode = GMCursorMode::CreateEntity;
        else
        {
            gm_cursor_mode = GMCursorMode::None;
            if (mods & SDL_KMOD_SHIFT || select_more_toggle->getValue())
                gm_cursor_mode |= GMCursorMode::AddToSelection;
            if (mods & SDL_KMOD_CTRL || select_stbo_toggle->getValue())
                gm_cursor_mode |= GMCursorMode::SelectShips;
            if (mods & SDL_KMOD_ALT || select_faction_toggle->getValue())
                gm_cursor_mode |= GMCursorMode::SelectFaction;
        }
    }
    else if (click_and_drag_state == ClickAndDragState::BoxSelect)
    {
        gm_cursor_mode = GMCursorMode::SelectArea;
        if (mods & SDL_KMOD_SHIFT || select_more_toggle->getValue())
            gm_cursor_mode |= GMCursorMode::AddToSelection;
        if (mods & SDL_KMOD_CTRL || select_stbo_toggle->getValue())
            gm_cursor_mode |= GMCursorMode::SelectShips;
        if (mods & SDL_KMOD_ALT || select_faction_toggle->getValue())
            gm_cursor_mode |= GMCursorMode::SelectFaction;
    }
    else if (click_and_drag_state == ClickAndDragState::DragViewOrOrder)
        gm_cursor_mode = GMCursorMode::SetAITarget;
    else if (click_and_drag_state == ClickAndDragState::DragView)
        gm_cursor_mode = GMCursorMode::PanCamera;
    else if (click_and_drag_state == ClickAndDragState::CreateWithDrag)
        gm_cursor_mode = GMCursorMode::SetDirection;
    else if (click_and_drag_state == ClickAndDragState::ClickSelectOrDragObjects
             || click_and_drag_state == ClickAndDragState::DragObjects)
        gm_cursor_mode = GMCursorMode::MoveEntities;

    // Render modal mouse cursors. Exclusive modes replace the cursor sprite.
    // Composite SelectArea and modifier flags (SelectShips, SelectFaction,
    // AddToSelection) as overlays on the default cursor.
    if (mouse_renderer)
    {
        mouse_renderer->setCursorHotspotTopLeft();
        mouse_renderer->clearOverlays();

        if ((gm_cursor_mode & (GMCursorMode::CreateEntity | GMCursorMode::SetDirection)) != GMCursorMode::None)
        {
            mouse_renderer->setPrimary("cursors/mouse_create.png");
            mouse_renderer->setCursorHotspotCenter();
        }
        else if ((gm_cursor_mode & GMCursorMode::MoveEntities) != GMCursorMode::None)
        {
            mouse_renderer->setPrimary("cursors/mouse.png");
            mouse_renderer->addOverlay("cursors/mouse_pan.png", {20.0f, 20.0f}, 32.0f, {255, 255, 255, 255});
        }
        else if ((gm_cursor_mode & GMCursorMode::SetAITarget) != GMCursorMode::None)
        {
            // TODO: Modify by order type, or if blind (+Shift)
            mouse_renderer->setPrimary("cursors/mouse_ai_target.png", 32.0f, {255, 64, 64, 255});
            mouse_renderer->setCursorHotspotCenter();
        }
        else if ((gm_cursor_mode & GMCursorMode::ZoomCamera) != GMCursorMode::None)
        {
            mouse_renderer->setPrimary("cursors/mouse_zoom.png");
            mouse_renderer->setCursorHotspotCenter();
        }
        else if ((gm_cursor_mode & GMCursorMode::PanCamera) != GMCursorMode::None)
        {
            mouse_renderer->setPrimary("cursors/mouse_pan.png", 32.0f, {192, 192, 255, 255});
            mouse_renderer->setCursorHotspotCenter();
        }
        else
        {
            mouse_renderer->setPrimary("cursors/mouse.png");

            // Layer 1: selection area indicator.
            if ((gm_cursor_mode & GMCursorMode::SelectArea) != GMCursorMode::None)
                mouse_renderer->addOverlay("cursors/mouse_selection.png", {16.0f, 16.0f}, 32.0f, {192, 192, 255, 255});

            glm::u8vec4 overlay_color = {192, 192, 255, 255};
            if ((gm_cursor_mode & GMCursorMode::SelectFaction) != GMCursorMode::None)
                if (auto* info = FactionInfo::find(faction_selector->getSelectionValue()))
                    overlay_color = info->gm_color;

            // Layer 2: mode type (ship or faction filter).
            if ((gm_cursor_mode & GMCursorMode::SelectShips) != GMCursorMode::None)
                mouse_renderer->addOverlay("cursors/mouse_ship.png", {20.0f, 20.0f}, 32.0f, overlay_color);
            else if ((gm_cursor_mode & GMCursorMode::SelectFaction) != GMCursorMode::None)
                mouse_renderer->addOverlay("cursors/mouse_faction.png", {20.0f, 20.0f}, 32.0f, overlay_color);

            // Layer 3: addition option (add to selection).
            if ((gm_cursor_mode & GMCursorMode::AddToSelection) != GMCursorMode::None)
                mouse_renderer->addOverlay("cursors/mouse_create.png", {10.0f, -5.0f}, 32.0f, overlay_color);
        }
    }
}

void GameMasterScreen::onMouseDown(sp::io::Pointer::Button button, glm::vec2 position)
{
    if (click_and_drag_state != ClickAndDragState::None) return;

    // Defer map click handling to mouse-up; onMouseDown is dispatched twice
    // during GUI click targeting.
    if (map_draw_add_callback || pick_position_callback || pick_entity_callback)
    {
        map_click_button = button;
        map_click_ctrl = (SDL_GetModState() & SDL_KMOD_CTRL) != 0;
        return;
    }

    if (button == sp::io::Pointer::Button::Left && main_radar->getWaypoints())
    {
        // Check if the click is near any player ship waypoint.
        float min_drag_distance = main_radar->getDistance() / 450.0f * 10.0f;
        glm::vec2 click_screen = main_radar->worldToScreen(position);
        int max_sets = (gameGlobalInfo && gameGlobalInfo->enable_multiple_waypoint_sets) ? Waypoints::MAX_SETS : 1;
        for (auto [entity, waypoints] : sp::ecs::Query<Waypoints>())
        {
            for (auto& wp : waypoints.waypoints)
            {
                if (wp.set_id < 1 || wp.set_id > max_sets) continue;
                if (gm_delete_waypoint_mode)
                {
                    // Delete mode uses icon and label size for hitbox.
                    glm::vec2 wp_screen = main_radar->worldToScreen(wp.position);
                    glm::vec2 delta = click_screen - wp_screen;
                    if (delta.x >= -30.0f && delta.x <= 30.0f && delta.y >= -22.0f && delta.y <= 18.0f)
                    {
                        waypoints.remove(wp.id, wp.set_id);
                        return;
                    }
                }
                else if (glm::length(wp.position - position) < min_drag_distance)
                {
                    gm_drag_waypoint_id  = wp.id;
                    gm_drag_waypoint_set = wp.set_id;
                    gm_drag_waypoint_ship = entity;
                    drag_start_position = position;
                    drag_previous_position = position;
                    return;
                }
            }
        }
    }

    // While placing or deleting waypoints, don't enter any other drag/select states.
    if (gm_add_waypoint_mode || gm_delete_waypoint_mode) return;

    if (button == sp::io::Pointer::Button::Right)
    {
        // Right-clicking sets a selected Teleporter's target, or gives a
        // selected CPU ship an order. Right-click dragging only pans the view.
        if (has_cpu_ship || has_teleporter) click_and_drag_state = ClickAndDragState::DragViewOrOrder;
        else click_and_drag_state = ClickAndDragState::DragView;
    }
    else
    {
        if (gameGlobalInfo->on_gm_click) click_and_drag_state = ClickAndDragState::CreateWithDrag;
        else
        {
            click_and_drag_state = ClickAndDragState::ClickSelectOrBoxSelect;
            float min_drag_distance = main_radar->getDistance() / 450.0f * 10.0f;

            for (auto obj : targets.getTargets())
            {
                if (auto transform = obj.getComponent<sp::Transform>())
                {
                    if (glm::length(transform->getPosition() - position) < min_drag_distance)
                        click_and_drag_state = ClickAndDragState::ClickSelectOrDragObjects;
                }
            }
        }
    }

    drag_start_position = position;
    drag_previous_position = position;
}

void GameMasterScreen::onMouseDrag(glm::vec2 position)
{
    // Handle waypoint dragging.
    if (gm_drag_waypoint_id >= 0)
    {
        if (auto wp = gm_drag_waypoint_ship.getComponent<Waypoints>())
            wp->move(gm_drag_waypoint_id, position, gm_drag_waypoint_set);

        drag_previous_position = position;
        return;
    }

    switch (click_and_drag_state)
    {
    case ClickAndDragState::DragViewOrOrder:
    case ClickAndDragState::DragView:
        click_and_drag_state = ClickAndDragState::DragView;
        main_radar->setViewPosition(main_radar->getViewPosition() - (position - drag_previous_position));
        position -= (position - drag_previous_position);
        break;
    case ClickAndDragState::ClickSelectOrDragObjects:
    case ClickAndDragState::DragObjects:
        click_and_drag_state = ClickAndDragState::DragObjects;
        for (auto obj : targets.getTargets())
        {
            if (auto transform = obj.getComponent<sp::Transform>())
                transform->setPosition(transform->getPosition() + (position - drag_previous_position));
        }
        break;
    case ClickAndDragState::ClickSelectOrBoxSelect:
    case ClickAndDragState::BoxSelect:
        click_and_drag_state = ClickAndDragState::BoxSelect;
        {
            auto p0 = main_radar->worldToScreen(drag_start_position);
            auto p1 = main_radar->worldToScreen(position);
            if (p0.x > p1.x) std::swap(p0.x, p1.x);
            if (p0.y > p1.y) std::swap(p0.y, p1.y);
            box_selection_overlay->show();
            box_selection_overlay->setPosition(p0, sp::Alignment::TopLeft);
            box_selection_overlay->setSize(p1 - p0);
        }
        break;
    case ClickAndDragState::CreateWithDrag:
    default:
        break;
    }
    drag_previous_position = position;
}

void GameMasterScreen::onMouseUp(glm::vec2 position)
{
    if (map_draw_add_callback || pick_position_callback || pick_entity_callback)
    {
        const auto button = map_click_button;
        const bool ctrl = map_click_ctrl;
        map_click_button = sp::io::Pointer::Button::Left;
        map_click_ctrl = false;

        if (button == sp::io::Pointer::Button::Right)
        {
            if (map_draw_add_callback) cancelMapDraw();
            else cancelMapPick();
            return;
        }
        if (button != sp::io::Pointer::Button::Left)
            return;

        if (map_draw_add_callback)
        {
            if (ctrl)
            {
                if (map_draw_remove_last_callback)
                    map_draw_remove_last_callback();
            }
            else
            {
                map_draw_add_callback(position);
            }
            return;
        }

        if (pick_position_callback)
        {
            auto callback = std::move(pick_position_callback);
            pick_position_callback = nullptr;
            pick_entity_callback = nullptr;
            if (callback) callback(position);
            finishMapPick();
        }
        else
        {
            auto picked = findEntityAt(position);
            if (!picked) return;
            auto callback = std::move(pick_entity_callback);
            pick_position_callback = nullptr;
            pick_entity_callback = nullptr;
            if (callback) callback(picked);
            finishMapPick();
        }
        return;
    }

    // Finish waypoint drag.
    if (gm_drag_waypoint_id >= 0)
    {
        if (auto wp = gm_drag_waypoint_ship.getComponent<Waypoints>())
            wp->move(gm_drag_waypoint_id, position, gm_drag_waypoint_set);

        gm_drag_waypoint_id  = -1;
        gm_drag_waypoint_set = -1;
        gm_drag_waypoint_ship = {};
        return;
    }

    // GM waypoint placement for a selected player ship.
    if (gm_add_waypoint_mode && gm_waypoint_target_ship)
    {
        bool set_full = false;

        if (auto wp = gm_waypoint_target_ship.getComponent<Waypoints>())
            set_full = (wp->addNew(position, gm_waypoint_set) < 0);

        if (set_full)
        {
            gm_add_waypoint_mode = false;
            gm_waypoint_target_ship = {};
            gm_add_waypoint_button->setValue(false);
        }

        return;
    }

    auto mods = SDL_GetModState();
    const bool shift_down = mods & SDL_KMOD_SHIFT || select_more_toggle->getValue();
    const bool ctrl_down = mods & SDL_KMOD_CTRL || select_stbo_toggle->getValue();
    const bool alt_down = mods & SDL_KMOD_ALT || select_faction_toggle->getValue();

    switch (click_and_drag_state)
    {
    case ClickAndDragState::DragViewOrOrder:
        {
            // Right-click, with or without modifier
            sp::ecs::Entity target;
            glm::vec2 target_position;

            for (auto entity : sp::TransformQuery::queryArea(position, position))
            {
                auto transform = entity.getComponent<sp::Transform>();
                if (!transform) continue;
                if (!target || glm::length(position - transform->getPosition()) < glm::length(position - target_position))
                {
                    target = entity;
                    target_position = transform->getPosition();
                }
            }

            glm::vec2 upper_bound(-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max());
            glm::vec2 lower_bound(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());

            for (auto entity : targets.getTargets())
            {
                if (!entity.hasComponent<AIController>()) continue;

                auto transform = entity.getComponent<sp::Transform>();
                if (!transform) continue;

                lower_bound.x = std::min(lower_bound.x, transform->getPosition().x);
                lower_bound.y = std::min(lower_bound.y, transform->getPosition().y);
                upper_bound.x = std::max(upper_bound.x, transform->getPosition().x);
                upper_bound.y = std::max(upper_bound.y, transform->getPosition().y);
            }
            glm::vec2 objects_center = (upper_bound + lower_bound) / 2.0f;

            for (auto entity : targets.getTargets())
            {
                if (auto ai = entity.getComponent<AIController>())
                {
                    if (target && target != entity && target.hasComponent<Hull>())
                    {
                        if (Faction::getRelation(entity, target) == FactionRelation::Enemy)
                        {
                            ai->orders = AIOrder::Attack;
                            ai->order_target = target;
                        }
                        else
                        {
                            auto port = entity.getComponent<DockingPort>();
                            auto bay = target.getComponent<DockingBay>();
                            if (!shift_down
                                && port
                                && bay
                                && port->canDockOn(*bay) != DockingStyle::None
                            ) ai->orders = AIOrder::Dock;
                            else ai->orders = AIOrder::DefendTarget;

                            ai->order_target = target;
                        }
                    }
                    else
                    {
                        if (shift_down) ai->orders = AIOrder::FlyTowardsBlind;
                        else ai->orders = AIOrder::FlyTowards;

                        if (auto transform = entity.getComponent<sp::Transform>())
                            ai->order_target_location = position + transform->getPosition() - objects_center;
                        else
                            ai->order_target_location = position;
                    }
                }
                else if (auto teleporter = entity.getComponent<Teleporter>())
                {
                    teleporter->target_coordinates = position;
                }
            }

            // If nothing matches, clear on_gm properties.
            gameGlobalInfo->on_gm_click = nullptr;
            gameGlobalInfo->on_gm_preview_trace = std::nullopt;
        }
        break;
    case ClickAndDragState::ClickSelectOrBoxSelect:
    case ClickAndDragState::ClickSelectOrDragObjects:
    case ClickAndDragState::BoxSelect:
        {
            std::vector<sp::ecs::Entity> entities;

            auto findTargets = [&](float add_radius, std::function<void(sp::ecs::Entity, sp::Transform&)> found)
            {
                for (auto [entity, transform, physics, mesh] : sp::ecs::Query<sp::Transform, sp::ecs::optional<sp::Physics>, sp::ecs::optional<MeshRenderComponent>>())
                {
                    // Entities without a physics radius, such as visual
                    // asteroids, are as big as their rendered mesh.
                    auto size = physics
                        ? std::max(physics->getSize().x, physics->getSize().y)
                        : mesh ? mesh->scale : 0.0f;
                    size += add_radius;

                    if (transform.getPosition().x + size < std::min(drag_start_position.x, position.x)) continue;
                    if (transform.getPosition().x - size > std::max(drag_start_position.x, position.x)) continue;
                    if (transform.getPosition().y + size < std::min(drag_start_position.y, position.y)) continue;
                    if (transform.getPosition().y - size > std::max(drag_start_position.y, position.y)) continue;

                    // If mod is Ctrl, select only STBOs as defined by control
                    // type or docking bay.
                    if (ctrl_down
                        && !entity.hasComponent<PlayerControl>()
                        && !entity.hasComponent<AIController>()
                        && !entity.hasComponent<DockingBay>()
                    ) continue;

                    // If mod is Alt, select only entities of the same faction
                    // as the faction selector.
                    if (alt_down
                        && (!entity.hasComponent<Faction>()
                            || (Faction::getInfo(entity).name != faction_selector->getSelectionValue()))
                    ) continue;

                    found(entity, transform);
                }
            };

            // Select entities in the click-drag bounding box.
            if (click_and_drag_state == ClickAndDragState::BoxSelect)
            {
                findTargets(0.0f, [&](auto entity, auto) { entities.push_back(entity); });
                // If mod is Shift, add selection box entities to current selection.
                // Otherwise, select only the entities in the selection box.
                if (shift_down) for (auto e : entities) targets.add(e);
                else targets.set(entities);
            }
            // If no click-drag box, select one object, cycling through stacked
            // objects on repeated clicks. Shift+click adds an unselected object
            // to the selection, or removes the clicked object if it's already
            // selected.
            // Adapted from commit bdcef1f on piglit/clean-base by Anthony Cole
            // (AyCe).
            else
            {
                // Prefer objects under the cursor, then objects within a small
                // screen-space click tolerance, so near misses still join the
                // cycle.
                std::vector<std::pair<sp::ecs::Entity, float>> scored;
                findTargets(0.0f, [&](sp::ecs::Entity entity, sp::Transform& transform)
                    {
                        scored.emplace_back(entity, glm::length2(transform.getPosition() - position));
                    }
                );

                const size_t contained_count = scored.size();
                findTargets(10.0f / main_radar->getScale(), [&](sp::ecs::Entity entity, sp::Transform& transform)
                    {
                        for (size_t n = 0; n < contained_count; n++)
                            if (scored[n].first == entity) return;
                        scored.emplace_back(entity, glm::length2(transform.getPosition() - position));
                    }
                );

                auto by_distance = [](const auto& a, const auto& b) { return a.second < b.second; };
                std::stable_sort(scored.begin(), scored.begin() + contained_count, by_distance);
                std::stable_sort(scored.begin() + contained_count, scored.end(), by_distance);

                std::vector<sp::ecs::Entity> space_objects;
                space_objects.reserve(scored.size());
                for (auto& [entity, _dist2] : scored)
                    space_objects.push_back(entity);

                // Prefer the first unselected object after a selected
                // one to cycle repeated clicks.
                // If everything under the cursor is already selected,
                // found stays empty and the selection is cleared (deselect).
                sp::ecs::Entity first_unselected_object;
                sp::ecs::Entity found_object;
                auto existing_targets = targets.getTargets();

                bool next_object_would_be_ideal = shift_down || existing_targets.empty();

                for (auto s : space_objects)
                {
                    bool already_in_targets = false;
                    for (auto target : existing_targets)
                    {
                        if (target == s)
                        {
                            already_in_targets = true;
                            break;
                        }
                    }
                    if (already_in_targets)
                        next_object_would_be_ideal = true;
                    else
                    {
                        if (!first_unselected_object)
                            first_unselected_object = s;
                        if (next_object_would_be_ideal)
                        {
                            found_object = s;
                            break;
                        }
                    }
                }

                if (!found_object)
                    found_object = first_unselected_object;

                if (shift_down)
                {
                    if (found_object)
                    {
                        targets.add(found_object);
                        entities.push_back(found_object);
                    }
                    else if (!space_objects.empty())
                    {
                        // Shift-click on an already-selected entity removes it.
                        // This happens when everything under the cursor is
                        // already selected, so there's nothing to add.
                        targets.remove(space_objects[0]);
                    }
                }
                else
                {
                    targets.clear();
                    if (found_object)
                    {
                        targets.add(found_object);
                        entities.push_back(found_object);
                    }
                }
            }

            // Set the faction selector to match the first selected entity's faction.
            if (entities.size() > 0)
            {
                for (int n = 0; n < faction_selector->entryCount(); n++)
                {
                    if (faction_selector->getEntryValue(n) == Faction::getInfo(entities[0]).name)
                        faction_selector->setSelectionIndex(n);
                }
            }
        }
        break;
    case ClickAndDragState::CreateWithDrag:
        {
            float min_drag_distance = main_radar->getDistance() / 450.0f * 10.0f;
            std::optional<float> rotation;
            if (glm::length(position - drag_start_position) > min_drag_distance)
                rotation = vec2ToAngle(position - drag_start_position);
            gameGlobalInfo->on_gm_click(drag_start_position, rotation);
        }
        break;
    default:
        break;
    }

    // If nothing matches, we aren't dragging. Reset ClickAndDragState and hide
    // the box.
    click_and_drag_state = ClickAndDragState::None;
    box_selection_overlay->hide();
}

void GameMasterScreen::onMouseWheel(float value, glm::vec2 position)
{
    // Get the world coordinates under the pointer before zooming.
    const glm::vec2 world_position_before_zoom = main_radar->screenToWorld(position);

    // Update zoom level.
    modifyZoomBy(value);

    // Adjust the radar's view position to keep the world coordinates
    // under the pointer consistent.
    main_radar->setViewPosition(main_radar->getViewPosition() + world_position_before_zoom - main_radar->screenToWorld(position));
}

void GameMasterScreen::moveMapTo(glm::vec2 position, glm::vec2 screen_mod)
{
    // Place the world position at the screen center offset by screen_mod.
    const glm::vec2 target_screen_position = main_radar->getRect().center() + screen_mod;
    const glm::vec2 world_offset = position - main_radar->screenToWorld(target_screen_position);
    main_radar->setViewPosition(main_radar->getViewPosition() + world_offset);
}

void GameMasterScreen::modifyZoomBy(float value)
{
    // Calculate the new zoom level.
    const float view_distance = std::clamp(
        main_radar->getDistance() * (1.0f - value * 0.1f),
        MIN_ZOOM_DISTANCE,
        MAX_ZOOM_DISTANCE
    );

    main_radar->setDistance(view_distance);
    zoom_slider->setValue(view_distance);

    if (view_distance <= SHORT_RANGE_DISTANCE) main_radar->shortRange();
    else main_radar->longRange();
}

std::vector<sp::ecs::Entity> GameMasterScreen::getSelection()
{
    return targets.getTargets();
}

void GameMasterScreen::pickMapPosition(std::function<void(glm::vec2)> callback)
{
    pick_position_callback = std::move(callback);
    pick_entity_callback = nullptr;
    map_draw_add_callback = nullptr;
    map_draw_remove_last_callback = nullptr;
    map_draw_exit_callback = nullptr;
    if (tweak_dialog && tweak_dialog->isVisible())
    {
        tweak_dialog->hide();
        pick_hid_tweak_dialog = true;
    }
    gameGlobalInfo->on_gm_click = nullptr;
    gameGlobalInfo->on_gm_preview_trace = std::nullopt;
}

void GameMasterScreen::pickMapEntity(std::function<void(sp::ecs::Entity)> callback)
{
    pick_position_callback = nullptr;
    pick_entity_callback = std::move(callback);
    map_draw_add_callback = nullptr;
    map_draw_remove_last_callback = nullptr;
    map_draw_exit_callback = nullptr;
    if (tweak_dialog && tweak_dialog->isVisible())
    {
        tweak_dialog->hide();
        pick_hid_tweak_dialog = true;
    }
    gameGlobalInfo->on_gm_click = nullptr;
    gameGlobalInfo->on_gm_preview_trace = std::nullopt;
}

void GameMasterScreen::cancelMapPick()
{
    pick_position_callback = nullptr;
    pick_entity_callback = nullptr;
    finishMapPick();
}

void GameMasterScreen::beginMapDraw(std::function<void(glm::vec2)> add_point,
    std::function<void()> remove_last_point,
    std::function<void()> on_exit)
{
    pick_position_callback = nullptr;
    pick_entity_callback = nullptr;
    map_draw_add_callback = std::move(add_point);
    map_draw_remove_last_callback = std::move(remove_last_point);
    map_draw_exit_callback = std::move(on_exit);
    if (tweak_dialog && tweak_dialog->isVisible())
    {
        tweak_dialog->hide();
        pick_hid_tweak_dialog = true;
    }
    gameGlobalInfo->on_gm_click = nullptr;
    gameGlobalInfo->on_gm_preview_trace = std::nullopt;
}

void GameMasterScreen::cancelMapDraw()
{
    map_draw_add_callback = nullptr;
    map_draw_remove_last_callback = nullptr;
    auto on_exit = std::move(map_draw_exit_callback);
    map_draw_exit_callback = nullptr;
    if (on_exit) on_exit();
    finishMapPick();
}

void GameMasterScreen::finishMapPick()
{
    if (pick_hid_tweak_dialog && tweak_dialog)
    {
        tweak_dialog->show();
        tweak_dialog->moveToFront();
    }
    pick_hid_tweak_dialog = false;
}

sp::ecs::Entity GameMasterScreen::findEntityAt(glm::vec2 position)
{
    sp::ecs::Entity found;
    float found_dist2 = std::numeric_limits<float>::max();

    auto find = [&](float add_radius)
    {
        for (auto [entity, transform, physics, mesh] : sp::ecs::Query<sp::Transform, sp::ecs::optional<sp::Physics>, sp::ecs::optional<MeshRenderComponent>>())
        {
            float size = physics
                ? std::max(physics->getSize().x, physics->getSize().y)
                : mesh ? mesh->scale : 0.0f;
            size += add_radius;
            const glm::vec2 diff = transform.getPosition() - position;
            if (std::abs(diff.x) > size || std::abs(diff.y) > size)
                continue;
            const float dist2 = glm::length2(diff);
            if (dist2 < found_dist2)
            {
                found = entity;
                found_dist2 = dist2;
            }
        }
    };

    find(0.0f);
    if (!found) find(10.0f / main_radar->getScale());
    return found;
}

GameMasterChatDialog* GameMasterScreen::getChatDialog(sp::ecs::Entity entity)
{
    // TODO: Clean up old dialogs that are no longer valid.
    for (auto d : chat_dialog_per_ship)
        if (d->player == entity) return d;

    // Init dialog position and size to avoid undefined behavior. These should
    // be overridden, but in some cases aren't.
    auto dialog = new GameMasterChatDialog(chat_layer, main_radar, entity);
    dialog
        ->setPosition(0.0f, 0.0f)
        ->setSize(300.0f, 300.0f);
    chat_dialog_per_ship.push_back(dialog);
    return dialog;
}

string GameMasterScreen::getScriptExport(bool selected_only)
{
    // TODO: EE 2742, fix scripts/api/gm.lua getEntityExportString()
    string output;
    std::vector<sp::ecs::Entity> entities;

    if (selected_only) entities = targets.getTargets();
    else for (auto [entity, transform] : sp::ecs::Query<sp::Transform>())
        entities.push_back(entity);

    for (auto entity : entities)
    {
        string line = gameGlobalInfo->getEntityExportString(entity);
        if (line == "") continue;
        output += line + "\n";
    }

    return output;
}
