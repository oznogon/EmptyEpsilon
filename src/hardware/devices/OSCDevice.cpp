#include "OSCDevice.h"
#include "logging.h"

#include <oscpp/client.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace
{
bool settingIsTrue(const string& value)
{
    string normalized = value.strip().lower();
    return normalized.startswith("y") || normalized.startswith("t") || normalized.startswith("1");
}
}

OSCDevice::OSCDevice()
{
    channel_count = 512;
    address = sp::io::network::Address("127.0.0.1");
    port_number = 53000;
    send_data_only_if_changed = false;
    for (int i = 0; i < 512; i++)
    {
        osc_addresses[i] = "/emptyepsilon/channel/" + std::to_string(i + 1);
        previous_values[i] = -1;
    }
    primary_ship = true;
    socket.bind(0); // Bind to random port
}

bool OSCDevice::configure(std::unordered_map<string, string> settings)
{
    if (settings.find("channels") != settings.end())
    {
        channel_count = std::max(1, std::min(512, settings["channels"].toInt()));
        LOG(Info, "[osc] Setting number of channels for OSCDevice to: ", channel_count);
    }
    if (settings.find("server_address") != settings.end())
    {
        LOG(Info, "[osc] Setting IP address for OSCDevice to: ", settings["server_address"]);
        address = sp::io::network::Address(settings["server_address"]);
    }
    if (settings.find("port_number") != settings.end())
    {
        port_number = settings["port_number"].toInt();
        LOG(Info, "[osc] Setting port number for OSCDevice to: ", port_number);
    }
    if (settings.find("send_data_only_if_changed") != settings.end())
    {
        send_data_only_if_changed = settingIsTrue(settings["send_data_only_if_changed"]);
        LOG(Info, "[osc] Setting 'send data only if changed' for OSCDevice to: ",
            settings["send_data_only_if_changed"]);
    }
    if (settings.find("primary_ship") != settings.end())
    {
        primary_ship = settingIsTrue(settings["primary_ship"]);
        LOG(Info, "[osc] Setting whether device is primary ship for OSCDevice to: ", settings["primary_ship"]);
    }
    if (settings.find("address_prefix") != settings.end())
    {
        string address_prefix = settings["address_prefix"].strip();
        LOG(Info, "[osc] Setting address prefix for OSCDevice to: ", address_prefix);
        for (int i = 0; i < 512; i++)
            osc_addresses[i] = address_prefix + std::to_string(i);
    }
    if (settings.find("channel_addresses") != settings.end())
    {
        int i = 0;
        for (string channel_address : settings["channel_addresses"].split(","))
        {
            if (i >= 512) break;
            osc_addresses[i] = channel_address.strip();
            LOG(Info, "[osc] Setting address for OSCDevice channel ", i, " to: ", osc_addresses[i]);
            i++;
        }
    }

    return true;
}

// Set a hardware channel output. Value is 0.0 to 1.0 for no to max output.
void OSCDevice::setChannelData(int channel, float value)
{
    if (channel < 0 || channel >= channel_count) return;

    bool send = (primary_ship && channel < (getChannelCount() / 2))
        || (!primary_ship && channel >= (getChannelCount() / 2));
    int rounded_value = static_cast<int>(value);
    if (send && (previous_values[channel] != rounded_value || !send_data_only_if_changed))
    {
        previous_values[channel] = rounded_value;
        std::vector<uint8_t> buffer(maximum_udp_packet_size);
        OSCPP::Client::Packet packet(buffer.data(), maximum_udp_packet_size);
        packet.openMessage(osc_addresses[channel].c_str(), 1).int32(rounded_value).closeMessage();
        socket.send(buffer.data(), packet.size(), address, port_number);
    }
}

// Return the number of output channels supported by this device.
int OSCDevice::getChannelCount()
{
    return channel_count;
}
