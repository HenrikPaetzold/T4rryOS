#include <Arduino.h>
#include <FreeRTOS.h>
#include <task.h>

#include "src/Config.h"
#include "src/System.h"
#include "src/tasks/Faults.h"

void setup() {
  Serial.begin(115200);

  System::init();
}

void loop() {
  System::supervise();
  Faults::pollLoop();
  vTaskDelay(pdMS_TO_TICKS(WDT_FEED_MS));
}
