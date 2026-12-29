#include "PortsTask.h"

#include <Arduino.h>
#include <FreeRTOS.h>
#include <SPI.h>
#include <queue.h>
#include <task.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "../System.h"
#include "../drivers/Mcp2515.h"
#include "DiagLog.h"
#include "Faults.h"

namespace {

SerialUART* const UARTS[SERIAL_PORTS] = {&Serial2};
Readings readings[SERIAL_PORTS];

void readPort(uint8_t port, uint32_t now) {
  const SerialAdapter& a = *SERIAL_ADAPTERS[port];
  Readings& r = readings[port];
  r.now(now);
  for (int n = UARTS[port]->available(); n > 0; n--) {
    a.onByte(port, (uint8_t)UARTS[port]->read(), now, r);
  }
}

void publish() {
  ReadingsState s;
  for (uint8_t p = 0; p < SERIAL_PORTS; p++) {
    for (uint8_t i = 0; i < READINGS_MAX; i++) s.value[p][i] = readings[p].value(i);
  }
  xQueueOverwrite(readingsQueue, &s);
}

}

void PortsTask(void*) {
  uint8_t status = 0;
  if (!Mcp2515::sleep(SPI, status)) Diag::note(DiagCode::CanChip, status);

  // An adapter may cause the crashes.
  bool off = System::resetStreak() >= FW_ALARM_STREAK;
  bool any = false;
  Serial2.setTX(PIN_VE1_TX);
  Serial2.setRX(PIN_VE1_RX);
  for (uint8_t p = 0; p < SERIAL_PORTS; p++) {
    if (!SERIAL_ADAPTERS[p]) continue;
    if (off) {
      Diag::note(DiagCode::AdaptersOff, System::resetStreak());
      break;
    }
    UARTS[p]->setFIFOSize(PORT_FIFO_BYTES);
    UARTS[p]->begin(SERIAL_ADAPTERS[p]->baud);
    any = true;
  }

  while (true) {
    System::heartbeat(Beat::Ports);
    if (any) {
      uint32_t now = millis();
      for (uint8_t p = 0; p < SERIAL_PORTS; p++) {
        if (SERIAL_ADAPTERS[p]) readPort(p, now);
      }
      publish();
      Faults::pollPorts();
    }
    vTaskDelay(pdMS_TO_TICKS(any ? TICK_PORTS_ACTIVE_MS : TICK_PORTS_IDLE_MS));
  }
}
