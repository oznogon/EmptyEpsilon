#pragma once

#include "Updatable.h"
#include "stringImproved.h"
#include "timer.h"
#include "crewPosition.h"

class ClientStatusScreen;
class GuiCanvas;

// Minimal client-only session. It owns the connection to a remote server and
// performs the few UI-independent steps normally handled by AutoConnectScreen:
// wait for authentication, bind my_player_info, claim a ship, and select a crew
// position. It never constructs a server.
class ClientSession : public Updatable
{
public:
    ClientSession(string host, int port, string crew_position, string ship_filter, bool spawn_gui = false);
    virtual ~ClientSession();

    virtual void update(float delta) override;

    bool isConnected() const;
    const string& getLastError() const { return last_error; }

private:
    string host;
    int port;
    string preferred_position;
    string preferred_ship;
    bool claimed_ship = false;
    bool selected_position = false;
    bool announced_connected = false;
    bool failed = false;
    bool reconnecting = false;
    bool spawn_gui = false;
    bool gui_ready_logged = false;
    CrewPosition selected_crew_position = CrewPosition::helmsOfficer;
    P<GuiCanvas> gui_screen;
    P<ClientStatusScreen> status_screen;
    string status_message;
    bool bridge_dump_started = false;
    sp::SystemTimer bridge_dump_timer;
    string last_error;
    string server_url;
    int reconnect_attempts = 0;
    sp::SystemStopwatch connect_timer;
    sp::SystemTimer reconnect_timer;

    void startConnection();
    void resetSession();
    void ensureGuiScreen();
    void destroyGuiScreen();
    void showStatus(const string& message);
    void hideStatus();
};
