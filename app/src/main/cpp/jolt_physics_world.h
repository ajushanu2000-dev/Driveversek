#pragma once

#include "driveverse_game.h"
#include <memory>
#include <vector>

namespace driveverse {

class JoltPhysicsWorld {
public:
    JoltPhysicsWorld();
    ~JoltPhysicsWorld();

    JoltPhysicsWorld(const JoltPhysicsWorld&) = delete;
    JoltPhysicsWorld& operator=(const JoltPhysicsWorld&) = delete;

    void initialize(const DriveVerseGame& game);
    void step(DriveVerseGame& game, float dt);
    void shutdown();
    bool isInitialized() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace driveverse
