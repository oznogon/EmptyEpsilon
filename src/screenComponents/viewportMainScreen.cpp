#include "viewportMainScreen.h"
#include "gameGlobalInfo.h"
#include "playerInfo.h"
#include "preferenceManager.h"
#include "components/collision.h"
#include "components/target.h"
#include "components/beamWeaponTarget.h"
#include "components/missileWeaponTarget.h"
#include "main.h"

GuiViewportMainScreen::GuiViewportMainScreen(GuiContainer* owner, string id, SyncState sync_state)
: GuiViewport3D(owner, id), sync_state(sync_state)
{
    uint8_t flags = PreferencesManager::get("main_screen_flags", "7").toInt();

    if (flags & flag_callsigns) showCallsigns();
    if (flags & flag_headings) showHeadings();
    if (flags & flag_spacedust) showSpacedust();

    first_person = PreferencesManager::get("first_person") == "1";
}

void GuiViewportMainScreen::setCameraFacing(CameraFacing facing)
{
    if (sync_state == SyncState::NotSynchronized)
        camera_facing = facing;
}

void GuiViewportMainScreen::onDraw(sp::RenderTarget& renderer)
{
    float delta = engine->getElapsedTime() - previous_draw;
    previous_draw = engine->getElapsedTime();

    if (override_entity)
    {
        if (auto transform = override_entity.getComponent<sp::Transform>())
        {
            float radius = 300.0f;
            if (auto physics = override_entity.getComponent<sp::Physics>())
                radius = physics->getSize().x;
            float target_camera_yaw = transform->getRotation();
            auto cameraPosition2D = transform->getPosition() + vec2FromAngle(target_camera_yaw) * radius;
            camera_position = glm::vec3(cameraPosition2D.x, cameraPosition2D.y, radius * 0.1f);
            camera_yaw = target_camera_yaw;
            camera_pitch = 0.0f;
        }
    }
    else if (my_spaceship)
    {
        auto transform = my_spaceship.getComponent<sp::Transform>();
        if (!transform) return;

        auto pc = my_spaceship.getComponent<PlayerControl>();
        if (pc && sync_state == SyncState::Synchronized) first_person = pc->main_screen_first_person;

        // Check if our selected ship has a weapons target.
        sp::ecs::Entity target_entity;
        if (auto mt = my_spaceship.getComponent<MissileWeaponTarget>())
            target_entity = mt->entity;
        if (!target_entity)
        {
            if (auto bt = my_spaceship.getComponent<BeamWeaponTarget>())
                target_entity = bt->entity;
        }
        if (!target_entity)
        {
            if (auto t = my_spaceship.getComponent<Target>())
                target_entity = t->entity;
        }

        float target_camera_yaw = transform->getRotation();

        if (sync_state == SyncState::Synchronized)
        {
            switch (pc ? pc->main_screen_setting : MainScreenSetting::Front)
            {
            case MainScreenSetting::Front:  camera_facing = CameraFacing::Front; break;
            case MainScreenSetting::Back:   camera_facing = CameraFacing::Back; break;
            case MainScreenSetting::Left:   camera_facing = CameraFacing::Left; break;
            case MainScreenSetting::Right:  camera_facing = CameraFacing::Right; break;
            case MainScreenSetting::Target: camera_facing = CameraFacing::Target; break;
            default: break;
            }
        }

        switch (camera_facing)
        {
        case CameraFacing::Back:  target_camera_yaw += 180.0f; break;
        case CameraFacing::Left:  target_camera_yaw -= 90.0f; break;
        case CameraFacing::Right: target_camera_yaw += 90.0f; break;
        case CameraFacing::Target:
            if (target_entity || linger_timer > 0.0f)
            {
                if (auto tt = target_entity.getComponent<sp::Transform>())
                {
                    linger_timer = linger_period;
                    tot_coordinates = tt->getPosition();
                }
                else linger_timer -= delta;

                target_camera_yaw = vec2ToAngle(transform->getPosition() - tot_coordinates) + 180.0f;
            }
            // Reset ToT coordinates
            else tot_coordinates = {0.0f, 0.0f};
            break;
        default: break;
        }
        camera_pitch = 30.0f;

        float camera_ship_distance = 420.0f;
        float camera_ship_height = 420.0f;

        if (first_person)
        {
            float radius = 300.0f;
            auto physics = my_spaceship.getComponent<sp::Physics>();
            if (physics) radius = physics->getSize().y;
            camera_ship_distance = -radius;
            camera_ship_height = physics ? physics->getSmallestDimension() * 0.1f : radius * 0.1f;
            camera_pitch = 0.0f;
        }

        auto cameraPosition2D = transform->getPosition() + vec2FromAngle(target_camera_yaw) * -camera_ship_distance;
        glm::vec3 targetCameraPosition(cameraPosition2D.x, cameraPosition2D.y, camera_ship_height);
        constexpr float camera_snap_distance = 2000.0f;
        const bool target_jumped = has_last_camera_target
            && glm::length2(last_camera_target - targetCameraPosition)
                > camera_snap_distance * camera_snap_distance;
        const bool first_frame_jump = !has_last_camera_target
            && glm::length2(camera_position - targetCameraPosition)
                > camera_snap_distance * camera_snap_distance;
        last_camera_target = targetCameraPosition;
        has_last_camera_target = true;

        if (first_person)
        {
            camera_position = targetCameraPosition;
            camera_yaw = target_camera_yaw;
        }
        else if (target_jumped || first_frame_jump)
        {
            // Snap only when the camera target itself jumps (teleport,
            // scripted ship move, or initial placement), not when ordinary
            // movement or camera-lag smoothing changes the distance.
            camera_position = targetCameraPosition;
            camera_yaw = target_camera_yaw;
        }
        else
        {
            camera_position = camera_position * 0.9f + targetCameraPosition * 0.1f;
            camera_yaw += angleDifference(camera_yaw, target_camera_yaw) * 0.1f;
        }
    }

    GuiViewport3D::onDraw(renderer);
}
