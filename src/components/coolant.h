#pragma once

// The coolant component interacts heavily with the ShipComponents.
// An important aspect is that if this component exists, the ShipComponents will interact with coolant and heat.
class Coolant
{
public:
    // Fixed per-system maximum (10 = 100% for one system). See upstream issue
    // #3017.
    static constexpr float max_per_system = 10.0f;

    float max = 10.0f;
    bool auto_levels = false;
};