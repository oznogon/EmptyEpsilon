#include "components/ai.h"
#include "ai/aiFactory.h"
#include "logging.h"

void AIController::setNewName(const string& value)
{
    if (!value.empty() && !ShipAIFactory::hasAIFactory(value))
    {
        LOG(Warning, "Invalid AI name: ", value, ". Keeping current AI request: ", new_name);
        return;
    }
    new_name = value;
}
