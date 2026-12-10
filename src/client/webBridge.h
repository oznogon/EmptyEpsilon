#pragma once

#include <string>

// Plan A bridge: a small, stable JSON surface for the browser HUD.
//
// The functions are exported from wasm builds and can also be called directly
// by native tests. They only read replicated client state; they never touch
// server code.

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define EE_BRIDGE_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define EE_BRIDGE_EXPORT
#endif

extern "C" {
// Returns a NUL-terminated JSON state object. The returned pointer is owned by
// the bridge and valid until the next call.
EE_BRIDGE_EXPORT const char* ee_bridge_get_state();

// Returns the science-database entries as a JSON array. Kept separate from the
// per-frame state because descriptions can be large.
EE_BRIDGE_EXPORT const char* ee_bridge_get_database();

// Accepts a JSON command envelope and returns a NUL-terminated JSON response.
EE_BRIDGE_EXPORT const char* ee_bridge_send_command(const char* json);

// Compatibility aliases used by early prototypes.
EE_BRIDGE_EXPORT const char* ee_get_state_json();
EE_BRIDGE_EXPORT const char* ee_send_command(const char* json);
}
