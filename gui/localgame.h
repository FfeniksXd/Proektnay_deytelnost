#pragma once

#include "GameSession.h"

struct LocalGameSave {
    SessionConfig config;
    std::vector<Position> moves;
};

std::optional<LocalGameSave> loadLocalGame();
bool saveLocalGame(const SessionConfig& config, const std::vector<MoveRecord>& history);
bool discardLocalGame();
