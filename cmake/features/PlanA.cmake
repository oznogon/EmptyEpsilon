# Plan A (no-GPU DOM client) build contract.
#
# Owned by the Client A lanes. The native test bridge and wasm exports are
# produced only when this option is enabled.

option(EE_BUILD_PLAN_A "Build the no-GPU Plan A client (DOM bridge)" OFF)
