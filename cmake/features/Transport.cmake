# Transport build contract.
#
# Owned by the Transport lane. WebSocket support is compiled into both native
# and web clients; the native server gains an optional WebSocket listener.

set(WITH_WEBSOCKET ON CACHE BOOL "Build WebSocket multiplayer transport")
