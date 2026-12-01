#pragma once
#include <QString>

// Full name for a state letter.
inline QString stateName(char state) {
    switch (state) {
        case 'R': return "Running";
        case 'S': return "Sleeping";
        case 'D': return "Waiting (disk)";
        case 'T': return "Stopped";
        case 't': return "Traced";
        case 'Z': return "Zombie";
        case 'X': return "Dead";
        case 'I': return "Idle";
        default:  return "Unknown";
    }
}
