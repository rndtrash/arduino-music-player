#pragma once

#include <stdint.h>

#include "pitches.h"

enum Commands : uint8_t {
    C_HOLD = 0,
    C_PLAY = 1,
    C_KILL = 2
};

#pragma pack(push, 1)

struct Note {
    uint16_t freq;
    Commands command;
    uint8_t arg;
};

constexpr Note EmptyNote = {0, C_HOLD, 0};

struct Line {
    Note l;
    Note r;
};

constexpr Line EmptyLine = {EmptyNote, EmptyNote};

#pragma pack(pop)
