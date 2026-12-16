#pragma once
// Bambu A1 mini status, relayed by the PC app (which holds the cloud session).
// Every call runs on the UI task.
#include "bambu_model.h"

// Stores a "bambu" message from the PC app and publishes it on Topic::Bambu.
void bambu_set(const BambuState& st);
// The PC app went away: show the printer as unknown until it reports again.
void bambu_link_lost();
const BambuState& bambu_state();
