#pragma once
// Bambu A1 mini status from Bambu's cloud MQTT broker (TLS, read-only).
// esp-mqtt runs its own task; reports are merged there under a lock and
// published on Topic::Bambu from bambu_loop(), on the UI task.
#include "bambu_model.h"

void bambu_begin();
void bambu_loop();
// Call after the token, uid, serial or region in settings changed.
void bambu_reconfigure();
const BambuState& bambu_state();
