#pragma once

#include <io/network/udpSocket.h>
#include "hardware/hardwareOutputDevice.h"

#include <atomic>
#include <mutex>
#include <stdint.h>
#include <thread>

// The AcnDMXDevice talks the ACN E1.31 protocol, which is a UDP protocol for
// sending DMX messages through IP networks.
class StreamingAcnDMXDevice : public HardwareOutputDevice
{
private:
    static constexpr int acn_port = 5568;

    std::thread update_thread;
    sp::io::network::UdpSocket socket;

    std::atomic<bool> run_thread;
    std::mutex data_mutex;
    int channel_count;
    uint8_t channel_data[512];
    uint8_t sequence_number;

    int resend_delay;
    bool multicast;

    int universe;
    uint8_t uuid[16];
    uint8_t source_name[64];
public:
    StreamingAcnDMXDevice();
    virtual ~StreamingAcnDMXDevice();

    // Configure the device.
    // Parameter: "channels" amount of output channels used (default: 512)
    // Parameter: "universe" which sACN universe to broadcast in. Default "1"
    // Parameter: "resend_delay" Time between broadcast packets, in ms.
    //   Default "50"
    // Parameter: "multicast" Per default, sACN should be using multicast. But
    //   this implementation can also use broadcast. Default is to use
    //   broadcast. Set to 1 for multicast.
    virtual bool configure(std::unordered_map<string, string> settings) override;

    // Set a hardware channel output. Value is 0.0 to 1.0 for no to max output.
    virtual void setChannelData(int channel, float value) override;

    virtual void flush() override;

    // Return the number of output channels supported by this device.
    virtual int getChannelCount() override;
private:
    void updateLoop();
    void sendCurrentFrame();
};
