#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace driveverse {

// ============================================================================
// Core 3D Math (Header-only, zero external dependencies)
// ============================================================================
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
};

inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline float length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

inline Vec3 normalize(const Vec3& v) {
    float len = length(v);
    if (len < 1e-6f) return {0.0f, 1.0f, 0.0f};
    return v / len;
}

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * clampf(t, 0.0f, 1.0f);
}

inline Vec3 lerp3(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * clampf(t, 0.0f, 1.0f);
}

struct Mat4 {
    float m[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };

    static Mat4 identity() { return Mat4{}; }
    static Mat4 perspective(float fovYRad, float aspect, float zNear, float zFar);
    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up);
    static Mat4 translateRotateScale(const Vec3& pos, float yawRad, const Vec3& scale);
    Mat4 operator*(const Mat4& rhs) const;
};

// ============================================================================
// 4K Ultra Graphics & PBR Material System
// ============================================================================
enum class GraphicsPreset : uint8_t {
    Low,
    Medium,
    High,
    Ultra4K
};

struct GraphicsQualityConfig {
    GraphicsPreset preset = GraphicsPreset::Ultra4K;
    uint32_t textureResolution = 4096;      // 4K PBR albedo/normal/roughness maps
    uint32_t shadowMapResolution = 4096;    // 4K crisp cascaded shadow map
    uint32_t msaaSamples = 4;               // 4x MSAA anti-aliasing
    float maxAnisotropy = 16.0f;            // 16x anisotropic texture filtering
    float renderScale = 1.5f;               // High-DPI 4K supersampling
    bool clearcoatEnabled = true;           // Automotive dual-layer clearcoat
    bool proceduralMicroNormals4K = true;   // 4K world-space micro-detail normals
    bool atmosphericFogEnabled = true;
};

enum class DestructionMaterial : uint8_t {
    Concrete = 0,
    Glass = 1,
    Wood = 2,
    Stone = 3
};

enum class GlassState : uint8_t {
    Intact = 0,
    Cracked = 1,
    Shattered = 2
};

struct DestructionQualityConfig {
    GraphicsPreset preset = GraphicsPreset::High;
    uint32_t maxPhysicsDebris = 48;
    uint32_t maxDustParticles = 72;
    uint32_t voronoiCellsPerImpact = 14;
    float physicsLodDistance = 85.0f;
    float sleepSpeedThreshold = 0.28f;
    bool gpuDustEnabled = true;
};

enum class MaterialType4K : uint8_t {
    Asphalt4K = 0,
    GlassSkyscraper4K = 1,
    CarClearcoat4K = 2,
    TurfGrass4K = 3,
    CathedralStone4K = 4,
    VoxelBlock4K = 5,
    FoliageBark4K = 6,
    ChromeMetal4K = 7,
    RubberTire4K = 8,
    SkinFabric4K = 9,
    RiverWater4K = 10,
    Sand4K = 11
};

// ============================================================================
// Rendering Primitives & Lights
// ============================================================================
enum class MeshKind : uint8_t {
    Road,
    RoadLine,
    Building,
    PetrolStation,
    Landmark,
    Bridge,
    River,
    Ground,
    Sand,
    VoxelTower,
    Cathedral,
    StadiumWall,
    StadiumTurf,
    Goalpost,
    ForestTree,
    ForestGrassPatch,
    CupmarkedStone,
    RailwayTrack,
    Runway,
    Aircraft,
    VehicleBody,
    VehicleDoor,
    VehicleWheel,
    Character,
    ArmSegment,
    TrainCar,
    Football,
    LightPole
};

struct StaticMesh {
    uint32_t id = 0;
    std::string name;
    std::string zone;
    MeshKind kind = MeshKind::Building;
    MaterialType4K materialType = MaterialType4K::GlassSkyscraper4K;
    Vec3 position;
    Vec3 scale{1.0f, 1.0f, 1.0f};
    float yawRad = 0.0f;
    Vec3 albedo{0.7f, 0.7f, 0.7f};
    float roughness = 0.6f;
    float metallic = 0.1f;
    float windStrength = 0.0f;
    std::string assetFile;
    bool assetModelInstance = false;
    bool isGablePrism = false;
    float integrity = 100.0f;
    bool collapsing = false;
    float collapseProgress = 0.0f;
    float originalHeight = 0.0f;
    DestructionMaterial destructionMaterial = DestructionMaterial::Concrete;
    GlassState glassState = GlassState::Intact;
    float crackLevel = 0.0f;
    std::array<float, 3> structuralTiers{{100.0f, 100.0f, 100.0f}};
};

struct DebrisChunk {
    Vec3 position;
    Vec3 velocity;
    Vec3 scale{0.7f, 0.7f, 0.7f};
    Vec3 albedo{0.36f, 0.42f, 0.50f};
    float yawRad = 0.0f;
    float spinRate = 3.0f;
    float age = 0.0f;
    float lifetime = 9.0f;
    bool isDust = false;
    bool isGlass = false;
    DestructionMaterial material = DestructionMaterial::Concrete;
    float roughness = 0.90f;
    float metallic = 0.05f;
    float massKg = 25.0f;
    int joltPoolSlot = -1;
    bool joltSpawned = false;
    bool sleeping = false;
    float sleepTimer = 0.0f;
};

struct PointLight {
    std::string label;
    Vec3 position;
    Vec3 color{1.0f, 0.92f, 0.78f};
    float intensity = 10.0f;
    float radius = 35.0f;
    bool activeAtNightOnly = true;
};

struct RenderBoxInstance {
    RenderBoxInstance() = default;
    RenderBoxInstance(Vec3 positionValue, Vec3 scaleValue, float yawValue, Vec3 albedoValue,
                      float roughnessValue, float metallicValue, float emissiveValue,
                      float windStrengthValue, MaterialType4K materialTypeValue,
                      float clearcoatValue, bool assetOverlayValue = false,
                      bool assetModelInstanceValue = false)
        : position(positionValue), scale(scaleValue), yawRad(yawValue), albedo(albedoValue),
          roughness(roughnessValue), metallic(metallicValue), emissive(emissiveValue),
          windStrength(windStrengthValue), materialType(materialTypeValue),
          clearcoat(clearcoatValue), assetOverlay(assetOverlayValue),
          assetModelInstance(assetModelInstanceValue) {}

    Vec3 position;
    Vec3 scale;
    float yawRad = 0.0f;
    Vec3 albedo;
    float roughness = 0.5f;
    float metallic = 0.1f;
    float emissive = 0.0f;
    float windStrength = 0.0f;
    MaterialType4K materialType = MaterialType4K::Asphalt4K;
    float clearcoat = 0.0f;
    std::string assetFile;
    bool assetOverlay = false;
    bool assetModelInstance = false;
    bool mainCharacter = false;
    bool vehicleProxy = false;
    bool isGablePrism = false;
};

// ============================================================================
// Vehicles, Automatic Transmission & 2-Bone Analytical Hand-IK Door System
// ============================================================================
enum class VehicleCategory : uint8_t {
    SupercarSports,
    SuvMpvPickup,
    CityTaxiBusBikeEmergency
};

enum class DoorMechanism : uint8_t {
    StandardHinged,
    ScissorUpward,      // Lamborghini Aventador
    SlidingRear,        // Toyota Alphard 2025
    CoachPneumatic,     // Laksana SR2 Coach Bus
    OpenSide,           // Indian Auto-Rickshaw
    NoneMotorcycle      // Kawasaki Ninja ZX-10R
};

enum class DriveSide : uint8_t {
    RHD,
    LHD,
    Center
};

enum class PaintFinish : uint8_t {
    Solid = 0,
    Metallic = 1,
    Pearl = 2,
    Gloss = 3
};

enum class VehicleBodyType : uint8_t {
    Hatchback,
    Sedan,
    SUV,
    MPV,
    Pickup,
    Coupe,
    Supercar,
    Taxi,
    Bus,
    AutoRickshaw,
    Motorcycle,
    Emergency
};

struct FactoryPaintOption {
    std::string name;
    std::string hexCode;
    Vec3 rgb{0.85f, 0.85f, 0.85f};
    PaintFinish finish = PaintFinish::Metallic;
    float roughness = 0.16f;
    float metallic = 0.72f;
    float clearcoat = 0.95f;
    float marketWeight = 1.0f;
};

struct TrafficVehicleProfile {
    std::string specId;
    std::string make;
    std::string model;
    std::string generation;
    int modelYear = 2022;
    VehicleBodyType bodyType = VehicleBodyType::Sedan;
    float lengthM = 4.50f;
    float widthM = 1.80f;
    float heightM = 1.48f;
    float wheelbaseM = 2.70f;
    float groundClearanceM = 0.16f;
    float wheelRadiusM = 0.34f;
    bool dimensionsEstimated = false;
    std::vector<FactoryPaintOption> factoryPaints;
};

struct VehicleSpec {
    std::string id;
    std::string displayName;
    std::string assetFile;
    VehicleCategory category = VehicleCategory::CityTaxiBusBikeEmergency;
    DoorMechanism doorMechanism = DoorMechanism::StandardHinged;
    DriveSide driveSide = DriveSide::RHD;
    float topSpeedKmh = 180.0f;
    int gearCount = 6;
    float shiftCutSeconds = 0.34f;
    float accelMps2 = 6.5f;
    float brakeMps2 = 12.0f;
    float idleRpm = 850.0f;
    float redlineRpm = 6800.0f;
    Vec3 dimensions{1.9f, 1.5f, 4.4f};
    Vec3 color{0.8f, 0.15f, 0.15f};
    int priceInr = 1200000;
    bool isPolice = false;
    bool isEmergency = false;
    bool isTaxi = false;
};

struct DoorState {
    float openAmount = 0.0f;
    float targetOpen = 0.0f;
    Vec3 localHingeOffset;
    Vec3 localHandleOffset;
    float maxAngleRad = 1.18f;
    bool isRightSide = true;
};

enum class HandIKPhase : uint8_t {
    Idle,
    ReachingHandle,
    MovingDoor,
    Retracting
};

struct TwoBoneIKResult {
    Vec3 shoulderPos;
    Vec3 elbowPos;
    Vec3 handPos;
    float reachError = 0.0f;
    bool targetReached = false;
};

struct HandIKController {
    HandIKPhase phase = HandIKPhase::Idle;
    int targetVehicleIndex = -1;
    int targetDoorIndex = 0;
    bool openingDoor = true;
    float phaseProgress = 0.0f;
    float upperArmLen = 0.34f;
    float forearmLen = 0.32f;
    TwoBoneIKResult currentPose;
};

struct VehicleInstance {
    int specIndex = 0;
    std::string plateNumber;
    bool rtoRegistered = false;
    Vec3 position;
    Vec3 velocity;
    float yawRad = 0.0f;
    float steerAngleRad = 0.0f;
    float wheelSpinRad = 0.0f;
    float speedKmh = 0.0f;

    int currentGear = 1;
    bool isReversing = false;
    float engineRpm = 850.0f;
    float shiftTimer = 0.0f;
    bool inShiftDip = false;
    float lastShiftSpeedDropKmh = 0.0f;

    bool headlightsOn = false;
    bool brakeLightsOn = false;
    bool hazardLightsOn = false;
    bool cabinLightOn = false;
    float fuelPercent = 85.0f;
    float health = 100.0f;

    std::array<DoorState, 5> doors;

    bool isPlayerControlled = false;
    bool isTrafficAI = true;
    int aiLaneIndex = 0;
    float aiTargetSpeedKmh = 45.0f;
    bool offeringLift = false;
    float dentFront = 0.0f;
    float dentRear = 0.0f;
    float dentLeft = 0.0f;
    float dentRight = 0.0f;
    float windshieldCrack = 0.0f;
    std::array<float, 4> wheelDamage{0.0f, 0.0f, 0.0f, 0.0f}; // 0=FL, 1=FR, 2=RL, 3=RR
float chassisDamage = 0.0f;
    bool isWrecked = false;
    float lastCrashImpulse = 0.0f;
    bool sirenActive = false;
    float sirenPhase = 0.0f;
    bool hasTrafficIdentity = false;
    Vec3 trafficDimensions{0.0f, 0.0f, 0.0f};
    float trafficWheelbaseM = 0.0f;
    float trafficGroundClearanceM = 0.0f;
    float trafficWheelRadiusM = 0.34f;
    Vec3 trafficPaintColor{1.0f, 1.0f, 1.0f};
    float trafficPaintRoughness = 0.16f;
    float trafficPaintMetallic = 0.72f;
    float trafficPaintClearcoat = 0.95f;
    PaintFinish trafficPaintFinish = PaintFinish::Metallic;
    std::string trafficPaintName;
    std::string trafficPaintHex;
};

// ============================================================================
// NPCs, Football 5v5, Train, Police, Economy & 130,000+ 10-Year Stock Market
// ============================================================================
struct WalkingNPC {
    uint32_t id = 0;
    std::string name;
    Vec3 position;
    float yawRad = 0.0f;
    float walkSpeed = 1.4f;
    float walkPhase = 0.0f;
    Vec3 patrolMin;
    Vec3 patrolMax;
    Vec3 shirtColor{0.2f, 0.5f, 0.8f};
    float health = 100.0f;
    float knockdownTimer = 0.0f;
    Vec3 velocity{0.0f, 0.0f, 0.0f};
};

struct FootballPlayer {
    std::string name;
    int team = 0;
    Vec3 position;
    Vec3 homePosition;
    float yawRad = 0.0f;
};

struct FootballMatchState {
    std::vector<FootballPlayer> actors;
    Vec3 ballPos{340.0f, 0.35f, -220.0f};
    Vec3 ballVel{4.0f, 0.0f, 2.5f};
    int scoreBlue = 0;
    int scoreRed = 0;
    float matchClockSec = 0.0f;
};

struct ExpressTrainState {
    std::string locomotive = "WAP-7 Express";
    Vec3 position{-600.0f, 1.8f, 420.0f};
    float speedMps = 28.0f;
    int coachCount = 6;
};

enum class PoliceAIState : uint8_t {
    Patrol,
    Investigate,
    Pursuit,
    Search,
    ReturnToPatrol,
    Arrest
};

enum class CrimeType : uint8_t {
    Speeding = 0,
    RecklessCollision = 1,
    PropertyDestruction = 2,
    AssaultNPC = 3,
    PoliceRamming = 4,
    EvadingArrest = 5
};

enum class OfficerAnimState : uint8_t {
    Idle,
    Walk,
    Run,
    Investigate,
    Radio,
    Arrest
};

struct PoliceDetectionConfig {
    float sightRange = 75.0f;
    float sightCosHalfFov = 0.35f;
    float nightSightMultiplier = 0.72f;
    float speedingThresholdKmh = 135.0f;
    float recklessImpactKmh = 42.0f;
    float wantedDecayDelaySec = 14.0f;
    float wantedDecayStepSec = 10.0f;
    float crimeEventCooldownSec = 3.5f;
    float radioCooldownSec = 4.0f;
    float minSpawnDist = 45.0f;
    float maxSpawnDist = 140.0f;
};

struct PoliceRadioMessage {
    std::string code;
    std::string text;
    float timestampSec = 0.0f;
    int wantedLevel = 0;
    int unitId = -1;
};

struct PoliceVehicleUnit {
    int unitId = 0;
    int vehicleIndex = -1;
    PoliceAIState state = PoliceAIState::Patrol;
    Vec3 homePos{0.0f, 0.0f, 0.0f};
    Vec3 targetPos{0.0f, 0.0f, 0.0f};
    Vec3 nextWaypoint{0.0f, 0.0f, 0.0f};
    Vec3 lastKnownPlayerPos{0.0f, 0.0f, 0.0f};
    Vec3 lastCheckPos{0.0f, 0.0f, 0.0f};
    float stateTimerSec = 0.0f;
    float stuckTimerSec = 0.0f;
    float recoveryTimerSec = 0.0f;
    float aiUpdateAccum = 0.0f;
    float flankSign = 1.0f;
    float followDistance = 11.0f;
    bool active = false;
    bool hasLineOfSight = false;
};

struct PoliceOfficer {
    int unitId = 0;
    PoliceAIState state = PoliceAIState::Patrol;
    OfficerAnimState animState = OfficerAnimState::Idle;
    Vec3 position{0.0f, 0.0f, 0.0f};
    Vec3 velocity{0.0f, 0.0f, 0.0f};
    Vec3 homePos{0.0f, 0.0f, 0.0f};
    Vec3 targetPos{0.0f, 0.0f, 0.0f};
    float yawRad = 0.0f;
    float walkCycle = 0.0f;
    float moveBlend = 0.0f;
    float stateTimerSec = 0.0f;
    float aiUpdateAccum = 0.0f;
    float health = 100.0f;
    float knockdownTimer = 0.0f;
    int assignedVehicleIndex = -1;
    bool inVehicle = false;
    bool flashlightOn = false;
    bool active = false;
    bool hasLineOfSight = false;
};

struct PoliceSystem {
    int wantedStars = 0;
    float crimeHeat = 0.0f;
    float chaseTimerSec = 0.0f;
    float timeSinceLastSeenSec = 0.0f;
    float wantedDecayAccumSec = 0.0f;
    float simulationClockSec = 0.0f;
    float sirenAudioIntensity = 0.0f;
    bool sirenAudioWail = false;
    bool playerArrested = false;
    int arrestCount = 0;
    int patrolVehicleIndex = -1;
    Vec3 lastKnownPlayerPos{0.0f, 0.0f, 0.0f};
    Vec3 lastKnownPlayerVel{0.0f, 0.0f, 0.0f};
    PoliceDetectionConfig config;
    std::array<float, 6> lastCrimeTimeByType{{-100.0f, -100.0f, -100.0f, -100.0f, -100.0f, -100.0f}};
    std::array<float, 8> lastRadioTimeByChannel{{-100.0f, -100.0f, -100.0f, -100.0f, -100.0f, -100.0f, -100.0f, -100.0f}};
    std::vector<PoliceVehicleUnit> vehicleUnits;
    std::vector<PoliceOfficer> officers;
    std::vector<PoliceRadioMessage> radioLog;
};

struct PetrolStationState {
    Vec3 stationPos{80.0f, 0.0f, 40.0f};
    float undergroundTankLiters = 18500.0f;
    float maxTankLiters = 25000.0f;
    bool tankerArrivedToday = false;
    int lastRefillDay = -1;
    bool attendantFueling = false;
    float nozzleAnimProgress = 0.0f;
};

struct StockTicker {
    std::string symbol;
    std::string companyName;
    float currentPrice = 100.0f;
    float openPrice = 100.0f;
    float volatility = 0.02f;
    int sharesOwned = 0;
    std::vector<float> tenYearDailyHistory;
};

struct BankLoanState {
    double cashInr = 2500000.0;
    double loanBalanceInr = 0.0;
    double annualInterestRate = 0.095;
    int registeredVehiclesCount = 0;
};

// ============================================================================
// Player & Input Controls
// ============================================================================
enum class CameraMode : uint8_t {
    ThirdPersonChase,
    FirstPersonCockpit,
    FreeOrbit,
    BusPassengerSeat
};

struct InputState {
    float moveForward = 0.0f;
    float moveRight = 0.0f;
    float lookDeltaX = 0.0f;
    float lookDeltaY = 0.0f;
    bool interactEnterExit = false;
    bool triggerHandIKDoor = false;
    bool toggleLights = false;
    bool cycleCamera = false;
    bool askForLift = false;
};

struct PlayerState {
    Vec3 position{12.0f, 0.0f, 12.0f};
    Vec3 velocity{0.0f, 0.0f, 0.0f};
    float yawRad = 0.0f;
    float cameraYawOffset = 0.0f;
    float cameraPitchRad = 0.25f;
    CameraMode cameraMode = CameraMode::ThirdPersonChase;
    int activeVehicleIndex = -1;
    HandIKController handIK;

    // GTA 5/6 Human Locomotion + Grounded Fall + Spring-Damper Jiggle
    float walkCycle = 0.0f;
    float moveBlend = 0.0f;
    float fallTimer = 0.0f;
    float fallProgress = 0.0f;
    float jigglePos = 0.0f;
    float jiggleVel = 0.0f;
    float health = 100.0f;
    float maxHealth = 100.0f;
    bool isDead = false;
    float respawnTimer = 0.0f;
};
struct SpatialCell {
                    int cx = 0;
                    int cz = 0;
                    Vec3 boundsMin{};
                    Vec3 boundsMax{};
                    std::vector<size_t> meshIndices;
                    };
struct ProceduralTreeInstance {
    Vec3 position{0.0f, 0.0f, 0.0f};
    float trunkRadius = 0.38f;
    float trunkHeight = 6.5f;
    float crownRadius = 3.2f;
    float yawRad = 0.0f;
    uint8_t species = 0; // 0=Pine, 1=Oak, 2=AutumnMaple, 3=CoastalPalm, 4=RoadsideBirch, 5=Bush
    uint32_t seed = 0;
};

// ============================================================================
// Main DriveVerse Game Engine
// ============================================================================
class DriveVerseGame {
public:
    DriveVerseGame();

    void initializeWorld();
    void update(float dt, const InputState& input);

    static TwoBoneIKResult solveTwoBoneHandIK(
        const Vec3& shoulder,
        const Vec3& target,
        const Vec3& poleHint,
        float upperLen,
        float lowerLen);

    Vec3 computeDoorHandleWorldPos(const VehicleInstance& veh, int doorIdx) const;
    bool triggerNearestDoorHandIK();
    bool enterOrExitNearestVehicle();
    bool selectVehicleForPlayer(int vehicleIndex);
    bool askForLift();
    bool refuelPlayerVehicle(float liters);
    bool registerVehicleAtRTO(int vehicleIndex);
    bool takeBankLoan(double amountInr);
    bool buyStock(size_t tickerIdx, int shares);
    bool sellStock(size_t tickerIdx, int shares);

    void setGraphicsPreset(GraphicsPreset preset);
    const GraphicsQualityConfig& graphicsConfig() const { return graphics_; }
    void setDestructionQuality(GraphicsPreset preset);
    const DestructionQualityConfig& destructionConfig() const { return destructionConfig_; }
    const std::vector<DebrisChunk>& debris() const { return debris_; }
    std::vector<DebrisChunk>& debrisMutable() { return debris_; }
    void generateVoronoiFracture(const Vec3& impactPos, DestructionMaterial material,
                                 int cellCount, float blastSpeed, bool heavyCollapse);
    void triggerImpactDamageOnMesh(size_t meshIndex, const Vec3& impactPos, float impactSpeedKmh);

    void buildRenderInstances(std::vector<RenderBoxInstance>& outBoxes) const;
                    void buildRenderInstances(std::vector<RenderBoxInstance>& out, const Vec3& cameraPos, const Mat4& viewProj) const;
                    size_t totalSpatialCells() const { return spatialCells_.size(); }
                    size_t visibleCellsLastFrame() const { return visibleCellsLastFrame_; }
                    size_t culledStaticMeshesLastFrame() const { return culledStaticMeshesLastFrame_; }
    void computeCameraMatrices(float aspect, Mat4& outView, Mat4& outProj, Vec3& outCamPos) const;

    const std::vector<VehicleSpec>& vehicleCatalog() const { return catalog_; }
    const std::vector<TrafficVehicleProfile>& trafficDatabase() const { return trafficDatabase_; }
    const TrafficVehicleProfile* findTrafficProfile(const std::string& specId) const;
    const std::vector<VehicleInstance>& vehicles() const { return vehicles_; }
    std::vector<VehicleInstance>& vehiclesMutable() { return vehicles_; }
    const std::vector<StaticMesh>& staticMeshes() const { return staticMeshes_; }
    const std::vector<ProceduralTreeInstance>& trees() const { return trees_; }
    const std::vector<PointLight>& lights() const { return lights_; }
    const std::vector<WalkingNPC>& npcs() const { return npcs_; }
    std::vector<WalkingNPC>& npcsMutable() { return npcs_; }
    const FootballMatchState& football() const { return football_; }
    const ExpressTrainState& train() const { return train_; }
    const PoliceSystem& police() const { return police_; }
    void reportCrime(CrimeType crime, const Vec3& location, float severityScale = 1.0f);
    void applyVehicleCrashDamage(size_t vehicleIndex, const Vec3& localImpactDir, float impulse);
    void applyPlayerDamage(float amount);
    std::string serializePoliceState() const;
    bool deserializePoliceState(const std::string& data);
    PoliceSystem& policeMutable() { return police_; }
    const PetrolStationState& petrolStation() const { return petrolStation_; }
    const std::vector<StockTicker>& stockMarket() const { return stockMarket_; }
    const BankLoanState& economy() const { return economy_; }
    const PlayerState& player() const { return player_; }
    PlayerState& playerMutable() { return player_; }

    size_t totalDynamicEntities() const;
    size_t totalStockHistoryDataPoints() const;
    float timeOfDayHours() const { return timeOfDayHours_; }
    int currentDay() const { return currentDay_; }
    void setTimeOfDayHours(float h) { timeOfDayHours_ = h; }

private:
    void buildVehicleCatalog();
    void buildTrafficVehicleDatabase();
    void buildStaticCityWorld();
               void rebuildSpatialCellGrid();     
    void buildLights();
    void spawnVehicles();
    void spawnNPCsAndFootball();
    void buildTenYearStockMarket();

    void stepVehicleTransmission(VehicleInstance& veh, float throttle, float dt);
    void stepVehiclesAndCollisions(float dt, const InputState& input);
    void damageBuildingAtImpact(StaticMesh& building, const Vec3& impactPos, float impactSpeedKmh);
    void stepDestructionAndDebris(float dt);
    void stepHandIKDoor(float dt);
    void stepNPCs(float dt);
    void stepFootball(float dt);
    void stepTrain(float dt);
    void stepPolice(float dt);
    void initializePolicePool();
    void broadcastPoliceRadio(int channel, const std::string& code, const std::string& text, int unitId);
    bool hasPoliceLineOfSight(const Vec3& from, const Vec3& to) const;
    Vec3 computeNextRoadWaypoint(const Vec3& from, const Vec3& goal) const;
    void stepPoliceVehicle(PoliceVehicleUnit& unit, float dt, bool isNight);
    void stepPoliceOfficer(PoliceOfficer& officer, float dt, bool isNight);
    void repositionInactivePoliceUnit(PoliceVehicleUnit& unit);
    void stepPetrolStationAndMorningTanker(float dt);
    void stepStockMarketTick(float dt);
    void updateChaseCamera(float dt);

    std::vector<VehicleSpec> catalog_;
    std::vector<TrafficVehicleProfile> trafficDatabase_;
    std::vector<VehicleInstance> vehicles_;
    std::vector<StaticMesh> staticMeshes_;
               std::vector<SpatialCell> spatialCells_;
               std::vector<size_t> globalMacroMeshIndices_;
               mutable size_t visibleCellsLastFrame_ = 0;
               mutable size_t culledStaticMeshesLastFrame_ = 0;     
    std::vector<DebrisChunk> debris_;
    std::vector<ProceduralTreeInstance> trees_;
    std::vector<PointLight> lights_;
    std::vector<WalkingNPC> npcs_;
    FootballMatchState football_;
    ExpressTrainState train_;
    PoliceSystem police_;
    PetrolStationState petrolStation_;
    std::vector<StockTicker> stockMarket_;
    BankLoanState economy_;
    PlayerState player_;
    GraphicsQualityConfig graphics_;
    DestructionQualityConfig destructionConfig_;
    uint32_t nextDebrisPoolCursor_ = 0;
    Vec3 chaseCameraPosition_;
    bool chaseCameraInitialized_ = false;

    float timeOfDayHours_ = 9.5f;
    int currentDay_ = 1;
    float stockTickAccum_ = 0.0f;
    uint64_t rngState_ = 0x5EED12349876ULL;

    float nextRand01();
};float worldGroundHeight(const Vec3& position);

}  // namespace driveverse
