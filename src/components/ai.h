#pragma once

#include <memory>
#include <glm/vec2.hpp>
#include <ecs/entity.h>


enum class AIOrder
{
    Idle,            //Don't do anything, don't even attack.
    Roaming,         //Fly around and engage at will, without a clear target
    Retreat,         //Dock on [order_target] that can restore our weapons. Find one if neccessary. Continue roaming after our missiles are restocked, or no target is found.
    StandGround,     //Keep current position, do not fly away, but attack nearby targets.
    DefendLocation,  //Defend against enemies getting close to [order_target_location]
    DefendTarget,    //Defend against enemies getting close to [order_target] (falls back to Roaming if the target is destroyed)
    FlyFormation,    //Fly [order_target_location] offset from [order_target]. Allows for nicely flying in formation.
    FlyTowards,      //Fly towards [order_target_location], attacking enemies that get too close, but disengage and continue when enemy is too far.
    FlyTowardsBlind, //Fly towards [order_target_location], not attacking anything
    Dock,            //Dock with target
    Attack,          //Attack [order_target] very specificly.
};

class ShipAI;
class AIController
{
public:
    AIOrder orders = AIOrder::Idle;
    glm::vec2 order_target_location{};
    sp::ecs::Entity order_target;

    std::unique_ptr<ShipAI> ai;

    // Returns the current AIOrder.
    AIOrder getOrders() const { return orders; }
    // Sets a new AIOrder, overriding current orders.
    void setOrders(AIOrder value) { this->orders = value; }
    // Returns the order target X/Y coordinates, for orders that target a
    // position instead of an entity.
    glm::vec2 getOrderTargetLocation() const { return order_target_location; }
    // Sets the order target X/Y coordinates, for orders that target a position
    // instead of an entity.
    void setOrderTargetLocation(glm::vec2 value) { this->order_target_location = value; }
    // Returns the order target entity, for orders that target an entity instead
    // of a set of coordinates.
    sp::ecs::Entity getOrderTarget() const { return order_target; }
    // Sets the order target entity, for orders that target an entity instead of
    // a set of coordinates.
    void setOrderTarget(sp::ecs::Entity value) { this->order_target = value; }
    // Returns the requested new combat AI name. Should typically be empty since
    // it's reset every tick in AISystem::update.
    const string& getNewName() const { return new_name; }
    // Requests a new combat AI name. Valid names are those registered with
    // ShipAIFactory ("default", "evasion", "fighter", "missilevolley"), or
    // "" to clear a pending request. If passed an invalid name, this keeps the
    // current state and logs the invalid name.
    void setNewName(const string& value);

private:
    string new_name = "default";
};
