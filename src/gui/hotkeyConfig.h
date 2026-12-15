#pragma once

#include <tuple>
#include <array>
#include <SDL3/SDL.h>
#include <io/keybinding.h>
#include "stringImproved.h"
#include "components/shipsystem.h"


class Keys
{
public:
    Keys();
    void init();

    // General game-wide binds
    sp::io::Keybinding pause;
    sp::io::Keybinding help;
    sp::io::Keybinding escape;
    sp::io::Keybinding zoom_in;
    sp::io::Keybinding zoom_out;
    sp::io::Keybinding voice_all;
    sp::io::Keybinding voice_ship;
    sp::io::Keybinding debug_modifier;
    sp::io::Keybinding debug_show;
    sp::io::Keybinding debug_show_timing;
    sp::io::Keybinding debug_minimize;
#ifdef DEBUG
    sp::io::Keybinding debug_show_colliders;
    sp::io::Keybinding debug_show_gui;
    sp::io::Keybinding debug_show_atlas;
#endif
    // Rebinding binds
    sp::io::Keybinding cancel_rebind;
    sp::io::Keybinding next_rebind_category;
    sp::io::Keybinding prev_rebind_category;

    std::array<sp::io::Keybinding, 15> trigger_custom_button;

    // Crew screen binds
    sp::io::Keybinding next_station;
    sp::io::Keybinding prev_station;
    sp::io::Keybinding station_helms;
    sp::io::Keybinding station_weapons;
    sp::io::Keybinding station_engineering;
    sp::io::Keybinding station_science;
    sp::io::Keybinding station_relay;

    // Split main screen binds
    sp::io::Keybinding splitview_forward;
    sp::io::Keybinding splitview_left;
    sp::io::Keybinding splitview_right;
    sp::io::Keybinding splitview_back;
    sp::io::Keybinding splitview_target;

    // Main screen binds
    sp::io::Keybinding mainscreen_forward;
    sp::io::Keybinding mainscreen_left;
    sp::io::Keybinding mainscreen_right;
    sp::io::Keybinding mainscreen_back;
    sp::io::Keybinding mainscreen_target;
    sp::io::Keybinding mainscreen_tactical_radar;
    sp::io::Keybinding mainscreen_long_range_radar;
    sp::io::Keybinding mainscreen_strategic_map;
    sp::io::Keybinding mainscreen_first_person;

    // Helms screen binds
    sp::io::Keybinding helms_turn_left;
    sp::io::Keybinding helms_turn_right;
    sp::io::Keybinding helms_increase_impulse;
    sp::io::Keybinding helms_increase_impulse_1;
    sp::io::Keybinding helms_increase_impulse_10;
    sp::io::Keybinding helms_decrease_impulse;
    sp::io::Keybinding helms_decrease_impulse_1;
    sp::io::Keybinding helms_decrease_impulse_10;
    sp::io::Keybinding helms_set_impulse;
    sp::io::Keybinding helms_zero_impulse;
    sp::io::Keybinding helms_max_impulse;
    sp::io::Keybinding helms_min_impulse;
    sp::io::Keybinding helms_dock_action;
    sp::io::Keybinding helms_dock_request;
    sp::io::Keybinding helms_dock_abort;
    sp::io::Keybinding helms_undock;
    sp::io::Keybinding helms_increase_jump_distance;
    sp::io::Keybinding helms_increase_jump_100;
    sp::io::Keybinding helms_increase_jump_1k;
    sp::io::Keybinding helms_decrease_jump_distance;
    sp::io::Keybinding helms_decrease_jump_100;
    sp::io::Keybinding helms_decrease_jump_1k;
    sp::io::Keybinding helms_set_jump;
    sp::io::Keybinding helms_max_jump;
    sp::io::Keybinding helms_min_jump;
    sp::io::Keybinding helms_execute_jump;
    sp::io::Keybinding helms_abort_jump;
    sp::io::Keybinding helms_warp0;
    sp::io::Keybinding helms_warp1;
    sp::io::Keybinding helms_warp2;
    sp::io::Keybinding helms_warp3;
    sp::io::Keybinding helms_warp4;
    sp::io::Keybinding helms_warp_max;
    sp::io::Keybinding helms_increase_warp;
    sp::io::Keybinding helms_decrease_warp;
    sp::io::Keybinding helms_set_warp;
    sp::io::Keybinding helms_combat_left;
    sp::io::Keybinding helms_combat_right;
    sp::io::Keybinding helms_combat_boost;

    // Weapons screen binds
    sp::io::Keybinding weapons_select_homing;
    sp::io::Keybinding weapons_select_nuke;
    sp::io::Keybinding weapons_select_mine;
    sp::io::Keybinding weapons_select_emp;
    sp::io::Keybinding weapons_select_hvli;
    std::array<sp::io::Keybinding, 16> weapons_load_tube;
    std::array<sp::io::Keybinding, 16> weapons_unload_tube;
    std::array<sp::io::Keybinding, 16> weapons_fire_tube;
    sp::io::Keybinding weapons_enemy_next_target;
    sp::io::Keybinding weapons_enemy_prev_target;
    sp::io::Keybinding weapons_next_target;
    sp::io::Keybinding weapons_prev_target;
    sp::io::Keybinding weapons_clear_target;
    sp::io::Keybinding weapons_toggle_shields;
    sp::io::Keybinding weapons_enable_shields;
    sp::io::Keybinding weapons_disable_shields;
    sp::io::Keybinding weapons_shield_calibration_increase;
    sp::io::Keybinding weapons_shield_calibration_decrease;
    sp::io::Keybinding weapons_shield_calibration_start;
    sp::io::Keybinding weapons_beam_subsystem_target_next;
    sp::io::Keybinding weapons_beam_subsystem_target_previous;
    sp::io::Keybinding weapons_beam_frequency_increase;
    sp::io::Keybinding weapons_beam_frequency_decrease;
    sp::io::Keybinding weapons_toggle_aim_lock;
    sp::io::Keybinding weapons_enable_aim_lock;
    sp::io::Keybinding weapons_disable_aim_lock;
    sp::io::Keybinding weapons_aim_left;
    sp::io::Keybinding weapons_aim_right;

    // Science screen binds
    sp::io::Keybinding science_scan_object;
    sp::io::Keybinding science_scan_abort;
    sp::io::Keybinding science_scan_toggle;
    sp::io::Keybinding science_select_next_scannable;
    sp::io::Keybinding science_select_prev_scannable;
    sp::io::Keybinding science_next_target;
    sp::io::Keybinding science_prev_target;
    sp::io::Keybinding science_enemy_next_target;
    sp::io::Keybinding science_enemy_prev_target;
    std::array<sp::io::Keybinding, 4> science_scan_param_increase;
    std::array<sp::io::Keybinding, 4> science_scan_param_decrease;
    std::array<sp::io::Keybinding, 4> science_scan_param_set;
    sp::io::Keybinding science_open_radar;
    sp::io::Keybinding science_open_database;
    sp::io::Keybinding science_open_database_target;
    sp::io::Keybinding science_sidebar_prev;
    sp::io::Keybinding science_sidebar_next;
    sp::io::Keybinding science_sidebar_pager_prev;
    sp::io::Keybinding science_sidebar_pager_next;

    // Engineering screen binds
    sp::io::Keybinding engineering_select_system[ShipSystem::COUNT];
    sp::io::Keybinding engineering_select_system_next;
    sp::io::Keybinding engineering_select_system_prev;
    sp::io::Keybinding engineering_set_power_000;
    sp::io::Keybinding engineering_set_power_030;
    sp::io::Keybinding engineering_set_power_050;
    sp::io::Keybinding engineering_set_power_100;
    sp::io::Keybinding engineering_set_power_150;
    sp::io::Keybinding engineering_set_power_200;
    sp::io::Keybinding engineering_set_power_250;
    sp::io::Keybinding engineering_set_power_300;
    sp::io::Keybinding engineering_increase_power;
    sp::io::Keybinding engineering_decrease_power;
    sp::io::Keybinding engineering_set_power;
    sp::io::Keybinding engineering_increase_coolant;
    sp::io::Keybinding engineering_decrease_coolant;
    sp::io::Keybinding engineering_set_coolant;
    sp::io::Keybinding engineering_next_repair_crew;
    sp::io::Keybinding engineering_repair_crew_up;
    sp::io::Keybinding engineering_repair_crew_down;
    sp::io::Keybinding engineering_repair_crew_left;
    sp::io::Keybinding engineering_repair_crew_right;
    sp::io::Keybinding engineering_self_destruct_start;
    sp::io::Keybinding engineering_self_destruct_confirm;
    sp::io::Keybinding engineering_self_destruct_cancel;

    sp::io::Keybinding engineering_set_power_for_system[ShipSystem::COUNT];
    sp::io::Keybinding engineering_set_coolant_for_system[ShipSystem::COUNT];

    // Relay screen binds
    sp::io::Keybinding relay_alert_level_none;
    sp::io::Keybinding relay_alert_level_yellow;
    sp::io::Keybinding relay_alert_level_red;
    sp::io::Keybinding relay_open_comms;
    sp::io::Keybinding relay_start_hacking;
    sp::io::Keybinding relay_link_to_science;
    sp::io::Keybinding relay_toggle_waypoint;
    sp::io::Keybinding relay_delete_waypoint;
    sp::io::Keybinding relay_launch_probe;
    sp::io::Keybinding relay_center_on_ship;
    sp::io::Keybinding relay_toggle_ships_log;
    sp::io::Keybinding relay_next_target;
    sp::io::Keybinding relay_prev_target;
    sp::io::Keybinding relay_enemy_next_target;
    sp::io::Keybinding relay_enemy_prev_target;
    sp::io::Keybinding relay_next_hackable;
    sp::io::Keybinding relay_prev_hackable;
    sp::io::Keybinding relay_next_probe;
    sp::io::Keybinding relay_prev_probe;

    // Utility beam
    sp::io::Keybinding utilitybeam_toggle_active;
    sp::io::Keybinding utilitybeam_bearing_right;
    sp::io::Keybinding utilitybeam_bearing_left;
    sp::io::Keybinding utilitybeam_arc_increase;
    sp::io::Keybinding utilitybeam_arc_decrease;
    sp::io::Keybinding utilitybeam_range_increase;
    sp::io::Keybinding utilitybeam_range_decrease;
    sp::io::Keybinding utilitybeam_mode_next;
    sp::io::Keybinding utilitybeam_mode_prev;

    // Radar screen binds
    sp::io::Keybinding radar_long_range;
    sp::io::Keybinding radar_short_range;
    sp::io::Keybinding radar_strategic;
    sp::io::Keybinding radar_linked_probe;

    // Damage control screen binds
    sp::io::Keybinding damcon_toggle_detail_lines;

    // Cinematic view binds
    struct CinematicKeys {
        CinematicKeys();
        void init();
        sp::io::Keybinding toggle_ui;
        sp::io::Keybinding toggle_callsigns;
        sp::io::Keybinding toggle_manual_controls;
        sp::io::Keybinding lock_camera;
        sp::io::Keybinding cycle_camera;
        sp::io::Keybinding cycle_camera_mode;
        sp::io::Keybinding previous_player_ship;
        sp::io::Keybinding next_player_ship;
        sp::io::Keybinding previous_camera_mode;
        sp::io::Keybinding next_camera_mode;
        sp::io::Keybinding toggle_auto_zoom;
        sp::io::Keybinding toggle_target_lock;
        sp::io::Keybinding camera_option;
        sp::io::Keybinding move_forward;
        sp::io::Keybinding move_backward;
        sp::io::Keybinding strafe_left;
        sp::io::Keybinding strafe_right;
        sp::io::Keybinding move_up;
        sp::io::Keybinding move_down;
        sp::io::Keybinding rotate_left;
        sp::io::Keybinding rotate_right;
        sp::io::Keybinding tilt_down;
        sp::io::Keybinding tilt_up;
        sp::io::Keybinding move_faster;
        sp::io::Keybinding move_slower;
    } cinematic;

    // Top-down view binds
    struct TopDownKeys {
        TopDownKeys();
        void init();
        sp::io::Keybinding toggle_ui;
        sp::io::Keybinding toggle_callsigns;
        sp::io::Keybinding lock_camera;
        sp::io::Keybinding previous_player_ship;
        sp::io::Keybinding next_player_ship;
        sp::io::Keybinding pan_up;
        sp::io::Keybinding pan_down;
        sp::io::Keybinding pan_left;
        sp::io::Keybinding pan_right;
    } topdown;

    // GM screen binds
    sp::io::Keybinding gm_delete;
    sp::io::Keybinding gm_clipboardcopy;
    sp::io::Keybinding gm_show_callsigns;
    sp::io::Keybinding gm_show_waypoints;
    sp::io::Keybinding gm_show_health_bars;
    sp::io::Keybinding gm_show_shields;
    sp::io::Keybinding gm_show_beam_arcs;
    sp::io::Keybinding gm_show_ai_targets;
    sp::io::Keybinding gm_toggle_3d;

    // Spectator screen binds
    sp::io::Keybinding spectator_show_callsigns;

    // Probe control screen binds
    sp::io::Keybinding probe_turn_left;
    sp::io::Keybinding probe_turn_right;

    // Briefing screen binds
    sp::io::Keybinding briefing_next_page;
    sp::io::Keybinding briefing_prev_page;
    sp::io::Keybinding briefing_play;
    sp::io::Keybinding briefing_toggle_caption;
};
extern Keys keys;
