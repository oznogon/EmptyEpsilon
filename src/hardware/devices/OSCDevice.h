#pragma once

#include <io/network/address.h>
#include <io/network/udpSocket.h>
#include "hardware/hardwareOutputDevice.h"

class OSCDevice : public HardwareOutputDevice
{
private:
    static constexpr int maximum_udp_packet_size = 65507;

    sp::io::network::UdpSocket socket;

    int channel_count;
    sp::io::network::Address address;
    int port_number;
    string osc_addresses[512];
    float previous_values[512];
    bool send_data_only_if_changed;
    bool primary_ship;

public:
    OSCDevice();
    virtual ~OSCDevice() = default;

    // Configure the device.
    // Parameter: "channels" amount of output channels used (default: 512)
    // Parameter: "server_address" destination IP address or hostname (default: "127.0.0.1")
    // Parameter: "port_number" destination UDP port (default: 53000)
    // Parameter: "send_data_only_if_changed" only send changed channel values (default: false)
    // Parameter: "primary_ship" use the first half of channels, otherwise the second half (default: true)
    // Parameter: "address_prefix" OSC address prefix with the channel index appended
    // Parameter: "channel_addresses" comma-separated OSC addresses overriding channel addresses
    virtual bool configure(std::unordered_map<string, string> settings) override;

    // Set a hardware channel output. Value is 0.0 to 1.0 for no to max output.
    virtual void setChannelData(int channel, float value) override;

    // Return the number of output channels supported by this device.
    virtual int getChannelCount() override;
};
