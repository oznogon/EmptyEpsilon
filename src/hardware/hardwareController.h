#pragma once

#include "engine.h"
#include "hardwareOutputDevice.h"
#include "timer.h"
#include "Updatable.h"

class HardwareOutputDevice;
class HardwareMappingEffect;

class HardwareMappingState
{
public:
    enum EOperator
    {
        Less,
        Greater,
        Equal,
        NotEqual
    };

    string variable;
    EOperator compare_operator;
    float compare_value;
    int channel_nr;

    HardwareMappingEffect* effect;
};

class HardwareMappingEvent
{
public:
    enum EOperator
    {
        Change,
        Increase,
        Decrease
    };

    string trigger_variable;
    float runtime;
    sp::Timer timer;

    EOperator compare_operator;
    bool previous_valid;
    float previous_value;
    int channel_nr;

    HardwareMappingEffect* effect;
};

class HardwareController : public Updatable
{
private:
    std::vector<HardwareOutputDevice*> devices;
    std::unordered_map<string, std::vector<int> > channel_mapping;
    std::vector<HardwareMappingState> states;
    std::vector<HardwareMappingEvent> events;
    std::vector<float> channels;
    std::vector<string> target_order;
    bool output_devices_enabled = true;
    bool shutting_down = false;
public:
    HardwareController() = default;
    ~HardwareController();

    void loadConfiguration(string filename, bool enable_output_devices = true);
    void shutdown();

    virtual void update(float delta) override;

    bool getVariableValue(string variable_name, float& value);

    const std::vector<string>& getTargetOrder() const { return target_order; }
    const std::unordered_map<string, std::vector<int> >& getChannelMapping() const { return channel_mapping; }
    const std::vector<float>& getChannelValues() const { return channels; }
private:
    void addTargetOrder(const string& target);
    void handleConfig(string section, std::unordered_map<string, string>& settings);
    void createNewHardwareMappingState(int channel_number, std::unordered_map<string, string>& settings);
    void createNewHardwareMappingEvent(int channel_number, std::unordered_map<string, string>& settings);
    HardwareMappingEffect* createEffect(std::unordered_map<string, string>& settings);
};
