docking-bay -- new crew station
utility-beam -- new ship system
multiple-waypoint-routes
gm-timescale
faction-db-button
docking-request-menu
scriptable-hacking-difficulty

generic-scrolling-guicontainer 20260410 -- major changes to scrolling elements
guiscrollcontainer-customshipfunctions 20260410
guiscrollcontainer-guilistbox 20260410
guiscrollcontainer-guiselector-popup 20260410
gm-tweaks-parity-guiscrollcontainer 20260410 -- major changes to GM tweaks
refactor-help-overlay 20260410
fix-strict-compilation 20260410
fix-warnings 20260410
fix-position-attribute 20260410
2761-science-binds 20260410
2762-relay-binds 20260410

2848-2849-2850-refactor-player-transfer 20260411
refactor-comms-overlay 20260411
2703-target-cycle-keybinds 20260411
gm-orders-layout 20260411
gm-screen-short-range 20260411
expand-gm-info 20260411
show-missiles-on-gm 20260411
export-more-entities 202604011
search-fields 20260411
2712-cap-free-overpower 20260411
hotkeys-remapping-with-dialog 20260411 -- major changes to hotkeys
gm-create-tweak-missile 20260411 -- new scripting API
new-sp-line-drawing 20260411 -- major changes to all drawLines
on-scan-callbacks 20260411 -- new scripting API
disable-multimonitor-mouse-capture 20260411
default-wayland 20260411 -- change to SDL2 default behavior
171-banking-on-rotation 20260411
trixie-pxe 20260411
modulated-illumination -- new scripting API
2563-autocoolant-overload 20260411
refactor-guiprogressbar 20260411
reparent-gui-elements 20260411
power-management-layout 20260411

on-link-callback-order 20260412
docking-bay 20260412 -- remerge
utility-beam 20260412 -- remerge
on-scan-callbacks 20260412 -- remerge
refactor-guiprogressbar 20260412 -- remerge
gm-tweaks-parity-guiscrollcontainer 20260412 -- remerge
new-sp-line-drawing 20260412 -- remerge

master 20260417 -- remerge
script-command-todos 20260417
tweak-script_docs 20260417
fix-hover 20260417 -- patch required to handle GuiScrollContainer hover

prometheus-metrics 20260418 -- major networking, HTTP server changes
multiple-waypoint-routes 20260418

docking-bay 20260419

prometheus-metrics-applied 20260421 -- major networking perf changes
gm-timescale 20260421
utility-beam 20260421
docking-bay 20260421
multiple-waypoint-routes 20260421
hotkeys-remapping-with-dialog 20260421
guitooltip 20260421

split-weapons-screen 20260423

docking-request-menu 20260430

master 20260501 -- docking-request-menu merged
force-cpp17 20260501 -- mitigate GCC 16 build issues
extra-crew-screens 20260501

extra-crew-screens 20260502 -- Drone Lua API, Sensors system

extra-crew-screens 20260503
power-management-layout 20260503

help-exit-touchscreen 20260506

extra-crew-screens 20260507 -- radar signatures, TargetAnalysis

extra-crew-screens 20260508 -- fix probe targeting on Relay, add ProbeControl hotkeys

force-cpp17 20260509 -- Fix F44/GCC 16 builds
extra-crew-screens 20260509 -- implement RadarScreen
refactor-guiprogressbar 20260509

docking-bay 20260510 -- supply drop handling

GinjaNinja32/debug-graph 20260511
extra-crew-screens 202060511 -- ProbeScreen mouse rotation, RadarScreen mode selector
oz-fork-gui2_container 20260511 -- hard forking of GuiContainer API

power-management-layout 20260514 -- spurious debug messages
master 20260514 -- 2712-cap-free-overpower merged
split-weapons-screen 20260514 -- remove shield state and controls
extra-crew-screens 20260514 -- refactor FrequencyCurve, SignalQualityIndicator
new-cinematic-camera 20260514 -- major revision to cinematic camera, addition of Camera entity

extra-crew-screens 20260515 -- refactor crew screen backgrounds

extra-crew-screens 20260516 -- rotatable drawStretchedHV, drag checks on GuiSlider
docking-bay 20260516 -- fix DockingBayScreen background if component is missing

extra-crew-screens 20260517 -- RadarScreen autorotation, AnalysisTarget component
split-weapons-screens 20260517 -- label when relevant weapon is missing

2973-db-tube-stocks 20260523 -- addressed before upstream ticket

generic-scrolling-guicontainer 20260526 -- fix mousewheel passthrough when not scrolling

master 20260531 -- script-command-todos, fix-player-mine-avoidance, fix-strict-compilation
refactor-comms-overlay 20260531 -- fix autoscroll behavior on long non-chat comms messages

master 20260604 -- gm-orders-layout, expand-gm-info, dkapell:autoconectOffset

master 20260605 -- gm-screen-short-range, 2848-2849-2850-refactor-player-transfer, export-more-entities

reverse-proxy-registry 20260606 -- proxy_registry_url, proxy_registry_password settings
update-zone-centroid 20260606

master 20260608 -- update-zone-centroid

fix-station-database 20260611

master 20260612 -- fix-station-database, i18n update

generic-scrolling-container 20260613 -- fix scissor conflict affecting DockingBayScreen
docking-bay 20260613 -- fix some issues related to berths; berth reordering after window resize is broken, mitigated on the fork with GuiScrollContainer

nebula-rendering 20260616

nebula-rendering 20260619

collision-damage 20260620
beam-weapon-safety 20260620

collision-damage 20260621 -- change server setting to selector

nebula-rendering 20260622 -- dynamic lighting

sdl3 20260719 -- breaking-change migration to SDL3

GinjaNinja32:multicast-ip 20260720 -- allow setting sACN multicast behavior
GinjaNinja32:get-wall-clock 20260720 -- add getWallTime() Lua function

sdl-fake-gestures 20260722 -- add rudimentary fingerDown/Up gestures

hue-v2 20260725 -- Add Hue V2 device support, with SSL baggage

lua-missile-weapon-data 20260726 -- Lua-defined missile weapon types

more-headless 20260727 -- don't load visual resources on headless server mode

hue-v2 20260729 -- Fix Hue V2 error states, add logging

2901-repair-crew-overload 20260731 -- Prevent stacking of repair crews
ai-fix 20260731 -- Fix instant undocking, excessive collisions among AI ships

turret-anything 20260801 -- Move weapon mounts to first-class component and implement across beam weapon, missile, and utility beam functions

Jadael:add-radar-credits XXXXXXXX -- previously addressed in credits refactoring
dj803:pr/scenario-pre-ecs-calls XXXXXXXX -- previously addressed
dj803:pr/comms-utility-isobjecttype XXXXXXXX -- previously addressed, with incompatible changes
dj803:pr/entity-isfriendly-invalid-target XXXXXXXX -- previously addressed
dj803:pr/2901-crew-stacking XXXXXXXX -- previously addressed in 2901-repair-crew-overload, but with incompatible API changes
dj803:pr/2578-listen-failure XXXXXXXX -- previously addressed, with incompatible changes
dj803:drowa/ee1903-dock-abort XXXXXXXX -- previously addressed, with incompatible API changes
dj803:pr/2672-faction-order XXXXXXXX -- previously addressed, with incompatible changes

Xansta:Iris 20261112 -- added Iris Siege scenario
Xansta:Pirate 20261112 -- added Defenders or Pirates scenario
Xansta:Rescue 20261112 -- added Rescue scenario
xansta-2x-typos 20261112 -- also renumbered, StyLua reformatted, updated to fork's ShipTemplate changes

dj803:drowa/ee2702-multimonitor-clamp 20261115 -- refactored and applied to SDL3 changes
Xansta:planet 20261115 -- docstring-only change

dj803:drowa/ee1903-dock-abort 20261116 -- modified API aligned to upstream
dj803:drowa/ee-waypoint-comms 20261116 -- applied to modified comms scripts
dj803:drowa/scen-57 20261116 -- only closestPlayer nil check applied
dj803:drowa/scen-scope-keys 20261116 -- some typo fixes already addressed, others applied to renumbered, reformatted, refactored scenarios
dj803:drowa/scen-undefined-names 20261116 -- applied to reformatted and modified scenario scripts
dj803:drowa/scen-54 20261116 -- applied selectively, with many additional changes

dj803:post/ee2932 XXXXXXXX -- previously addressed in radar rendering refactor
dj803:post/ee2646 XXXXXXXX -- previously addressed in scrolling-guicontainer PRs, with incompatible API changes
dj803:post/ee2497 XXXXXXXX -- previously addressed in GuiSelector refactors

1695-shield-gminfo-tr 20261119 -- also adapt to limited GM screen

dj803:fix/2294-race-text 20261120 -- adapt to reformatted and refactored Fermi 500, with different strings
dj803:pr/carrier-fighters-hangar 20261120 -- add additional Transform guards for player fighters
dj803:fix/1975-tube-status 20261120 -- adapt to fork's mount-based weapons, now just a wrapper of mount.state

aBlueShadow:aBlueShadow-patch-9 XXXXXXXX -- previously addressed in GM tweaks refactor

GinjaNinja32:selection-improvements 20261122 -- abc2706 and 97778cc only; adapt to refactored GM screen's cycling behavior and new limited GM screen
aBlueShadow:patch-12 20261122 -- address differently by pulling missileWeaponData from missile/mine Lua definitions

dkapell:hvli_delay 20261123 -- overloaded LifeTimeSystem from upstream split from this branch
dkapell:lifetimeOnExpire 20261123 -- adapt to fork API

patch-2 20261125 -- addToShipLog color param issue, adapted to reformatted scenario scripts
patch-3 20261125 -- addToShipLog color param issue, adapted to reformatted scenario scripts
patch-4 20261125 -- addToShipLog color param issue, adapted to reformatted scenario scripts

kzsh:issues/2948 XXXXXXXX -- previously addressed by scroll container
kzsh:issues/2950 XXXXXXXX -- previously addressed in OLD.lua ShipTemplate refactoring

patch-2 20261127 -- fix varname typo in string formatting
gm-3d-view 20261127 -- add dummy 3D view to GM screen

cosmetic-shaders 20261128 -- add optional cosmetic full-screen shaders
engine-trail, engine-trail-old, engine-trail-billboard 20261128 -- replaced with cone/shader emitter option

skybox-decal 20261129 -- add mesh and skybox decal support; BC April 2026 parity
oz-fork-gpu, sdl_gpu, sdl3_gpu 20261129 -- migrate from OpenGL in SP's renderer to Vulkan/Metal in SDL3's GPU renderer; OpenGL branch moved to oz-fork-opengl
kzsh:mipmap-updates 20261129 -- integrated in the oz-fork-gpu merges

GinjaNinja32:on-missile-launch 20261203 -- adapt by adding an on_mount_fire callback, extend with Lua API callback interfaces for mount, beam, and missile states

2969-gm-info-orders 20261205 -- adapted to GM screen refactoring
2968-db-tube-stocks 20261205 -- already adopted
2967-i18n-db-units 20261205
muerteFR:add-missing-translation-tags-in-cpp-files 20261205 -- adapted to options menu refactoring
muerteFR:Add-missing-translation-tag-in-serverCreationScreen.cpp 20261205 -- adapted to crew screen and ship selection refactoring
2982-case-insensitive-control-codes 20261205 -- adapted to tweak refactoring, no forced uppercasing in ServerSetupScreen and ShipSelectionScreen
2977-target-wps-on-probe-view 20261205 -- adapted to refactored crew screens
2975-gm-creation-text-size 20261205
2976-operations-wp-modal 20261205

dj803:pr/49-allies-colon-calls 20261206 -- addressed in scenario refactoring

gm-tweak-scroll XXXXXXXX -- GuiScrollContainer instead
gm-tweaks-rewrite 20261207 -- tweaks, controls that weren't already added adapted to refactored panel
3030-tagged-gm-tweaks XXXXXXXX -- upstreaming of gm-tweaks-rewrite, component groups
3029-filtered-gm-tweaks XXXXXXXX -- upstreaming of gm-tweaks-rewrite, component groups
2997-themable-hacking-minigames 20261207 -- adapted to refactored minigame, themeing
fix-missile-planet-collisions 20261207 -- addressed through Lua instead

set-size 20261208
2978-hide-guiselector-popup 20261208 -- adapted to isEffectivelyVisible
2978-sync-guiselection-button 20261208
rotation-tweak XXXXXXXX -- previously implemented
dkapell:collisionfix XXXXXXXX -- covered by pathfinding refactor
fix-init-order-warnings XXXXXXXX -- unnecessary
2978-missing-cinematic-tot-hotkey XXXXXXXX -- previously implemented in cinematic view refactor
2978-hide-guiselector-popup XXXXXXXX -- previously fixed
2962-wormhole-right-click XXXXXXXX -- previously fixed in tweak refactor and Teleporter component

3001-validate-turret-direction 20261209 -- adapt to Mounts
aBlueShadow:patch-11 XXXXXXXX -- implemented differently in GM tweaks refactor
fix-aicontroller-type XXXXXXXX -- fixed during tweaks refactor
chained-shiptemplates XXXXXXXX -- fixed during shiptemplates refactor

patch-french 20261215 -- adapt upstream 3040, 2956
3037-target-move-conflict 20261215 -- adapt to refactored crew screens, hotkeys
3039-split-main-screen-controls 20261215 -- adapt to refactored crew screens, hotkeys
3023-always-show-jump-sec-on-eng 20261215 -- adapt to refactored crew screens

3015-update-guislidertweak XXXXXXXX -- upstreamed
3025-close-ineligible-hacking XXXXXXXX -- upstreamed, fork updated to match
3051a1-self-destruct-tweak XXXXXXXX -- upstreamed from this fork's tweaks refactor
3053-18-placeholder-if-no-trace XXXXXXXX -- upstreamed, fork uniquely has zoom-scaled transparency
3051a2-small-crew-self-destruct XXXXXXXX -- upstreamed, but with different priorities upstream
3051-close-tweak-panel-on-entity-destruction XXXXXXXX -- upstreamed from this fork's tweaks refactor

3026-escape-directoryresourceprovider 20261218

3001a-beam-arc-preview 20261221 -- adapted to drawArc changes
set-guibutton-icon-color 20261221 -- adapted to GuiListbox, theming refactors
refactor-gmmessage 20261221
actually-empty-scenario 20261221 -- rename scenario file to fork naming conventions
actually-empty-scenario 20261221
gm-tweak-title-bar 20261221
3020-3027-refactor-warp 20261221 -- adapt to refactored tweak, warp component
fork-expand-hardware-integration 20261221 -- supplants system-status-blinkenlights
3052-default-vector-selection XXXXXXXX -- already addressed in tweaks refactor
3033-hotkey-label XXXXXXXX -- already addressed in hotkey menu refactor
3021-warp-jammer-tweak XXXXXXXX -- already addressed in tweaks refactor

fix-aicontroller-type 20261222 -- mostly already addressed, adapt to refactored tweaks

3053-planet-generation 20261223
reverse-z-32-bit-depth-buffer 20261223 -- guess what, the branch name is what you _can't_ do on macOS/Metal. increase near plane distance instead

oz-fork-volumetric-nebula 20261225 -- cloud distribution only, raymarching crashes WebGPU

oz-fork-singularityrenderer 20261227 -- major changes to rendering, incl. offscreen texture post-processing
dj803:drowa/scen-57 20261227 -- patrol_fleet cap only

oz-fork-singularityrenderer 20261228 -- WebGPU fixes
gui-textfit 20261228 -- adapted from fork version to upstream PR

oz-fork-emscripten 20261231 -- implemented by SDL3 3.5.2
