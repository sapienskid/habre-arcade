#pragma once

#include <Arduino.h>

struct GameEntry {
    const char* name;
    const char* category;
    void (*start)();
    void (*update)(uint32_t now);
    void (*render)(uint32_t now);
};

// Implemented in each game module
void registerArcade1Games(const GameEntry*& list, size_t& count);
void registerArcade2Games(const GameEntry*& list, size_t& count);
void registerPuzzleGames(const GameEntry*& list, size_t& count);
void registerRunnerToyGames(const GameEntry*& list, size_t& count);
void registerExtra1Games(const GameEntry*& list, size_t& count);
void registerExtra2Games(const GameEntry*& list, size_t& count);
