#include "bambu_model.h"

#include <cstring>

void bambu_reset(BambuState& st) {
  memset(&st, 0, sizeof st);
  st.phase = BambuPhase::NotSetUp;
}
