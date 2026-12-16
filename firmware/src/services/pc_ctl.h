#pragma once
// PC controls state ("pcctl": mic, mute, output device, MAC, Home quick actions)
// and Wake-on-LAN. Every call runs on the UI task.
#include "protocol.h"

void pc_ctl_set(const PcCtlMsg& msg);  // stores, keeps the MAC in NVS, publishes Topic::PcCtl
const PcCtlMsg& pc_ctl_state();       // defaults until the PC reports
bool pc_ctl_known();                  // the PC reported this boot
// Wake-on-LAN needs a MAC from an earlier session and Wi-Fi.
bool pc_ctl_can_wake();
bool pc_ctl_wake();  // broadcasts the magic packet; false if it couldn't be sent
