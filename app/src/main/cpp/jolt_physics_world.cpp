#include "jolt_physics_world.h"

#include <algorithm>
#include <cmath>

#ifdef DRIVEVERSE_USE_JOLT
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/EActivation.h>

namespace driveverse { namespace { bool sampleWaterSurface(const Vec3& pos, float& outWaterY) { if (pos.x >= 195.0f && pos.x <= 265.0f && std::fabs(pos.z) <= 220.0f && std::fabs(pos.z) > 9.5f) { outWaterY = -0.04f; return true; } if (pos.x >= -380.0f && pos.x <= -200.0f && std::fabs(pos.z) <= 30.0f && std::fabs(pos.z) > 8.5f) { outWaterY = -0.04f; return true; } if (pos.z > 395.0f && std::fabs(pos.x) > 12.0f && pos.z < 580.0f) { outWaterY = -0.04f; return true; } if (pos.z > 2490.0f && pos.x > 80.0f && pos.x < 440.0f) { outWaterY = -0.04f; return true; } return false; } } // namespace

namespace {
namespace Layers {
static constexpr JPH::ObjectLayer NON_MOVING = 0;
static constexpr JPH::ObjectLayer MOVING = 1;
static constexpr JPH::ObjectLayer NUM_LAYERS = 2;
} // namespace Layers

namespace BroadPhaseLayers {
static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
static constexpr JPH::BroadPhaseLayer MOVING(1);
static constexpr JPH::uint NUM_LAYERS = 2;
} // namespace BroadPhaseLayers

class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer inObject1, JPH::ObjectLayer inObject2) const override {
        switch (inObject1) {
            case Layers::NON_MOVING: return inObject2 == Layers::MOVING;
            case Layers::MOVING: return true;
            default: return false;
        }
    }
};

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    BPLayerInterfaceImpl() {
        map_[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        map_[Layers::MOVING] = BroadPhaseLayers::MOVING;
    }
    JPH::uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override {
        return map_[inLayer];
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override {
        return static_cast<JPH::BroadPhaseLayer::Type>(inLayer) == 0 ? "NON_MOVING" : "MOVING";
    }
#endif
private:
    JPH::BroadPhaseLayer map_[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::BroadPhaseLayer inLayer2) const override {
        switch (inLayer1) {
            case Layers::NON_MOVING: return inLayer2 == BroadPhaseLayers::MOVING;
            case Layers::MOVING: return true;
            default: return false;
        }
    }
};
} // namespace

struct JoltPhysicsWorld::Impl {
    bool initialized = false;
    BPLayerInterfaceImpl bpLayerInterface;
    ObjectVsBroadPhaseLayerFilterImpl objVsBpFilter;
    ObjectLayerPairFilterImpl objLayerPairFilter;
    std::unique_ptr<JPH::TempAllocatorImpl> tempAllocator;
    std::unique_ptr<JPH::JobSystemThreadPool> jobSystem;
    std::unique_ptr<JPH::PhysicsSystem> physicsSystem;
    std::vector<JPH::BodyID> staticBodies; struct SolidAabb { float x = 0.0f; float z = 0.0f; float hx = 0.0f; float hz = 0.0f; float yawRad = 0.0f; float minY = 0.0f; float maxY = 0.0f; }; std::vector<SolidAabb> staticBoxes;
    std::vector<JPH::BodyID> vehicleBodies;
    std::vector<float> vehicleHalfHeights;
    JPH::BodyID playerBody; std::vector<float> suspOffset; std::vector<float> suspVel; std::vector<float> prevSpeedKmh;
    std::unique_ptr<JPH::CharacterVirtual> playerCharacter;
    std::vector<JPH::BodyID> npcBodies; std::vector<JPH::BodyID> debrisBodies; static constexpr size_t kMaxPooledDebrisBodies = 64;
    static constexpr float kHumanCapsuleHalfHeight = 0.55f;
    static constexpr float kHumanCapsuleRadius = 0.34f;
    static constexpr float kHumanCenterYOffset = 0.89f;
};

JoltPhysicsWorld::JoltPhysicsWorld() : impl_(std::make_unique<Impl>()) {}
JoltPhysicsWorld::~JoltPhysicsWorld() { shutdown(); }
bool JoltPhysicsWorld::isInitialized() const { return impl_ && impl_->initialized; }

void JoltPhysicsWorld::initialize(const DriveVerseGame& game) {
    if (impl_->initialized) return;

    JPH::RegisterDefaultAllocator();
    if (JPH::Factory::sInstance == nullptr) {
        JPH::Factory::sInstance = new JPH::Factory();
    }
    JPH::RegisterTypes();
    impl_->physicsSystem = std::make_unique<JPH::PhysicsSystem>();
    
    impl_->tempAllocator = std::make_unique<JPH::TempAllocatorImpl>(8 * 1024 * 1024);
    impl_->jobSystem = std::make_unique<JPH::JobSystemThreadPool>(
        JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 2);

    impl_->physicsSystem->Init(
        4096, 0, 4096, 4096,
        impl_->bpLayerInterface, impl_->objVsBpFilter, impl_->objLayerPairFilter);
    impl_->physicsSystem->SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));

    JPH::BodyInterface& bi = impl_->physicsSystem->GetBodyInterface();

    // Static ground plane
    {
        JPH::BoxShapeSettings floorShape(JPH::Vec3(11200.0f, 1.0f, 11200.0f));
        JPH::BodyCreationSettings floorSettings(
            floorShape.Create().Get(), JPH::RVec3(0.0, -1.0, 0.0),
            JPH::Quat::sIdentity(), JPH::EMotionType::Static, Layers::NON_MOVING);
        floorSettings.mFriction = 0.75f;
        JPH::BodyID id = bi.CreateAndAddBody(floorSettings, JPH::EActivation::DontActivate);
        if (!id.IsInvalid()) impl_->staticBodies.push_back(id);
    }

    // Static building/landmark/wall colliders
    for (const StaticMesh& m : game.staticMeshes()) {
        if (m.name == "SouthTunnel_Arch" || m.name == "East_Tunnel_Entrance" || m.name == "PetrolStation_Canopy") continue;
        const bool isStructure = (m.kind == MeshKind::Building || m.kind == MeshKind::Landmark || m.kind == MeshKind::StadiumWall || m.kind == MeshKind::Cathedral || m.kind == MeshKind::VoxelTower || m.kind == MeshKind::PetrolStation || m.name.find("House") != std::string::npos || m.name.find("Village") != std::string::npos || m.name.find("Downtown") != std::string::npos || m.name.find("Wall") != std::string::npos || m.name.find("Building") != std::string::npos); if (!isStructure && m.name.find("Sidewalk_") != 0 && (m.scale.y < 0.6f || (m.position.y - m.scale.y * 0.5f) > 2.6f)) continue;
        if (m.name.find("Sidewalk_") != 0 && (m.kind == MeshKind::LightPole || (m.scale.x < 1.8f && m.scale.z < 1.8f))) continue;
        const bool solid =
            m.kind == MeshKind::Building || m.kind == MeshKind::Landmark ||
            m.kind == MeshKind::StadiumWall || m.kind == MeshKind::Cathedral ||
            m.kind == MeshKind::VoxelTower ||
            m.kind == MeshKind::PetrolStation || m.kind == MeshKind::CupmarkedStone ||
            m.kind == MeshKind::Aircraft || m.kind == MeshKind::LightPole ||
            m.kind == MeshKind::Goalpost || m.kind == MeshKind::ForestTree ||
            m.kind == MeshKind::Bridge || m.name.find("Sidewalk_") == 0;
        if (!solid) continue;
        float hx = std::max(0.25f, m.scale.x * 0.48f);
        const float hy = std::max(0.25f, m.scale.y * 0.50f);
        float hz = std::max(0.25f, m.scale.z * 0.48f);
        if (m.kind == MeshKind::ForestTree) {
            hx = std::min(hx, 3.5f);
            hz = std::min(hz, 3.5f);
        }
        if (hx > 150.0f || hz > 150.0f) continue;

        JPH::BoxShapeSettings shape(JPH::Vec3(hx, hy, hz));
        JPH::BodyCreationSettings bcs(
            shape.Create().Get(),
            JPH::RVec3(m.position.x, m.position.y, m.position.z),
            JPH::Quat::sRotation(JPH::Vec3::sAxisY(), m.yawRad),
            JPH::EMotionType::Static, Layers::NON_MOVING);
        bcs.mFriction = 0.6f;
        bcs.mRestitution = 0.2f; if (m.name.find("Sidewalk_") != 0 && m.kind != MeshKind::Bridge) { impl_->staticBoxes.push_back({m.position.x, m.position.z, hx, hz, m.yawRad, m.position.y - hy, m.position.y + hy}); }
        JPH::BodyID id = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
        if (!id.IsInvalid()) impl_->staticBodies.push_back(id);
    }

    // Dynamic rigid bodies for every vehicle
    const auto& catalog = game.vehicleCatalog();
    const auto& vehicles = game.vehicles();
    impl_->vehicleBodies.reserve(vehicles.size());
    impl_->vehicleHalfHeights.reserve(vehicles.size()); impl_->suspOffset.assign(vehicles.size(), 0.0f); impl_->suspVel.assign(vehicles.size(), 0.0f); impl_->prevSpeedKmh.assign(vehicles.size(), 0.0f);
    for (const VehicleInstance& v : vehicles) {
        Vec3 dims{1.9f, 1.5f, 4.4f};
        if (v.specIndex >= 0 && static_cast<size_t>(v.specIndex) < catalog.size()) {
            dims = (v.isTrafficAI && !v.isPlayerControlled && v.hasTrafficIdentity) ? v.trafficDimensions : catalog[static_cast<size_t>(v.specIndex)].dimensions;
        }
        const float hx = std::max(0.45f, dims.x * 0.46f);
        const float hy = std::max(0.45f, dims.y * 0.48f);
        const float hz = std::max(0.85f, dims.z * 0.46f);

        JPH::BoxShapeSettings shape(JPH::Vec3(hx, hy, hz));
        JPH::BodyCreationSettings bcs(
            shape.Create().Get(),
            JPH::RVec3(v.position.x, v.position.y + hy, v.position.z),
            JPH::Quat::sRotation(JPH::Vec3::sAxisY(), v.yawRad),
            JPH::EMotionType::Dynamic, Layers::MOVING);
        bcs.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
                           JPH::EAllowedDOFs::TranslationZ |
                           JPH::EAllowedDOFs::RotationY;
        bcs.mFriction = 0.55f;
        bcs.mRestitution = 0.22f;
        bcs.mLinearDamping = 0.30f;
        bcs.mAngularDamping = 1.8f;
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bcs.mMassPropertiesOverride.mMass = std::clamp(dims.x * dims.y * dims.z * 95.0f, 350.0f, 9000.0f);
        bcs.mMotionQuality = JPH::EMotionQuality::LinearCast;

        JPH::BodyID id = bi.CreateAndAddBody(bcs, JPH::EActivation::Activate);
        impl_->vehicleBodies.push_back(id);
        impl_->vehicleHalfHeights.push_back(hy);
    }
    // Dynamic human capsule for Lucia (player)
    {
        const PlayerState& p = game.player();
        JPH::CapsuleShapeSettings humanShape(Impl::kHumanCapsuleHalfHeight, Impl::kHumanCapsuleRadius);
        JPH::BodyCreationSettings bcs(
            humanShape.Create().Get(),
            JPH::RVec3(p.position.x, p.position.y + Impl::kHumanCenterYOffset, p.position.z),
            JPH::Quat::sRotation(JPH::Vec3::sAxisY(), p.yawRad),
            JPH::EMotionType::Dynamic, Layers::MOVING);
        bcs.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
                           JPH::EAllowedDOFs::TranslationZ |
                           JPH::EAllowedDOFs::RotationY;
        bcs.mFriction = 0.70f;
        bcs.mRestitution = 0.08f;
        bcs.mLinearDamping = 0.50f;
        bcs.mAngularDamping = 4.0f;
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bcs.mMassPropertiesOverride.mMass = 65.0f;
        impl_->playerBody = bi.CreateAndAddBody(bcs, JPH::EActivation::Activate);
    }
    JPH::CharacterVirtualSettings charSettings;
    charSettings.mShape = new JPH::CapsuleShape(
        Impl::kHumanCapsuleHalfHeight, Impl::kHumanCapsuleRadius);
    charSettings.mMaxSlopeAngle = JPH::DegreesToRadians(48.0f);
    charSettings.mMass = 65.0f;
    charSettings.mMaxStrength = 140.0f;
    charSettings.mEnhancedInternalEdgeRemoval = true;
    const PlayerState& ps = game.player();
    impl_->playerCharacter = std::make_unique<JPH::CharacterVirtual>(
        &charSettings,
        JPH::RVec3(ps.position.x, ps.position.y + Impl::kHumanCenterYOffset, ps.position.z),
        JPH::Quat::sIdentity(),
        0,
        impl_->physicsSystem.get());

    // Dynamic human capsules for walking NPCs
    const auto& npcs = game.npcs();
    impl_->npcBodies.reserve(npcs.size());
    for (const WalkingNPC& npc : npcs) {
        JPH::CapsuleShapeSettings npcShape(Impl::kHumanCapsuleHalfHeight, Impl::kHumanCapsuleRadius);
        JPH::BodyCreationSettings bcs(
            npcShape.Create().Get(),
            JPH::RVec3(npc.position.x, npc.position.y + Impl::kHumanCenterYOffset, npc.position.z),
            JPH::Quat::sRotation(JPH::Vec3::sAxisY(), npc.yawRad),
            JPH::EMotionType::Dynamic, Layers::MOVING);
        bcs.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
                           JPH::EAllowedDOFs::TranslationZ |
                           JPH::EAllowedDOFs::RotationY;
        bcs.mFriction = 0.70f;
        bcs.mRestitution = 0.08f;
        bcs.mLinearDamping = 0.50f;
        bcs.mAngularDamping = 4.0f;
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bcs.mMassPropertiesOverride.mMass = 70.0f;
        impl_->npcBodies.push_back(bi.CreateAndAddBody(bcs, JPH::EActivation::Activate));
    }
    impl_->debrisBodies.reserve(Impl::kMaxPooledDebrisBodies); JPH::BoxShapeSettings debrisShape(JPH::Vec3(0.42f, 0.32f, 0.42f)); JPH::ShapeRefC sharedDebrisShape = debrisShape.Create().Get(); for (size_t i = 0; i < Impl::kMaxPooledDebrisBodies; ++i) { JPH::BodyCreationSettings bcs(sharedDebrisShape, JPH::RVec3(0.0, -500.0, 0.0), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, Layers::MOVING); bcs.mFriction = 0.72f; bcs.mRestitution = 0.25f; bcs.mLinearDamping = 0.25f; bcs.mAngularDamping = 0.45f; bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia; bcs.mMassPropertiesOverride.mMass = 25.0f; impl_->debrisBodies.push_back(bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate)); }
    impl_->physicsSystem->OptimizeBroadPhase();
    impl_->initialized = true;
}

void JoltPhysicsWorld::step(DriveVerseGame& game, float dt) {
    if (!impl_->initialized || dt <= 0.0f) return;

    JPH::BodyInterface& bi = impl_->physicsSystem->GetBodyInterface();
    auto& vehicles = game.vehiclesMutable();
    const size_t count = std::min(vehicles.size(), impl_->vehicleBodies.size());

    std::vector<Vec3> intendedVel(count);
    for (size_t i = 0; i < count; ++i) {
        const JPH::BodyID id = impl_->vehicleBodies[i];
        if (id.IsInvalid()) continue;
        const VehicleInstance& v = vehicles[i];
        intendedVel[i] = v.velocity;
        if (!std::isfinite(v.position.x) || !std::isfinite(v.position.z) || !std::isfinite(v.yawRad)) continue;
        const bool moving = v.isPlayerControlled || std::hypot(v.velocity.x, v.velocity.z) > 0.25f;

        bi.SetPositionAndRotation(
            id,
            JPH::RVec3(v.position.x, v.position.y + impl_->vehicleHalfHeights[i], v.position.z),
            JPH::Quat::sRotation(JPH::Vec3::sAxisY(), v.yawRad),
            moving ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
        bi.SetLinearVelocity(id, JPH::Vec3(v.velocity.x, 0.0f, v.velocity.z));
    }
    const int activeIdx = game.player().activeVehicleIndex;
    const Vec3 playerIntendedVel = game.player().velocity;
    if (!impl_->playerBody.IsInvalid()) {
        const PlayerState& p = game.player();
        if (activeIdx < 0) {
            bi.SetPositionAndRotation(
                impl_->playerBody,
                JPH::RVec3(p.position.x, p.position.y + Impl::kHumanCenterYOffset, p.position.z),
                JPH::Quat::sRotation(JPH::Vec3::sAxisY(), p.yawRad),
                JPH::EActivation::Activate);
            bi.SetLinearVelocity(impl_->playerBody, JPH::Vec3(p.velocity.x, 0.0f, p.velocity.z));
        } else {
            bi.SetPositionAndRotation(
                impl_->playerBody,
                JPH::RVec3(p.position.x, 200.0f, p.position.z),
                JPH::Quat::sIdentity(),
                JPH::EActivation::DontActivate);
        }
    }

    auto& npcs = game.npcsMutable();
    const size_t npcCount = std::min(npcs.size(), impl_->npcBodies.size());
    for (size_t i = 0; i < npcCount; ++i) {
        const JPH::BodyID id = impl_->npcBodies[i];
        if (id.IsInvalid()) continue;
        const WalkingNPC& npc = npcs[i];
        bi.SetPositionAndRotation(
            id,
            JPH::RVec3(npc.position.x, npc.position.y + Impl::kHumanCenterYOffset, npc.position.z),
            JPH::Quat::sRotation(JPH::Vec3::sAxisY(), npc.yawRad),
            JPH::EActivation::Activate);
        bi.SetLinearVelocity(
            id,
            JPH::Vec3(std::sin(npc.yawRad) * npc.walkSpeed, 0.0f, std::cos(npc.yawRad) * npc.walkSpeed));
    }
    for (auto& d : game.debrisMutable()) { if (!d.isDust && !d.joltSpawned && !d.sleeping && d.joltPoolSlot >= 0 && static_cast<size_t>(d.joltPoolSlot) < impl_->debrisBodies.size()) { if (!std::isfinite(d.position.x)) continue; const JPH::BodyID id = impl_->debrisBodies[static_cast<size_t>(d.joltPoolSlot)]; if (id.IsInvalid()) continue; bi.SetPositionAndRotation(id, JPH::RVec3(d.position.x, d.position.y, d.position.z), JPH::Quat::sIdentity(), JPH::EActivation::Activate); bi.SetLinearVelocity(id, JPH::Vec3(d.velocity.x, d.velocity.y, d.velocity.z)); bi.SetAngularVelocity(id, JPH::Vec3(0.0f, d.spinRate, 0.0f)); d.joltSpawned = true; } }
    const float clampedDt = std::clamp(dt, 0.001f, 0.033f); static float sWaterElapsed = 0.0f; sWaterElapsed += clampedDt; const float elapsed = sWaterElapsed;
    impl_->physicsSystem->Update(clampedDt, 1, impl_->tempAllocator.get(), impl_->jobSystem.get());

    if (impl_->playerCharacter) {
        const PlayerState& p = game.player();
        if (activeIdx < 0) {
            const JPH::RVec3 curPos = impl_->playerCharacter->GetPosition();
            const float drift = std::hypot(
                static_cast<float>(curPos.GetX()) - p.position.x,
                static_cast<float>(curPos.GetZ()) - p.position.z);
            if (drift > 1.5f || curPos.GetY() > 100.0) {
                impl_->playerCharacter->SetPosition(
                    JPH::RVec3(p.position.x, p.position.y + Impl::kHumanCenterYOffset, p.position.z));
            }
            impl_->playerCharacter->SetLinearVelocity(JPH::Vec3(p.velocity.x, -0.5f, p.velocity.z));
            JPH::CharacterVirtual::ExtendedUpdateSettings updateSettings;
            updateSettings.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.45f, 0.0f);
            updateSettings.mWalkStairsStepUp = JPH::Vec3(0.0f, 0.42f, 0.0f);
            impl_->playerCharacter->ExtendedUpdate(
                clampedDt,
                impl_->physicsSystem->GetGravity(),
                updateSettings,
                impl_->physicsSystem->GetDefaultBroadPhaseLayerFilter(Layers::MOVING),
                impl_->physicsSystem->GetDefaultLayerFilter(Layers::MOVING),
                {},
                {},
                *impl_->tempAllocator);
            const JPH::RVec3 cpos = impl_->playerCharacter->GetPosition();
            PlayerState& pm = game.playerMutable();
            pm.position.x = static_cast<float>(cpos.GetX());
            pm.position.z = static_cast<float>(cpos.GetZ());
            pm.position.y = std::max(0.0f, static_cast<float>(cpos.GetY()) - Impl::kHumanCenterYOffset); const float groundY = worldGroundHeight(pm.position); float humanWaterY = -100.0f; if (sampleWaterSurface(pm.position, humanWaterY) && pm.position.y < humanWaterY + 0.35f) { const float depth = std::clamp(humanWaterY + 0.35f - pm.position.y, 0.0f, 1.5f); const float drag = std::exp(-clampedDt * (2.6f + depth * 3.5f)); pm.velocity.x *= drag; pm.velocity.z *= drag; const float waveBob = std::sin(elapsed * 2.4f + pm.position.x * 0.12f) * 0.06f; const float targetY = humanWaterY - 0.18f + waveBob; if (pm.position.y < targetY) { pm.position.y = std::min(targetY, pm.position.y + (targetY - pm.position.y) * std::min(1.0f, clampedDt * 6.0f)); if (pm.velocity.y < 0.0f) pm.velocity.y = 0.0f; } } const float dyGround = groundY - pm.position.y; if (dyGround > 0.0f && dyGround <= 0.40f) { pm.position.y = groundY; if (pm.velocity.y < 0.0f) pm.velocity.y = 0.0f; } else if (pm.position.y < groundY) { pm.position.y = groundY; if (pm.velocity.y < 0.0f) pm.velocity.y = 0.0f; } else if (dyGround < -0.02f) { pm.velocity.y = std::max(pm.velocity.y - 9.81f * clampedDt, -25.0f); pm.position.y = std::max(groundY, pm.position.y + pm.velocity.y * clampedDt); if (pm.position.y <= groundY + 0.01f) pm.velocity.y = 0.0f; } const float humanRadius = 0.38f; const auto& catRef = game.vehicleCatalog(); for (size_t vi = 0; vi < vehicles.size(); ++vi) { const VehicleInstance& v = vehicles[vi]; Vec3 dims{1.9f, 1.5f, 4.4f}; if (v.specIndex >= 0 && static_cast<size_t>(v.specIndex) < catRef.size()) { dims = (v.isTrafficAI && !v.isPlayerControlled && v.hasTrafficIdentity) ? v.trafficDimensions : catRef[static_cast<size_t>(v.specIndex)].dimensions; } if (pm.position.y > v.position.y + dims.y + 0.4f || pm.position.y + 1.75f < v.position.y) continue; const float hx = std::max(0.45f, dims.x * 0.48f); const float hz = std::max(0.85f, dims.z * 0.48f); const float dx = pm.position.x - v.position.x; const float dz = pm.position.z - v.position.z; const float cosY = std::cos(v.yawRad); const float sinY = std::sin(v.yawRad); const float lx = dx * cosY - dz * sinY; const float lz = dx * sinY + dz * cosY; const float limX = hx + humanRadius; const float limZ = hz + humanRadius; if (std::fabs(lx) < limX && std::fabs(lz) < limZ) { const float penX = limX - std::fabs(lx); const float penZ = limZ - std::fabs(lz); float nLx = 0.0f; float nLz = 0.0f; float push = 0.0f; if (penX < penZ) { nLx = (lx >= 0.0f) ? 1.0f : -1.0f; push = penX; } else { nLz = (lz >= 0.0f) ? 1.0f : -1.0f; push = penZ; } const float wNx = nLx * cosY + nLz * sinY; const float wNz = -nLx * sinY + nLz * cosY; pm.position.x += wNx * push; pm.position.z += wNz * push; if (std::fabs(v.speedKmh) > 8.0f) { const float speedMs = std::fabs(v.speedKmh) / 3.6f; const float kb = std::clamp(speedMs * 0.85f, 3.0f, 18.0f); pm.velocity.x = wNx * kb + v.velocity.x * 0.45f; pm.velocity.z = wNz * kb + v.velocity.z * 0.45f; pm.velocity.y = std::max(pm.velocity.y, std::clamp(speedMs * 0.25f, 1.8f, 5.5f)); pm.fallTimer = std::max(pm.fallTimer, 1.2f); } } } for (const auto& b : impl_->staticBoxes) { if (pm.position.y > b.maxY + 0.1f || pm.position.y + 1.70f < b.minY) continue; const float dx = pm.position.x - b.x; const float dz = pm.position.z - b.z; const float maxR = b.hx + b.hz + humanRadius + 1.0f; if (std::fabs(dx) > maxR || std::fabs(dz) > maxR) continue; const float cosY = std::cos(b.yawRad); const float sinY = std::sin(b.yawRad); const float lx = dx * cosY - dz * sinY; const float lz = dx * sinY + dz * cosY; const float limX = b.hx + humanRadius; const float limZ = b.hz + humanRadius; if (std::fabs(lx) < limX && std::fabs(lz) < limZ) { const float penX = limX - std::fabs(lx); const float penZ = limZ - std::fabs(lz); float nLx = 0.0f; float nLz = 0.0f; float push = 0.0f; if (penX < penZ) { nLx = (lx >= 0.0f) ? 1.0f : -1.0f; push = penX; } else { nLz = (lz >= 0.0f) ? 1.0f : -1.0f; push = penZ; } const float wNx = nLx * cosY + nLz * sinY; const float wNz = -nLx * sinY + nLz * cosY; pm.position.x += wNx * push; pm.position.z += wNz * push; const float vDot = pm.velocity.x * wNx + pm.velocity.z * wNz; if (vDot < 0.0f) { pm.velocity.x -= wNx * vDot; pm.velocity.z -= wNz * vDot; } } }
        } else {
            impl_->playerCharacter->SetPosition(
                JPH::RVec3(p.position.x, 200.0f, p.position.z));
        }
    }

    for (size_t i = 0; i < count; ++i) {
        const JPH::BodyID id = impl_->vehicleBodies[i];
        if (id.IsInvalid()) continue;
        VehicleInstance& v = vehicles[i];

        float waterY = -100.0f; if (sampleWaterSurface(v.position, waterY) && v.position.y < waterY + 0.15f) { const float depth = std::clamp(waterY + 0.15f - v.position.y, 0.0f, 1.5f); const float drag = std::exp(-clampedDt * (2.2f + depth * 4.0f)); v.velocity.x *= drag; v.velocity.z *= drag; v.speedKmh *= drag; const float waveBob = std::sin(elapsed * 2.4f + v.position.x * 0.12f) * 0.06f; const float targetY = waterY + 0.02f + waveBob; v.position.y = v.position.y + (targetY - v.position.y) * std::min(1.0f, clampedDt * 5.0f); } const JPH::RVec3 pos = bi.GetCenterOfMassPosition(id);
        const JPH::Vec3 vel = bi.GetLinearVelocity(id);
        const float dx = vel.GetX() - intendedVel[i].x;
        const float dz = vel.GetZ() - intendedVel[i].z;
        const float impulse = std::hypot(dx, dz);

        if (impulse > 1.1f) {
            v.position.x = static_cast<float>(pos.GetX());
            v.position.z = static_cast<float>(pos.GetZ());
            v.velocity.x = vel.GetX();
            v.velocity.z = vel.GetZ();
            v.speedKmh = std::hypot(vel.GetX(), vel.GetZ()) * 3.6f;
            if (impulse > 2.6f) {
                const float sinY = std::sin(v.yawRad);
                const float cosY = std::cos(v.yawRad);
                const float dvx = vel.GetX() - intendedVel[i].x;
                const float dvz = vel.GetZ() - intendedVel[i].z;
                const Vec3 localImpactDir{
                    (-dvx * cosY + dvz * sinY) / std::max(impulse, 1e-4f),
                    0.0f,
                    (-dvx * sinY - dvz * cosY) / std::max(impulse, 1e-4f)
                };
                const float bounce = std::clamp(0.18f + impulse * 0.015f, 0.18f, 0.42f); v.velocity.x = vel.GetX() + dvx * bounce; v.velocity.z = vel.GetZ() + dvz * bounce; v.speedKmh = std::hypot(v.velocity.x, v.velocity.z) * 3.6f; const float lateral = std::clamp(localImpactDir.x / std::max(impulse, 0.01f), -1.0f, 1.0f); v.yawRad += lateral * (localImpactDir.z >= 0.0f ? 1.0f : -1.0f) * std::min(impulse * 0.008f, 0.12f); game.applyVehicleCrashDamage(i, localImpactDir, impulse * 1.15f);
                if (static_cast<int>(i) == activeIdx) {
                    game.playerMutable().jiggleVel += std::min(impulse * 0.85f, 12.0f);
                    if (i < impl_->suspVel.size()) impl_->suspVel[i] -= std::min(impulse * 0.04f, 0.18f);
                }
            }
            if (static_cast<int>(i) == activeIdx) {
                game.playerMutable().position.x = v.position.x;
                game.playerMutable().position.z = v.position.z;
            }
        } if (static_cast<int>(i) == activeIdx && i < impl_->suspOffset.size()) { const float jerk = (v.speedKmh - impl_->prevSpeedKmh[i]) / std::max(clampedDt, 0.001f); const float roadBump = std::sin(v.position.x * 0.45f + v.position.z * 0.45f) * std::min(std::fabs(v.speedKmh) * 0.004f, 0.09f); const float accelImpulse = std::clamp(-jerk * 0.0012f, -0.10f, 0.10f); impl_->suspVel[i] += (accelImpulse + roadBump - 48.0f * impl_->suspOffset[i] - 9.5f * impl_->suspVel[i]) * clampedDt; impl_->suspOffset[i] = std::clamp(impl_->suspOffset[i] + impl_->suspVel[i] * clampedDt, -0.14f, 0.16f); const float hC = worldGroundHeight({v.position.x, 0.0f, v.position.z}); const float sinY = std::sin(v.yawRad); const float cosY = std::cos(v.yawRad); const float hFL = worldGroundHeight({v.position.x - 0.96f * cosY + 1.40f * sinY, 0.0f, v.position.z + 0.96f * sinY + 1.40f * cosY}); const float hFR = worldGroundHeight({v.position.x + 0.96f * cosY + 1.40f * sinY, 0.0f, v.position.z - 0.96f * sinY + 1.40f * cosY}); const float hRL = worldGroundHeight({v.position.x - 0.96f * cosY - 1.40f * sinY, 0.0f, v.position.z + 0.96f * sinY - 1.40f * cosY}); const float hRR = worldGroundHeight({v.position.x + 0.96f * cosY - 1.40f * sinY, 0.0f, v.position.z - 0.96f * sinY - 1.40f * cosY}); const float wheelAvg = (hFL + hFR + hRL + hRR) * 0.25f; const float maxWheel = std::max(std::max(hFL, hFR), std::max(hRL, hRR)); const float baseGroundY = std::max(wheelAvg, std::max(hC + 0.04f, maxWheel - 0.16f)); v.position.y = std::max(baseGroundY, baseGroundY + impl_->suspOffset[i]); impl_->prevSpeedKmh[i] = v.speedKmh; }
    }

    if (activeIdx < 0 && !impl_->playerBody.IsInvalid()) {
        const JPH::RVec3 pos = bi.GetCenterOfMassPosition(impl_->playerBody);
        const JPH::Vec3 vel = bi.GetLinearVelocity(impl_->playerBody);
        auto& pm = game.playerMutable();
        const float disp = std::hypot(
            static_cast<float>(pos.GetX()) - pm.position.x,
            static_cast<float>(pos.GetZ()) - pm.position.z);
        if (disp > 0.02f) {
            pm.position.x = static_cast<float>(pos.GetX());
            pm.position.z = static_cast<float>(pos.GetZ());
        }
        const float impulse = std::hypot(
            vel.GetX() - playerIntendedVel.x,
            vel.GetZ() - playerIntendedVel.z);
        if (impulse > 3.5f) {
            pm.velocity.x = vel.GetX();
            pm.velocity.z = vel.GetZ();
            pm.fallTimer = std::max(pm.fallTimer, 1.5f);
                game.applyPlayerDamage(std::min(impulse * 4.5f, 35.0f));
        }
    }

    for (size_t i = 0; i < npcCount; ++i) {
        const JPH::BodyID id = impl_->npcBodies[i];
        if (id.IsInvalid()) continue;
        WalkingNPC& npc = npcs[i];
        const JPH::RVec3 pos = bi.GetCenterOfMassPosition(id);
        const float disp = std::hypot(
            static_cast<float>(pos.GetX()) - npc.position.x,
            static_cast<float>(pos.GetZ()) - npc.position.z);
        if (disp > 0.05f) {
            npc.position.x = static_cast<float>(pos.GetX());
            npc.position.z = static_cast<float>(pos.GetZ());
        }
    // Cylindrical Tree Trunk Collision (Vehicles + Human on foot)
    const auto& trees = game.trees();
    const auto& catalog = game.vehicleCatalog();
    for (size_t i = 0; i < vehicles.size(); ++i) {
        VehicleInstance& v = vehicles[i];
        const float vRadius = (v.specIndex >= 0 && static_cast<size_t>(v.specIndex) < catalog.size())
            ? std::max(catalog[static_cast<size_t>(v.specIndex)].dimensions.x,
                       catalog[static_cast<size_t>(v.specIndex)].dimensions.z) * 0.42f
            : 1.45f;
        for (const auto& tree : trees) {
            if (tree.species == 5 || tree.trunkRadius <= 0.0f) continue;
            const float dx = v.position.x - tree.position.x;
            const float dz = v.position.z - tree.position.z;
            if (std::fabs(dx) >= 8.0f || std::fabs(dz) >= 8.0f) continue;
            const float minDist = tree.trunkRadius + vRadius;
            const float distSq = dx * dx + dz * dz;
            if (distSq >= minDist * minDist) continue;
            const float dist = std::sqrt(distSq);
            const float nx = (dist > 1e-4f) ? (dx / dist) : 1.0f;
            const float nz = (dist > 1e-4f) ? (dz / dist) : 0.0f;
            const float push = minDist - dist;
            v.position.x += nx * push;
            v.position.z += nz * push;
            const float vDotN = v.velocity.x * nx + v.velocity.z * nz;
            if (vDotN < 0.0f) {
                const float impactImpulse = -vDotN;
                v.velocity.x -= 1.32f * vDotN * nx;
                v.velocity.z -= 1.32f * vDotN * nz;
                if (impactImpulse > 4.5f) {
                    const float cy = std::cos(-v.yawRad);
                    const float sy = std::sin(-v.yawRad);
                    const Vec3 localImpactDir{
                        -nx * cy + nz * sy,
                        0.0f,
                        -nx * sy - nz * cy
                    };
                    game.applyVehicleCrashDamage(i, localImpactDir, impactImpulse);
                }
            }
        }
    }
    if (activeIdx < 0) {
        PlayerState& pm = game.playerMutable();
        for (const auto& tree : trees) {
            if (tree.species == 5 || tree.trunkRadius <= 0.0f) continue;
            const float dx = pm.position.x - tree.position.x;
            const float dz = pm.position.z - tree.position.z;
            if (std::fabs(dx) >= 6.0f || std::fabs(dz) >= 6.0f) continue;
            const float minDist = tree.trunkRadius + 0.38f;
            const float distSq = dx * dx + dz * dz;
            if (distSq >= minDist * minDist) continue;
            const float dist = std::sqrt(distSq);
            const float nx = (dist > 1e-4f) ? (dx / dist) : 1.0f;
            const float nz = (dist > 1e-4f) ? (dz / dist) : 0.0f;
            pm.position.x = tree.position.x + nx * minDist;
            pm.position.z = tree.position.z + nz * minDist;
        }
    }
    } for (auto& d : game.debrisMutable()) { if (d.joltSpawned && d.joltPoolSlot >= 0 && static_cast<size_t>(d.joltPoolSlot) < impl_->debrisBodies.size()) { const JPH::BodyID id = impl_->debrisBodies[static_cast<size_t>(d.joltPoolSlot)]; if (id.IsInvalid()) continue; if (d.sleeping || d.age >= d.lifetime - 0.1f) { bi.DeactivateBody(id); continue; } const JPH::RVec3 pos = bi.GetCenterOfMassPosition(id); const JPH::Vec3 vel = bi.GetLinearVelocity(id); d.position.x = static_cast<float>(pos.GetX()); d.position.y = static_cast<float>(pos.GetY()); d.position.z = static_cast<float>(pos.GetZ()); d.velocity.x = vel.GetX(); d.velocity.y = vel.GetY(); d.velocity.z = vel.GetZ(); if (std::hypot(vel.GetX(), vel.GetY(), vel.GetZ()) < game.destructionConfig().sleepSpeedThreshold && d.position.y < d.scale.y + 0.5f) { d.sleepTimer += clampedDt; if (d.sleepTimer >= 0.6f) { d.sleeping = true; bi.DeactivateBody(id); } } } }
}

void JoltPhysicsWorld::shutdown() {
    if (!impl_ || !impl_->initialized) return;
    JPH::BodyInterface& bi = impl_->physicsSystem->GetBodyInterface();
    for (JPH::BodyID id : impl_->vehicleBodies) {
        if (!id.IsInvalid()) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }
    for (JPH::BodyID id : impl_->staticBodies) {
        if (!id.IsInvalid()) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }
    if (!impl_->playerBody.IsInvalid()) {
        bi.RemoveBody(impl_->playerBody);
        bi.DestroyBody(impl_->playerBody);
        impl_->playerBody = JPH::BodyID();
    }
    for (JPH::BodyID id : impl_->npcBodies) {
        if (!id.IsInvalid()) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }
    impl_->npcBodies.clear(); for (JPH::BodyID id : impl_->debrisBodies) { if (!id.IsInvalid()) { bi.RemoveBody(id); bi.DestroyBody(id); } } impl_->debrisBodies.clear();
    impl_->vehicleBodies.clear();
    impl_->staticBodies.clear(); impl_->staticBoxes.clear();
    impl_->vehicleHalfHeights.clear();
    impl_->playerCharacter.reset();
    impl_->jobSystem.reset();
    impl_->tempAllocator.reset();
    impl_->physicsSystem.reset();
        JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
    impl_->initialized = false;
}

} // namespace driveverse

#else

namespace driveverse {
struct JoltPhysicsWorld::Impl { bool initialized = false; };
JoltPhysicsWorld::JoltPhysicsWorld() : impl_(std::make_unique<Impl>()) {}
JoltPhysicsWorld::~JoltPhysicsWorld() = default;
bool JoltPhysicsWorld::isInitialized() const { return false; }
void JoltPhysicsWorld::initialize(const DriveVerseGame&) {}
void JoltPhysicsWorld::step(DriveVerseGame&, float) {}
void JoltPhysicsWorld::shutdown() {}
} // namespace driveverse

#endif
