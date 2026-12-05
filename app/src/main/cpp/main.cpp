#include "driveverse_game.h"
#include "vulkan_renderer.h"

#ifdef __ANDROID__
#include <android/log.h>
#include <android_native_app_glue.h>
#include <algorithm>
#include <chrono>
#include <cmath>

#define DV_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "DriveVerse", __VA_ARGS__)

namespace {

struct EngineAppState {
    driveverse::DriveVerseGame game;
    driveverse::VulkanRenderer renderer;
    driveverse::InputState input;
    bool active = false;
    bool phoneStockMarketOpen = false;
    size_t selectedStockTicker = 0;
    float lastTouchX = 0.0f;
    float lastTouchY = 0.0f;
    int32_t screenW = 1280;
    int32_t screenH = 720;
};

int32_t handleInputEvent(android_app* app, AInputEvent* event) {
    auto* state = static_cast<EngineAppState*>(app->userData);
    if (!state || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
        return 0;
    }

    int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
    float x = AMotionEvent_getX(event, 0);
    float y = AMotionEvent_getY(event, 0);
    float nx = x / static_cast<float>(std::max(1, state->screenW));
    float ny = y / static_cast<float>(std::max(1, state->screenH));

    if (action == AMOTION_EVENT_ACTION_DOWN) {
        state->lastTouchX = x;
        state->lastTouchY = y;

        // Top-right mobile HUD buttons:
        // [0.82..0.98, 0.02..0.14] -> Mobile Phone / 10-Year Stock Market
        // [0.82..0.98, 0.16..0.28] -> Hand-IK Open/Close Door
        // [0.82..0.98, 0.30..0.42] -> Enter / Exit Vehicle
        // [0.82..0.98, 0.44..0.56] -> Ask for Lift (Hitchhike)
        // [0.82..0.98, 0.58..0.70] -> Cycle Camera (Chase / Cockpit / Orbit)
        // [0.82..0.98, 0.72..0.84] -> Toggle Lights / Refuel at Petrol Station
        if (nx > 0.82f) {
            if (ny < 0.14f) {
                state->phoneStockMarketOpen = !state->phoneStockMarketOpen;
                if (state->phoneStockMarketOpen) {
                    // Quick mobile trade demo: buy 10 shares of selected ticker
                    state->game.buyStock(state->selectedStockTicker, 10);
                    state->selectedStockTicker = (state->selectedStockTicker + 1) % state->game.stockMarket().size();
                }
                return 1;
            } else if (ny < 0.28f) {
                state->input.triggerHandIKDoor = true;
                return 1;
            } else if (ny < 0.42f) {
                state->input.interactEnterExit = true;
                return 1;
            } else if (ny < 0.56f) {
                state->input.askForLift = true;
                return 1;
            } else if (ny < 0.70f) {
                state->input.cycleCamera = true;
                return 1;
            } else if (ny < 0.84f) {
                state->input.toggleLights = true;
                state->game.refuelPlayerVehicle(20.0f);
                return 1;
            }
        }
    } else if (action == AMOTION_EVENT_ACTION_MOVE) {
        if (nx < 0.40f) {
            // Left virtual joystick (Gas/Brake + Steer/Move)
            float jx = (nx - 0.18f) / 0.16f;
            float jy = (0.72f - ny) / 0.20f;
            state->input.moveRight = driveverse::clampf(jx, -1.0f, 1.0f);
            state->input.moveForward = driveverse::clampf(jy, -1.0f, 1.0f);
        } else if (nx < 0.82f) {
            // Center-right drag look
            state->input.lookDeltaX = x - state->lastTouchX;
            state->input.lookDeltaY = y - state->lastTouchY;
        }
        state->lastTouchX = x;
        state->lastTouchY = y;
        return 1;
    } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
        state->input.moveForward = 0.0f;
        state->input.moveRight = 0.0f;
        state->input.lookDeltaX = 0.0f;
        state->input.lookDeltaY = 0.0f;
        return 1;
    }
    return 0;
}

void handleAppCmd(android_app* app, int32_t cmd) {
    auto* state = static_cast<EngineAppState*>(app->userData);
    if (!state) return;

    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window) {
                state->screenW = ANativeWindow_getWidth(app->window);
                state->screenH = ANativeWindow_getHeight(app->window);
                if (state->renderer.initialize(app->window, app->activity->assetManager)) {
                    state->active = true;
                    DV_LOGI("DriveVerse Vulkan 1.1 initialized (%dx%d), %zu vehicles, %zu static meshes",
                            state->screenW, state->screenH,
                            state->game.vehicles().size(), state->game.staticMeshes().size());
                }
            }
            break;
        case APP_CMD_TERM_WINDOW:
            state->active = false;
            state->renderer.shutdown();
            break;
        default:
            break;
    }
}

}  // namespace

void android_main(struct android_app* app) {
    EngineAppState state;
    app->userData = &state;
    app->onAppCmd = handleAppCmd;
    app->onInputEvent = handleInputEvent;

    auto prevTime = std::chrono::steady_clock::now();
    float elapsed = 0.0f;

    while (true) {
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(state.active ? 0 : -1, nullptr, &events,
                                reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) {
                state.renderer.shutdown();
                return;
            }
        }

        if (state.active) {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - prevTime).count();
            prevTime = now;
            elapsed += dt;

            state.game.update(dt, state.input);
            // Reset one-shot touch triggers after frame step
            state.input.interactEnterExit = false;
            state.input.triggerHandIKDoor = false;
            state.input.toggleLights = false;
            state.input.cycleCamera = false;
            state.input.askForLift = false;
            state.input.lookDeltaX = 0.0f;
            state.input.lookDeltaY = 0.0f;

            state.renderer.renderFrame(state.game, elapsed);
        }
    }
}

#else
// Desktop / CLI verification entry point when built outside Android NDK
#include <iostream>

int main() {
    driveverse::DriveVerseGame game;
    driveverse::VulkanRenderer renderer;
    renderer.initializeHeadless();
    std::cout << "DriveVerse C++17 Engine Ready | Vehicles: " << game.vehicles().size()
              << " | Static Meshes: " << game.staticMeshes().size()
              << " | Dynamic Entities: " << game.totalDynamicEntities()
              << " | Lights: " << game.lights().size()
              << " | 10Y Stock Points: " << game.totalStockHistoryDataPoints() << "\n";
    return 0;
}
#endif
