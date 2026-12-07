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
    int32_t joystickPointerId = -1;
    int32_t gasPointerId = -1;
    int32_t brakePointerId = -1;
    int32_t lookPointerId = -1;
    float joystickX = 0.0f;
    float joystickY = 0.0f;
    int32_t screenW = 1280;
    int32_t screenH = 720;
};

int32_t handleInputEvent(android_app* app, AInputEvent* event) {
    auto* state = static_cast<EngineAppState*>(app->userData);
    if (!state || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
        return 0;
    }

    const int32_t encodedAction = AMotionEvent_getAction(event);
    const int32_t action = encodedAction & AMOTION_EVENT_ACTION_MASK;
    if (action == AMOTION_EVENT_ACTION_CANCEL) {
        state->joystickPointerId = -1;
        state->gasPointerId = -1;
        state->brakePointerId = -1;
        state->lookPointerId = -1;
        state->joystickX = state->joystickY = 0.0f;
        state->input.moveForward = state->input.moveRight = 0.0f;
        state->input.lookDeltaX = state->input.lookDeltaY = 0.0f;
        return 1;
    }

    const int32_t pointerIndex = (action == AMOTION_EVENT_ACTION_POINTER_DOWN ||
                                  action == AMOTION_EVENT_ACTION_POINTER_UP)
        ? ((encodedAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
           AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT) : 0;
    const int32_t pointerId = AMotionEvent_getPointerId(event, pointerIndex);
    auto updateMovement = [&]() {
        state->input.moveRight = state->joystickX;
        if (state->game.player().activeVehicleIndex >= 0) {
            state->input.moveForward = state->brakePointerId >= 0 ? -1.0f :
                                       state->gasPointerId >= 0 ? 1.0f : 0.0f;
        } else {
            state->input.moveForward = state->joystickY;
        }
    };

    if (action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
        const float x = AMotionEvent_getX(event, pointerIndex);
        const float y = AMotionEvent_getY(event, pointerIndex);
        const float nx = x / static_cast<float>(std::max(1, state->screenW));
        const float ny = y / static_cast<float>(std::max(1, state->screenH));
        if (nx < 0.32f && ny > 0.60f) {
            state->joystickPointerId = pointerId;
        } else if (ny > 0.75f && nx >= 0.64f && nx < 0.76f) {
            state->gasPointerId = pointerId;
        } else if (ny > 0.75f && nx >= 0.76f && nx < 0.88f) {
            state->brakePointerId = pointerId;
        } else if (nx > 0.88f && ny >= 0.155f && ny < 0.755f) {
            const int button = static_cast<int>((ny - 0.155f) / 0.10f);
            switch (button) {
                case 0:
                    state->input.interactEnterExit = true;
                    break;
                case 1:
                    state->input.triggerHandIKDoor = true;
                    break;
                case 2:
                    state->input.cycleCamera = true;
                    break;
                case 3:
                    state->input.toggleLights = true;
                    state->game.refuelPlayerVehicle(20.0f);
                    break;
                case 4:
                    state->input.askForLift = true;
                    break;
                case 5:
                    state->phoneStockMarketOpen = !state->phoneStockMarketOpen;
                    if (state->phoneStockMarketOpen) {
                        state->game.buyStock(state->selectedStockTicker, 10);
                        state->selectedStockTicker =
                            (state->selectedStockTicker + 1) % state->game.stockMarket().size();
                    }
                    break;
                default:
                    break;
            }
        } else {
            state->lookPointerId = pointerId;
            state->lastTouchX = x;
            state->lastTouchY = y;
        }
        updateMovement();
        return 1;
    }

    if (action == AMOTION_EVENT_ACTION_MOVE) {
        for (size_t i = 0; i < AMotionEvent_getPointerCount(event); ++i) {
            const int32_t id = AMotionEvent_getPointerId(event, i);
            const float x = AMotionEvent_getX(event, i);
            const float y = AMotionEvent_getY(event, i);
            if (id == state->joystickPointerId) {
                const float shortSide = static_cast<float>(std::min(state->screenW, state->screenH));
                const float nx = x / static_cast<float>(std::max(1, state->screenW));
                const float ny = y / static_cast<float>(std::max(1, state->screenH));
                const float radiusX = shortSide * 0.125f / std::max(1, state->screenW);
                const float radiusY = shortSide * 0.125f / std::max(1, state->screenH);
                state->joystickX = driveverse::clampf((nx - 0.15f) / radiusX, -1.0f, 1.0f);
                state->joystickY = driveverse::clampf((0.78f - ny) / radiusY, -1.0f, 1.0f);
            } else if (id == state->lookPointerId) {
                state->input.lookDeltaX = x - state->lastTouchX;
                state->input.lookDeltaY = y - state->lastTouchY;
                state->lastTouchX = x;
                state->lastTouchY = y;
            }
        }
        updateMovement();
        return 1;
    }

    if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_POINTER_UP) {
        if (pointerId == state->joystickPointerId) {
            state->joystickPointerId = -1;
            state->joystickX = state->joystickY = 0.0f;
        }
        if (pointerId == state->gasPointerId) state->gasPointerId = -1;
        if (pointerId == state->brakePointerId) state->brakePointerId = -1;
        if (pointerId == state->lookPointerId) state->lookPointerId = -1;
        updateMovement();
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
