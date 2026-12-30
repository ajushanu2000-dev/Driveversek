#include "driveverse_game.h"
#include "jolt_physics_world.h"
#include "procedural_audio.h"
#include "vulkan_renderer.h"

#ifdef __ANDROID__
#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#define DV_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "DriveVerse", __VA_ARGS__)

namespace {

struct EngineAppState {
    driveverse::DriveVerseGame game;
    driveverse::VulkanRenderer renderer;
    driveverse::ProceduralAudio audio;
    driveverse::JoltPhysicsWorld physics;
    driveverse::InputState input;
    bool active = false;
    driveverse::MobilePhoneUiState phoneUi{false, 0, 0, 0};
    float lastTouchX = 0.0f;
    float lastTouchY = 0.0f;
    int32_t joystickPointerId = -1;
    int32_t steeringPointerId = -1;
    int32_t gasPointerId = -1;
    int32_t brakePointerId = -1;
    int32_t hornPointerId = -1;
    int32_t lookPointerId = -1;
    float joystickX = 0.0f;
    float joystickY = 0.0f;
    float steeringAngleDegrees = 0.0f;
    float steeringTargetDegrees = 0.0f;
    float fps = 0.0f;
    int32_t screenW = 1280;
    int32_t screenH = 720;
};

struct HudTouchEvent {
    int32_t action;
    float x;
    float y;
    int32_t pointerId;
};

std::mutex gHudTouchMutex;
std::deque<HudTouchEvent> gHudTouchEvents;
std::mutex gActivityMutex;
JavaVM* gJavaVm = nullptr;
jobject gActivity = nullptr;
jmethodID gUpdateHudMethod = nullptr;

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

void updateHudMovement(EngineAppState& state) {
    if (state.game.player().activeVehicleIndex >= 0) {
        state.input.moveRight = state.steeringAngleDegrees / 135.0f;
        state.input.moveForward = state.brakePointerId >= 0 ? -1.0f :
                                  state.gasPointerId >= 0 ? 1.0f : 0.0f;
    } else {
        state.input.moveRight = state.joystickX;
        state.input.moveForward = state.joystickY;
    }
}

void setSteeringTarget(EngineAppState& state, float x) {
    state.steeringTargetDegrees =
        driveverse::clampf((x - 0.14f) / 0.14f, -1.0f, 1.0f) * 135.0f;
}

void clearHudPointers(EngineAppState& state) {
    state.joystickPointerId = -1;
    state.steeringPointerId = -1;
    state.gasPointerId = -1;
    state.brakePointerId = -1;
    state.hornPointerId = -1;
    state.lookPointerId = -1;
    state.joystickX = 0.0f;
    state.joystickY = 0.0f;
    state.steeringAngleDegrees = 0.0f;
    state.steeringTargetDegrees = 0.0f;
    state.input.moveForward = 0.0f;
    state.input.moveRight = 0.0f;
    state.input.lookDeltaX = 0.0f;
    state.input.lookDeltaY = 0.0f;
    state.audio.setHornEnabled(false);
}

void handleHudTouch(EngineAppState& state, const HudTouchEvent& touch) {
    const bool down = touch.action == AMOTION_EVENT_ACTION_DOWN ||
                      touch.action == AMOTION_EVENT_ACTION_POINTER_DOWN;
    const bool up = touch.action == AMOTION_EVENT_ACTION_UP ||
                    touch.action == AMOTION_EVENT_ACTION_POINTER_UP;
    const bool driving = state.game.player().activeVehicleIndex >= 0;

    if (touch.action == AMOTION_EVENT_ACTION_CANCEL) {
        clearHudPointers(state);
        return;
    }

    if (down) {
        if (state.phoneUi.open) {
            handlePhoneTap(state, touch.x, touch.y);
            clearHudPointers(state);
            return;
        }
        if (touch.x > 0.90f && touch.y < 0.15f) {
            state.phoneUi.open = true;
            state.phoneUi.page = 0;
            state.phoneUi.status.clear();
            clearHudPointers(state);
            return;
        }
        if (driving && touch.y >= 0.19f && touch.y < 0.30f &&
            touch.x >= 0.505f && touch.x < 0.945f) {
            const int button = static_cast<int>((touch.x - 0.505f) / 0.11f);
            switch (button) {
                case 0: state.input.interactEnterExit = true; break;
                case 1: state.input.cycleCamera = true; break;
                case 2: state.input.toggleLights = true; break;
                case 3:
                    state.hornPointerId = touch.pointerId;
                    state.audio.setHornEnabled(true);
                    break;
                default: break;
            }
            return;
        }
        if (!driving && touch.x >= 0.74f && touch.y >= 0.40f && touch.y < 0.73f) {
            bool nearCar = false;
            bool nearLift = false;
            constexpr float kEnterDistanceSquared = 4.5f * 4.5f;
            constexpr float kLiftDistanceSquared = 18.0f * 18.0f;
            for (const driveverse::VehicleInstance& vehicle : state.game.vehicles()) {
                const driveverse::Vec3 delta = vehicle.position - state.game.player().position;
                const float distanceSquared = delta.x * delta.x + delta.z * delta.z;
                if (distanceSquared <= kEnterDistanceSquared) nearCar = true;
                if (vehicle.offeringLift && distanceSquared <= kLiftDistanceSquared) nearLift = true;
            }
            const int button = static_cast<int>((touch.y - 0.40f) / 0.11f);
            if (button == 0 && nearCar) state.input.interactEnterExit = true;
            else if (button == 1 && nearCar) state.input.triggerHandIKDoor = true;
            else if (button == 2 && nearLift) state.input.askForLift = true;
            return;
        }
        if (driving && touch.x < 0.31f && touch.y > 0.60f) {
            state.steeringPointerId = touch.pointerId;
            setSteeringTarget(state, touch.x);
        } else if (driving && touch.y > 0.72f && touch.x >= 0.68f && touch.x < 0.99f) {
            if (touch.x < 0.83f) state.gasPointerId = touch.pointerId;
            else state.brakePointerId = touch.pointerId;
        } else if (touch.x < 0.31f && touch.y > 0.60f) {
            state.joystickPointerId = touch.pointerId;
        } else {
            state.lookPointerId = touch.pointerId;
            state.lastTouchX = touch.x;
            state.lastTouchY = touch.y;
        }
        updateHudMovement(state);
        return;
    }

    if (touch.action == AMOTION_EVENT_ACTION_MOVE) {
        if (state.phoneUi.open) return;
        if (touch.pointerId == state.joystickPointerId) {
            state.joystickX = driveverse::clampf((touch.x - 0.14f) / 0.12f, -1.0f, 1.0f);
            state.joystickY = driveverse::clampf((0.78f - touch.y) / 0.12f, -1.0f, 1.0f);
        } else if (touch.pointerId == state.steeringPointerId) {
            setSteeringTarget(state, touch.x);
        } else if (touch.pointerId == state.lookPointerId) {
            state.input.lookDeltaX = (touch.x - state.lastTouchX) * state.screenW;
            state.input.lookDeltaY = (touch.y - state.lastTouchY) * state.screenH;
            state.lastTouchX = touch.x;
            state.lastTouchY = touch.y;
        }
        updateHudMovement(state);
        return;
    }

    if (up) {
        if (touch.pointerId == state.joystickPointerId) {
            state.joystickPointerId = -1;
            state.joystickX = 0.0f;
            state.joystickY = 0.0f;
        }
        if (touch.pointerId == state.steeringPointerId) {
            state.steeringPointerId = -1;
            state.steeringTargetDegrees = 0.0f;
        }
        if (touch.pointerId == state.gasPointerId) state.gasPointerId = -1;
        if (touch.pointerId == state.brakePointerId) state.brakePointerId = -1;
        if (touch.pointerId == state.hornPointerId) {
            state.hornPointerId = -1;
            state.audio.setHornEnabled(false);
        }
        if (touch.pointerId == state.lookPointerId) state.lookPointerId = -1;
        updateHudMovement(state);
    }
}

void drainHudTouchEvents(EngineAppState& state) {
    std::deque<HudTouchEvent> events;
    {
        std::lock_guard<std::mutex> lock(gHudTouchMutex);
        events.swap(gHudTouchEvents);
    }
    for (const HudTouchEvent& event : events) handleHudTouch(state, event);
}

void publishHudState(const EngineAppState& state) {
    JavaVM* vm = nullptr;
    {
        std::lock_guard<std::mutex> lock(gActivityMutex);
        vm = gJavaVm;
    }
    if (vm == nullptr) return;

    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
        attached = true;
    }

    jobject activity = nullptr;
    jmethodID updateMethod = nullptr;
    {
        std::lock_guard<std::mutex> lock(gActivityMutex);
        if (gActivity != nullptr && gUpdateHudMethod != nullptr) {
            activity = env->NewLocalRef(gActivity);
            updateMethod = gUpdateHudMethod;
        }
    }
    if (activity == nullptr || updateMethod == nullptr) {
        if (activity != nullptr) env->DeleteLocalRef(activity);
        if (attached) vm->DetachCurrentThread();
        return;
    }

    const driveverse::DriveVerseGame& game = state.game;
    const int activeVehicle = game.player().activeVehicleIndex;
    bool nearCar = false;
    bool nearLift = false;
    constexpr float kEnterDistanceSquared = 4.5f * 4.5f;
    constexpr float kLiftDistanceSquared = 18.0f * 18.0f;
    for (const driveverse::VehicleInstance& vehicle : game.vehicles()) {
        const driveverse::Vec3 delta = vehicle.position - game.player().position;
        const float distanceSquared = delta.x * delta.x + delta.z * delta.z;
        if (activeVehicle < 0 && distanceSquared <= kEnterDistanceSquared) nearCar = true;
        if (activeVehicle < 0 && vehicle.offeringLift &&
            distanceSquared <= kLiftDistanceSquared) nearLift = true;
    }

    int speedKmh = 0;
    int fuelPercent = 0;
    std::string gear = "G1";
    bool lightsOn = false;
    if (activeVehicle >= 0 && static_cast<size_t>(activeVehicle) < game.vehicles().size()) {
        const driveverse::VehicleInstance& vehicle = game.vehicles()[static_cast<size_t>(activeVehicle)];
        speedKmh = static_cast<int>(std::lround(std::abs(vehicle.speedKmh)));
        fuelPercent = static_cast<int>(std::lround(vehicle.fuelPercent));
        gear = vehicle.isReversing ? "R" : "G" + std::to_string(vehicle.currentGear);
        lightsOn = vehicle.headlightsOn;
    }

    std::string primary;
    std::string secondary;
    std::string tertiary;
    const uint32_t page = std::min(state.phoneUi.page, 3u);
    if (page == 0 && !game.stockMarket().empty()) {
        const size_t tickerIndex = state.phoneUi.selectedTicker % game.stockMarket().size();
        const driveverse::StockTicker& ticker = game.stockMarket()[tickerIndex];
        primary = ticker.symbol + "  " + std::to_string(tickerIndex + 1) + "/" +
                  std::to_string(game.stockMarket().size());
        secondary = "PRICE INR " + std::to_string(ticker.currentPrice);
        tertiary = "SHARES OWNED " + std::to_string(ticker.sharesOwned);
    } else if (page == 1) {
        primary = "CASH INR " + std::to_string(static_cast<long long>(game.economy().cashInr));
        secondary = "LOAN INR " + std::to_string(static_cast<long long>(game.economy().loanBalanceInr));
        tertiary = "INTEREST 9.5 PERCENT";
    } else {
        const int selected = page == 2 && activeVehicle >= 0
            ? activeVehicle : state.phoneUi.selectedVehicleIndex;
        if (selected >= 0 && static_cast<size_t>(selected) < game.vehicleCatalog().size()) {
            const driveverse::VehicleSpec& spec = game.vehicleCatalog()[static_cast<size_t>(selected)];
            primary = spec.displayName;
            secondary = page == 2 ? (game.vehicles()[static_cast<size_t>(selected)].rtoRegistered
                ? "REGISTRATION ACTIVE" : "NOT REGISTERED") : "SELECT A VEHICLE";
            tertiary = "CAR " + std::to_string(selected + 1) + "/" +
                       std::to_string(game.vehicleCatalog().size());
        }
    }

    auto javaString = [&](const std::string& value) {
        return env->NewStringUTF(value.c_str());
    };
    jstring javaGear = javaString(gear);
    jstring javaPrimary = javaString(primary);
    jstring javaSecondary = javaString(secondary);
    jstring javaTertiary = javaString(tertiary);
    jstring javaStatus = javaString(state.phoneUi.status);
    const jlong cash = static_cast<jlong>(std::max(0.0, game.economy().cashInr));
    env->CallVoidMethod(activity, updateMethod,
                        activeVehicle >= 0 ? JNI_TRUE : JNI_FALSE,
                        static_cast<jint>(speedKmh), static_cast<jint>(fuelPercent),
                        static_cast<jfloat>(state.steeringAngleDegrees), javaGear, cash,
                        static_cast<jfloat>(state.fps), static_cast<jint>(state.renderer.lastFrameDrawCalls()), static_cast<jint>(state.renderer.lastFrameTriangles()),
                        nearCar ? JNI_TRUE : JNI_FALSE,
                        nearLift ? JNI_TRUE : JNI_FALSE,
                        lightsOn ? JNI_TRUE : JNI_FALSE,
                        state.phoneUi.open ? JNI_TRUE : JNI_FALSE,
                        static_cast<jint>(page), javaPrimary, javaSecondary,
                        javaTertiary, javaStatus);
    env->DeleteLocalRef(javaGear);
    env->DeleteLocalRef(javaPrimary);
    env->DeleteLocalRef(javaSecondary);
    env->DeleteLocalRef(javaTertiary);
    env->DeleteLocalRef(javaStatus);
    env->DeleteLocalRef(activity);
    if (attached) vm->DetachCurrentThread();
}

int32_t handleInputEvent(android_app* app, AInputEvent* event) {
    auto* state = static_cast<EngineAppState*>(app->userData);
    if (!state) return 0;
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_DOWN &&
            AKeyEvent_getRepeatCount(event) == 0 &&
            AKeyEvent_getKeyCode(event) == AKEYCODE_O) {
            state->renderer.toggleOcclusionCulling();
            return 1;
        }
        return 0;
    }
    if (!state || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
        return 0;
    }

    const int32_t encodedAction = AMotionEvent_getAction(event);
    const int32_t action = encodedAction & AMOTION_EVENT_ACTION_MASK;
    if (action == AMOTION_EVENT_ACTION_CANCEL) {
        state->joystickPointerId = -1;
        state->steeringPointerId = -1;
        state->steeringTargetDegrees = 0.0f;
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
        if (state->game.player().activeVehicleIndex >= 0) {
            state->input.moveRight = state->steeringAngleDegrees / 135.0f;
            state->input.moveForward = state->brakePointerId >= 0 ? -1.0f :
                                       state->gasPointerId >= 0 ? 1.0f : 0.0f;
        } else {
            state->input.moveRight = state->joystickX;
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
        } else if (nx < 0.28f && ny < 0.12f) {
            state->renderer.toggleOcclusionCulling();
            return 1;
        } else if (state->game.player().activeVehicleIndex >= 0 &&
                   nx < 0.31f && ny > 0.60f) {
            state->steeringPointerId = pointerId;
            setSteeringTarget(*state, nx);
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
            } else if (id == state->steeringPointerId) {
                const float nx = x / static_cast<float>(std::max(1, state->screenW));
                setSteeringTarget(*state, nx);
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
        if (pointerId == state->steeringPointerId) {
            state->steeringPointerId = -1;
            state->steeringTargetDegrees = 0.0f;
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
                if (state->renderer.initialize(app->window, app->activity->assetManager,
                                               state->game)) {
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

extern "C" JNIEXPORT jboolean JNICALL
Java_com_driveverse_vulkan_MainActivity_nativeAttach(JNIEnv* env, jobject activity) {
    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK) return JNI_FALSE;
    jclass activityClass = env->GetObjectClass(activity);
    if (activityClass == nullptr) return JNI_FALSE;
    jmethodID updateMethod = env->GetMethodID(activityClass, "updateHud",
        "(ZIIFLjava/lang/String;JFIIZZZZILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    env->DeleteLocalRef(activityClass);
    if (updateMethod == nullptr) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return JNI_FALSE;
    }

    jobject activityReference = env->NewGlobalRef(activity);
    if (activityReference == nullptr) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(gActivityMutex);
    if (gActivity != nullptr) env->DeleteGlobalRef(gActivity);
    gJavaVm = vm;
    gActivity = activityReference;
    gUpdateHudMethod = updateMethod;
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_driveverse_vulkan_MainActivity_nativeDetach(JNIEnv* env, jobject) {
    std::lock_guard<std::mutex> lock(gActivityMutex);
    if (gActivity != nullptr) env->DeleteGlobalRef(gActivity);
    gActivity = nullptr;
    gUpdateHudMethod = nullptr;
}

extern "C" JNIEXPORT void JNICALL
Java_com_driveverse_vulkan_MainActivity_nativeTouch(JNIEnv*, jobject, jint action,
                                                     jfloat x, jfloat y, jint pointerId) {
    std::lock_guard<std::mutex> lock(gHudTouchMutex);
    if (gHudTouchEvents.size() >= 128) gHudTouchEvents.pop_front();
    gHudTouchEvents.push_back({static_cast<int32_t>(action), x, y,
                               static_cast<int32_t>(pointerId)});
}

void android_main(struct android_app* app) {
    auto statePtr = std::make_unique<EngineAppState>();
    EngineAppState& state = *statePtr;
        state.physics.initialize(state.game);
    app->userData = &state;
    app->onAppCmd = handleAppCmd;
    app->onInputEvent = handleInputEvent;

    auto prevTime = std::chrono::steady_clock::now();
    auto nextHudUpdate = prevTime;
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
                state.physics.shutdown();
                return;
            }
        }

        if (state.active) {
            drainHudTouchEvents(state);
            auto now = std::chrono::steady_clock::now();
            const double rawDt = std::chrono::duration<double>(now - prevTime).count();
            prevTime = now;
            const float dt = static_cast<float>(std::clamp(rawDt, 0.001, 0.05));
            const float frameRate = static_cast<float>(1.0 / std::max(0.001, rawDt));
            state.fps = state.fps > 0.0f ? state.fps * 0.90f + frameRate * 0.10f : frameRate;
            elapsed += dt;
            if (state.game.player().activeVehicleIndex < 0) {
                state.steeringTargetDegrees = 0.0f;
            }
            state.steeringAngleDegrees = driveverse::lerpf(
                state.steeringAngleDegrees, state.steeringTargetDegrees, dt * 10.0f);
            updateHudMovement(state);

            const driveverse::HandIKPhase handIKBefore = state.game.player().handIK.phase;
            state.game.update(dt, state.input);
            state.physics.step(state.game, dt);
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
            state.audio.setPoliceSiren(state.game.police().sirenAudioIntensity,
                                       state.game.police().sirenAudioWail);
            // Reset one-shot touch triggers after frame step
            state.input.interactEnterExit = false;
            state.input.triggerHandIKDoor = false;
            state.input.toggleLights = false;
            state.input.cycleCamera = false;
            state.input.askForLift = false;
            state.input.lookDeltaX = 0.0f;
            state.input.lookDeltaY = 0.0f;

            if (now >= nextHudUpdate) {
                publishHudState(state);
                nextHudUpdate = now + std::chrono::milliseconds(33);
            }
            state.renderer.prepareFrameAssets(state.game);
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
