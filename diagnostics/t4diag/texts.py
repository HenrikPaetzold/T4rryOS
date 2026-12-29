"""{name} is filled by str.format."""

# In order of severity.
VERDICT = {
    "critical": "Charge current at {temp} °C: disconnect shore power, open the bypass switch",
    "firmware": "Serious internal error: see the fault log",
    "sensor": "Temperature sensor not responding: charging held",
    "bypass": "Bypass switch closed: temperature protection bypassed",
    "bp": "Voltage within 0.3 V of the BatteryProtect cutoff ({cutoff} V): loads will be disconnected",
    "implausible": "Counter disagrees with the resting voltage: corrected at the next full charge",
    "estimated": "State of charge estimated: the next charge goes to 100 % to resync",
    "socUnknown": "State of charge unknown: charge to 100 % once",
    "noShunt": "No shunt reading: voltage only, no state of charge",
    "noClock": "Device clock not set: no trip countdown, faults without time",
    "held": "Charging held: {reason}",
    "ok": "No faults",
    "lastBoot": "Last boot: {reset} (in the fault log)",
    "muted": "Muted: {groups}",
    "off": "Switched off: {groups}",
}

REASONS = {
    "cold": "battery below 5 °C (resumes at 8 °C)",
    "hot": "battery above 45 °C (resumes below 42 °C)",
    "sensor": "temperature sensor not responding",
    "delay": "temperature in range, on-delay running",
    "minoff": "minimum off-time after the output switched off",
    "storage": "charge target reached",
    "ignition": "ignition off",
}

CHARGE = {
    "charging": "released, charging at {a:.1f} A",
    "idle": "released, no charge current",
    "delay": "held, releases in {s} s (on-delay)",
    "held": "held: {reason}",
}

RESET = {
    "silent": " ({task} silent)",
    "loopUnknown": "loop, task unknown",
    "inTask": " in {task}",
    "at": " at {pc}",
}

SPLASH = {"ready": "enter", "waiting": "wait, or ctrl+q to exit"}

FEATURE_TEXT = {
    "chimes": "all but the critical alarm",
    "acks": "confirmations",
    "bypass": "bypass reminder",
    "faults": "open-incident reminder",
    "critical": "harmful-temperature alarm",
    "firmware": "serious internal error",
    "quiet": "quiet hours, reminders",
    "portal": "WiFi portal: on = follows the ignition",
}

# The page matches these codes.
ERRORS = {
    "bad request": "value not accepted (out of range or wrong format)",
    "busy": "device busy, try again",
    "settings not loaded": "settings not loaded yet, try again in a moment",
    "out of range": "value out of range",
    "bad pin": "PIN must be 4 to 8 digits",
    "bad wifi password": "WiFi password must be 8 to 63 characters without spaces",
    "unknown key": "unknown setting",
    "unknown chime": "unknown chime name",
    "unknown command": "command not known to this firmware",
    "line too long": "command longer than 96 characters",
    "no shunt fitted": "no shunt fitted",
    "no reading": "no reading from the shunt",
    "not resting": "current still flowing; wait until the battery rests",
    "not full": "voltage too low for a full battery",
    "the critical alarm can only be muted, not switched off": "the critical alarm can only be muted",
    "the firmware alarm can only be muted, not switched off": "the firmware alarm can only be muted",
    "the counter was not saved in time": "the counter was not saved within 15 s",
    "the counter could not be saved": "the counter could not be saved",
}
ERROR_NONE = "refused"
ERROR_USAGE = "wrong arguments, {usage}"

MSG = {
    "typeToConfirm": "Type {word} to confirm",
    "muteMinutes": "Enter 1 to 1440 minutes",
    "wholeNumber": "{key}: enter a whole number",
    "number": "{key}: enter a number",
    "scenario": "Scenario {name}: {text}",
    "chime": "♪ {name}",
    "criticalNoOff": "The critical alarm has no off switch; mute it instead",
    "noSwitch": "{group} has no on/off switch, only timings",
    "switched": "{group} switched {state}",
    "onlyMutable": "Only chimes, acks, bypass, faults, critical and firmware can be muted",
    "muted": "{group} muted {how}",
    "mutedUntilRestart": "until restart",
    "mutedFor": "for {min} min",
    "unmuted": "{group} unmuted",
    "allUnmuted": "All mutes ended",
    "noTimings": "{group} has no timings",
    "timingSet": "{group} {key} set to {value}",
    "tripStarted": "Trip started: {days} days",
    "tripEnded": "Trip ended",
    "tripEndFormat": "Enter the end as YYYY-MM-DD HH:MM (local time)",
    "tripEndMoved": "Trip end moved to {end}",
    "settingSet": "{key} set to {value:g} {unit}",
    "pinSet": "PIN set to {pin}",
    "pinFormat": "PIN: enter 4 to 8 digits",
    "wifiSet": "WiFi password set; in use from the next portal start",
    "wifiFormat": "WiFi password: 8 to 63 characters, no spaces",
    "wifiDefault": "WiFi password reset; in use from the next portal start",
    "pinCleared": "PIN cleared",
    "clockSet": "Device clock set to {time}",
    "zoneSet": "Time zone UTC{offset:+g}{summer}",
    "zoneSummer": ", summer time",
    "full": "Charging to 100 % until the next full charge",
    "synced": "State of charge set to 100 %, synced",
    "socSet": "State of charge set to {soc} % (estimate)",
    "portalOn": "Portal on",
    "portalOff": "Portal off",
    "chimePlayed": "Chime {name} played",
    "chimesAll": "Playing all {n} chimes, 2.2 s apart",
    "restarting": "Restarting; counter saved",
    "factoryReset": "Factory reset done",
    "exported": "Exported {n} records to {path}",
    "logCleared": "Fault log and diagnostic records cleared, read back empty",
    "noImage": "No image selected: run Build or put a .uf2 into diagnostics/firmware/",
    "noBuild": "Build not possible: {why}",
    "noDevice": "No device connected",
}

SAY = {
    "console": 'Console t4diag {version} "{codename}", Python {python}, Textual {textual}',
    "virtual": "Virtual port {port}: simulated device on a serial line, scenario '{scenario}'",
    "demo": "Demo mode: simulated device, scenario '{scenario}'",
    "searching": "Searching USB for a Raspberry Pi Pico",
    "waiting": "Waiting for the device",
    "connected": "Connected on {where}: {board}",
    "firmware": "T4rryOS {firmware} \"{codename}\" (built {built}), protocol t4/{protocol}",
    "protocolMismatch": "Device speaks t4/{device}, this console t4/{console}: update the firmware",
    "soc": "State of charge {soc} % ({state}), charge output {charge}",
    "synced": "synced",
    "estimated": "estimated",
}

EVENT = {
    "heldBack": " (held back)",
    "portalOn": "Portal on, {ip}",
    "portalOff": "Portal off",
    "boot": "Device started, T4rryOS {firmware}",
    "pinCleared": "PIN cleared (button held 10 s)",
    "wifiDefault": "WiFi password reset to the default",
}

HINT = {
    "features": "A stored switch survives restarts; a mute does not. Critical and firmware can only be muted.\n"
                "Quiet hours hold back all but the critical alarm; they need the clock.",
    "mute": "Ends after the chosen time or at the next restart.",
}

# (title, body)
CONFIRM = {
    "wifiDefault": ("Reset the WiFi password to the factory default?",
                    "The password printed in the Bedienanleitung is in use from the next\nportal start."),
    "sync": ("Mark the pack full and synced?",
             "Only if the pack is full. The counter then treats 100 % as exact; a wrong mark\n"
             "stays wrong until the next real full charge."),
    "reboot": ("Restart the device?",
               "The counter is saved first and continues afterwards. Mutes end;\n"
               "the charge output is off for a few seconds."),
    "reset": ("Factory reset",
              "Wipes the flash: settings, trip, PIN, WiFi password, chime features,\n"
              "what was learned, the counter, fault log and diagnostics. Then a restart."),
    "clearLog": ("Clear the fault log?", "Deletes all fault log and diagnostic records permanently. "
                 "Export the diagnostics first."),
}
