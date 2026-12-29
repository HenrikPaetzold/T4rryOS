#pragma once

#include "../logic/FieldWriter.h"
#include "../logic/IoRoles.h"

// test/consistency reads the field names from Status.cpp.
void writeStatus(FieldWriter& w);

void writeInfo(FieldWriter& w);

// i from 0
void writeIo(FieldWriter& w, uint8_t i, const IoPortState& p);

const char* firmwareRevision();
