#pragma once

#include "../api/Actions.h"

// The initialised radio costs ~15 mA.
void PortalTask(void* pvParameters);

// 409 while one runs. Web server only.
ActionResult portalClear(bool wipe);
