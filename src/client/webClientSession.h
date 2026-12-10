#pragma once

#include "Updatable.h"
#include "stringImproved.h"
#include "timer.h"
#include "crewPosition.h"

class ClientStatusScreen;
class GuiCanvas;

// Browser GUI client session. It mirrors AutoConnectScreen's role for the
// WebSocket client: it stays alive across disconnects, shows the reconnect
// status screen, then recreates the appropriate screen once the connection and
// crew position are ready. Screens themselves follow the native create/destroy
// flow; this class only adopts the currently visible top-level screen so it can
// tear it down on disconnect and track whether a lost ship should trigger a
// reconnect.
class WebClientSession : public Updatable
{
public:
    WebClientSession(string host, int port, string crew_position, string ship_filter, bool manage_ui = false);
    virtual ~WebClientSession();

    virtual void update(float delta) override;

    bool isConnected() const;
    const string& getLastError() const { return last_error; }

    static WebClientSession* getActive();

    // Native menu navigation is routed here for the browser client. Returning
    // to ship selection recreates it through this session; returning to the
    // "main menu" shows the reconnect/status owner instead of a menu.
    void showShipSelection();
    void returnToMainMenu();

    // Adopt the newly created top-level screen. The previous screen is
    // destroyed, matching the native create-new/destroy-old flow.
    // requires_ship enables the ship-loss reconnect check for crew screens.
    void manageScreen(GuiCanvas* screen, bool requires_ship);

private:
    static WebClientSession* active;
    string host;
    int port;
    string preferred_position;
    string preferred_ship;
    bool claimed_ship = false;
    bool selected_position = false;
    bool announced_connected = false;
    bool ship_wait_started = false;
    bool password_attempted = false;
    bool failed = false;
    bool reconnecting = false;
    bool manage_ui = false;
    bool locked_to_crew = false;
    bool gui_ready_logged = false;
    bool screen_created = false;
    bool active_requires_ship = false;
    CrewPosition selected_crew_position = CrewPosition::helmsOfficer;
    P<GuiCanvas> active_screen;
    P<ClientStatusScreen> status_screen;
    string status_message;
    bool bridge_dump_started = false;
    sp::SystemTimer bridge_dump_timer;
    string last_error;
    string server_url;
    int reconnect_attempts = 0;
    sp::SystemStopwatch connect_timer;
    sp::SystemTimer reconnect_timer;
    sp::SystemTimer ship_wait_timer;

    bool shouldLockToCrew() const;
    void startConnection();
    void resetSession();
    void destroyActiveScreen();
    void spawnCrewScreenIfReady();
    void showStatus(const string& message);
    void hideStatus();
};
