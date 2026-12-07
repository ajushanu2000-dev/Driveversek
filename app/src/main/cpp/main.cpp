#include "driveverse_game.h"
#include "procedural_audio.h"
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
    driveverse::ProceduralAudio audio;
    driveverse::InputState input;
    bool active = false;
    driveverse::MobilePhoneUiState phoneUi{false, 0, 0, 0};
    float lastTouchX = 0.0f;
    float lastTouchY = 0.0f;
    int32_t joystickPointerId = -1;
    int32_t gasPointerId = -1;
    int32_t brakePointerId = -1;
    int32_t hornPointerId = -1;
    int32_t lookPointerId = -1;
    float joystickX = 0.0f;
    float joystickY = 0.0f;
    int32_t screenW = 1280;
    int32_t screenH = 720;
};

void handlePhoneTap(EngineAppState& state, float nx, float ny) {
    if (nx > 0.85f && ny >= 0.58f && ny < 0.665f) {
        state.phoneUi.open = false;
        return;
    }
    if (nx > 0.78f && ny < 0.20f) {
        state.phoneUi.open = false;
        return;
    }

    if (ny >= 0.22f && ny <= 0.31f) {
        const float tabCenters[] = {0.27f, 0.42f, 0.57f, 0.72f};
        for (size_t tab = 0; tab < 4; ++tab) {
            if (std::abs(nx - tabCenters[tab]) < 0.07f) {
                state.phoneUi.page = static_cast<uint32_t>(tab);
                state.phoneUi.status.clear();
                return;
            }
        }
    }

    if (state.phoneUi.page == 0) {
        const size_t tickerCount = state.game.stockMarket().size();
        if (tickerCount == 0) return;
        const size_t ticker = state.phoneUi.selectedTicker % tickerCount;
        if (ny >= 0.60f && ny < 0.71f) {
            if (nx < 0.50f) {
                state.phoneUi.selectedTicker = (ticker + tickerCount - 1) % tickerCount;
            } else {
                state.phoneUi.selectedTicker = (ticker + 1) % tickerCount;
            }
        } else if (ny >= 0.71f && ny < 0.82f) {
            const bool succeeded = nx < 0.50f
                ? state.game.buyStock(ticker, 10)
                : state.game.sellStock(ticker, 10);
            state.phoneUi.status = succeeded
                ? (nx < 0.50f ? "BOUGHT 10 SHARES" : "SOLD 10 SHARES")
                : (nx < 0.50f ? "BUY FAILED: CHECK CASH" : "SELL FAILED: LOW SHARES");
        }
    } else if (state.phoneUi.page == 1) {
        if (ny >= 0.68f && ny < 0.81f) {
            state.phoneUi.status = state.game.takeBankLoan(500000.0)
                ? "LOAN APPROVED: INR 500000" : "LOAN REQUEST REJECTED";
        }
    } else if (state.phoneUi.page == 2) {
        if (ny >= 0.68f && ny < 0.81f) {
            const int activeVehicle = state.game.player().activeVehicleIndex;
            const int vehicleIndex = activeVehicle >= 0
                ? activeVehicle : state.phoneUi.selectedVehicleIndex;
            state.phoneUi.status = state.game.registerVehicleAtRTO(vehicleIndex)
                ? "VEHICLE REGISTERED" : "RTO FAILED: CHECK CASH/STATUS";
        }
    } else if (state.phoneUi.page == 3) {
        const size_t vehicleCount = state.game.vehicleCatalog().size();
        if (vehicleCount == 0) return;
        const size_t selected = static_cast<size_t>(
            std::max(0, state.phoneUi.selectedVehicleIndex)) % vehicleCount;
        if (ny >= 0.60f && ny < 0.71f) {
            state.phoneUi.selectedVehicleIndex = static_cast<int>(
                nx < 0.50f ? (selected + vehicleCount - 1) % vehicleCount
                           : (selected + 1) % vehicleCount);
            state.phoneUi.status.clear();
        } else if (ny >= 0.71f && ny < 0.82f) {
            const bool succeeded = state.game.selectVehicleForPlayer(
                state.phoneUi.selectedVehicleIndex);
            state.phoneUi.status = succeeded ? "VEHICLE SELECTED" : "VEHICLE SELECTION FAILED";
        }
    }
}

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
        state->hornPointerId = -1;
        state->lookPointerId = -1;
        state->audio.setHornEnabled(false);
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
        if (state->phoneUi.open) {
            handlePhoneTap(*state, nx, ny);
            return 1;
        } else if (nx < 0.32f && ny > 0.60f) {
            state->joystickPointerId = pointerId;
        } else if (ny > 0.75f && nx >= 0.64f && nx < 0.76f) {
            state->gasPointerId = pointerId;
        } else if (ny > 0.75f && nx >= 0.76f && nx < 0.88f) {
            state->brakePointerId = pointerId;
        } else if (nx > 0.85f && ny >= 0.155f && ny < 0.75f) {
            const int button = static_cast<int>((ny - 0.155f) / 0.085f);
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
                    state->phoneUi.open = true;
                    state->phoneUi.page = 0;
                    state->phoneUi.status.clear();
                    state->joystickPointerId = -1;
                    state->gasPointerId = -1;
                    state->brakePointerId = -1;
                    state->lookPointerId = -1;
                    state->joystickX = state->joystickY = 0.0f;
                    state->input.moveForward = state->input.moveRight = 0.0f;
                    state->input.lookDeltaX = state->input.lookDeltaY = 0.0f;
                    if (state->hornPointerId >= 0) {
                        state->hornPointerId = -1;
                        state->audio.setHornEnabled(false);
                    }
                    break;
                case 6:
                    state->hornPointerId = pointerId;
                    state->audio.setHornEnabled(true);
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
        if (state->phoneUi.open) return 1;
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
        if (pointerId == state->hornPointerId) {
            state->hornPointerId = -1;
            state->audio.setHornEnabled(false);
        }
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
                    if (!state->audio.initialize()) {
                        DV_LOGI("Procedural audio unavailable; continuing without sound");
                    }
                    DV_LOGI("DriveVerse Vulkan 1.1 initialized (%dx%d), %zu vehicles, %zu static meshes",
                            state->screenW, state->screenH,
                            state->game.vehicles().size(), state->game.staticMeshes().size());
                }
            }
            break;
        case APP_CMD_TERM_WINDOW:
            state->active = false;
            state->audio.shutdown();
            state->renderer.shutdown();
            break;
        case APP_CMD_PAUSE:
            state->active = false;
            state->audio.shutdown();
            break;
        case APP_CMD_RESUME:
            if (app->window && state->renderer.isInitialized()) {
                state->active = true;
                if (!state->audio.initialize()) {
                    DV_LOGI("Procedural audio unavailable after resume");
                }
            }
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
                state.audio.shutdown();
                state.renderer.shutdown();
                return;
            }
        }

        if (state.active) {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - prevTime).count();
            prevTime = now;
            elapsed += dt;

            const driveverse::HandIKPhase handIKBefore = state.game.player().handIK.phase;
            state.game.update(dt, state.input);
            if (handIKBefore == driveverse::HandIKPhase::ReachingHandle &&
                state.game.player().handIK.phase == driveverse::HandIKPhase::MovingDoor) {
                state.audio.playDoorLatch();
            }
            const int activeVehicle = state.game.player().activeVehicleIndex;
            if (activeVehicle >= 0 &&
                static_cast<size_t>(activeVehicle) < state.game.vehicles().size()) {
                state.audio.setEngineRpm(
                    state.game.vehicles()[static_cast<size_t>(activeVehicle)].engineRpm);
            } else {
                state.audio.setEngineRpm(0.0f);
            }
            // Reset one-shot touch triggers after frame step
            state.input.interactEnterExit = false;
            state.input.triggerHandIKDoor = false;
            state.input.toggleLights = false;
            state.input.cycleCamera = false;
            state.input.askForLift = false;
            state.input.lookDeltaX = 0.0f;
            state.input.lookDeltaY = 0.0f;

            state.renderer.renderFrame(state.game, elapsed, state.phoneUi);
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
