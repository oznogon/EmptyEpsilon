#pragma once

#include "engine.h"
#include "ecs/entity.h"

class ShipAI;
class ShipAIFactory;

typedef std::unique_ptr<ShipAI> (*shipAIFactoryFunc_t)(sp::ecs::Entity owner);

class ShipAIFactory
{
    static ShipAIFactory* shipAIFactoryList;
public:
    string name;
    shipAIFactoryFunc_t func;

    ShipAIFactory* next;

    ShipAIFactory(string name, shipAIFactoryFunc_t func);

    // Returns an AIFactory by name. Logs and returns null if the name doesn't
    // match a valid AIFactory.
    static shipAIFactoryFunc_t getAIFactory(string name);
    // Returns true if the name matches a valid AIFactory.
    static bool hasAIFactory(const string& name);
};
#define REGISTER_SHIP_AI(c, n) \
    static std::unique_ptr<ShipAI> c ## _factory_function (sp::ecs::Entity owner) { return  std::make_unique<c>(owner); } \
    ShipAIFactory c ## _factory(n, c ## _factory_function )
