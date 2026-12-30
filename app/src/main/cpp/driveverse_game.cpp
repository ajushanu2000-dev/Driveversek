#include "driveverse_game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <cstdint>
#include <unordered_map>

namespace driveverse {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kKmhToMps = 1.0f / 3.6f;
constexpr float kMpsToKmh = 3.6f;
constexpr float kWorldHalfExtent = 11200.0f; // 22.4 km x 22.4 km = 501.76 km^2 open world
struct FrustumPlanes6 { float p[6][4]{}; bool valid = false; };
FrustumPlanes6 extractFrustumPlanes6(const Mat4& vp) {
    FrustumPlanes6 f; if (std::fabs(vp.m[11]) <= 1e-4f && std::fabs(vp.m[14]) <= 1e-4f) return f; const float* m = vp.m;
    auto setP = [&](int i, float a, float b, float c, float d) { const float len = std::sqrt(a*a + b*b + c*c); if (len > 1e-6f) { f.p[i][0]=a/len; f.p[i][1]=b/len; f.p[i][2]=c/len; f.p[i][3]=d/len; } };
    setP(0, m[3]+m[0], m[7]+m[4], m[11]+m[8], m[15]+m[12]); setP(1, m[3]-m[0], m[7]-m[4], m[11]-m[8], m[15]-m[12]); setP(2, m[3]+m[1], m[7]+m[5], m[11]+m[9], m[15]+m[13]);
    setP(3, m[3]-m[1], m[7]-m[5], m[11]-m[9], m[15]-m[13]); setP(4, m[3]+m[2], m[7]+m[6], m[11]+m[10], m[15]+m[14]); setP(5, m[3]-m[2], m[7]-m[6], m[11]-m[10], m[15]-m[14]); f.valid = true; return f; }
bool isAabbInsideFrustum(const FrustumPlanes6& f, const Vec3& bmin, const Vec3& bmax) {
    constexpr float kPad = 2.0f; for (int i = 0; i < 6; ++i) { const float px = (f.p[i][0] >= 0.0f) ? (bmax.x + kPad) : (bmin.x - kPad); const float py = (f.p[i][1] >= 0.0f) ? (bmax.y + kPad) : (bmin.y - kPad); const float pz = (f.p[i][2] >= 0.0f) ? (bmax.z + kPad) : (bmin.z - kPad); if (f.p[i][0]*px + f.p[i][1]*py + f.p[i][2]*pz + f.p[i][3] < 0.0f) return false; } return true; }
}  // namespace
float worldGroundHeight(const Vec3& position) {
    // Cathedral & Minecraft City dirt plateau across the river
    if (position.x >= 285.0f && position.x <= 480.0f &&
        std::fabs(position.z) <= 140.0f && !(position.x > 475.0f && std::fabs(position.z) <= 10.0f)) { return 1.2f; } if (position.x >= 475.0f && position.x <= 550.0f && std::fabs(position.z) <= 10.0f) { return 1.20f - ((position.x - 475.0f) / 75.0f) * (1.20f - 0.01f); } if (position.x >= 261.0f && position.x <= 504.0f && std::fabs(position.z) <= 164.0f && !(std::fabs(position.z) <= 8.0f && position.x <= 285.0f)) { const float inL = clampf((position.x - 261.0f) / 24.0f, 0.0f, 1.0f); const float inR = clampf((504.0f - position.x) / 24.0f, 0.0f, 1.0f); const float inZ = clampf((164.0f - std::fabs(position.z)) / 24.0f, 0.0f, 1.0f); const float m = std::min({inL, inR, inZ}); const float s = m * m * (3.0f - 2.0f * m); return lerpf(-0.05f, 1.2f, s); }
    // Raised Dirt Bridge & ramps along z = 0 connecting Downtown to Cathedral/Minecraft City
    if (std::fabs(position.z) <= 8.0f) {
        if (position.x >= 175.0f && position.x < 195.0f) {
            return (position.x - 175.0f) * 0.1f;
        }
        if (position.x >= 195.0f && position.x <= 265.0f) return 2.0f;
        if (position.x > 265.0f && position.x <= 285.0f) {
            return 2.0f - (position.x - 265.0f) * 0.04f;
        }
    }
    // North Alpine Observatory elevated plateau with smooth drivable ramp from z = -2000 to -2200
    if (std::fabs(position.x) <= 520.0f && position.z <= -2000.0f && position.z >= -3320.0f) { const float ax = std::fabs(position.x); if (ax <= 26.0f) return 0.01f; const float corrT = clampf((ax - 26.0f) / 39.0f, 0.0f, 1.0f); const float corrM = corrT * corrT * (3.0f - 2.0f * corrT); const float oxT = (ax > 430.0f) ? clampf((520.0f - ax) / 90.0f, 0.0f, 1.0f) : 1.0f; const float oxM = oxT * oxT * (3.0f - 2.0f * oxT); const float ozT = (position.z < -3200.0f) ? clampf((position.z + 3320.0f) / 120.0f, 0.0f, 1.0f) : 1.0f; const float ozM = ozT * ozT * (3.0f - 2.0f * ozT); const float rz = (position.z > -2200.0f) ? clampf((-2000.0f - position.z) / 200.0f, 0.0f, 1.0f) : 1.0f; return lerpf(0.01f, -0.05f + 6.05f * rz * oxM * ozM, corrM); } if (position.z > 1.0e9f) {
        if (position.z <= -2200.0f && position.z >= -3200.0f) return 6.0f;
        if (position.z < -2000.0f && position.z > -2200.0f) {
            const float t = (-2000.0f - position.z) / 200.0f;
            return -0.05f + t * 6.05f;
        }
    }
    float villageH = -0.05f; const float vdx = position.x - 102.0f; const float vdz = position.z + 404.0f; const float vdist = std::sqrt(vdx * vdx + vdz * vdz); if (vdist <= 82.0f) return 4.6f; if (vdist < 152.0f) { const float vt = (152.0f - vdist) / 70.0f; const float vs = vt * vt * (3.0f - 2.0f * vt); villageH = -0.05f + vs * 4.65f; } float mountainH = 0.0f; if (position.z < -320.0f && position.z > -1400.0f) { const float zIn = std::min(1.0f, (-320.0f - position.z) / 140.0f); const float zOut = std::min(1.0f, (position.z + 1400.0f) / 180.0f); const float zMask = (zIn * zIn * (3.0f - 2.0f * zIn)) * (zOut * zOut * (3.0f - 2.0f * zOut)); const float hwyT = std::max(0.0f, std::min(1.0f, (std::fabs(position.x) - 110.0f) / 70.0f)); const float hwyMask = hwyT * hwyT * (3.0f - 2.0f * hwyT); const float vilT = std::max(0.0f, std::min(1.0f, (vdist - 92.0f) / 60.0f)); const float vilMask = vilT * vilT * (3.0f - 2.0f * vilT); const float r1 = 0.5f + 0.5f * std::sin(position.x * 0.0085f + 0.4f) * std::cos(position.z * 0.0072f - 0.3f); const float r2 = 0.5f + 0.5f * std::sin(position.x * 0.017f - position.z * 0.013f + 1.1f); const float r3 = 0.5f + 0.5f * std::cos(position.x * 0.031f + position.z * 0.027f); mountainH = (r1 * 0.58f + r2 * 0.28f + r3 * 0.14f) * 38.0f * zMask * hwyMask * vilMask; } const float h = std::max(villageH, -0.05f + mountainH); if (std::fabs(position.x) <= 212.0f && std::fabs(position.z) <= 212.0f) { const float nearestX = std::round(clampf(position.x, -160.0f, 160.0f) / 80.0f) * 80.0f; const float nearestZ = std::round(clampf(position.z, -160.0f, 160.0f) / 80.0f) * 80.0f; const float dx = std::fabs(position.x - nearestX); const float dz = std::fabs(position.z - nearestZ); if (dx > 8.15f && dz > 8.15f && (dx <= 12.35f || dz <= 12.35f)) { const float dEdge = std::min(dx, dz); const float rampT = clampf((dEdge - 8.15f) / (8.55f - 8.15f), 0.0f, 1.0f); const float curbHeight = lerpf(0.04f, 0.32f, rampT); return std::max(h, curbHeight); } } return h;
}
namespace {
bool isSolidWorldMesh(const StaticMesh& mesh) {
    if (mesh.collapseProgress > 0.70f) return false;
    if (mesh.scale.y < 0.6f) return false;
    if (mesh.position.y - mesh.scale.y * 0.5f > 2.6f) return false; 
    if (mesh.kind == MeshKind::LightPole || (mesh.scale.x < 1.8f && mesh.scale.z < 1.8f)) return false;
    if (mesh.name == "SouthTunnel_Arch" || mesh.name == "East_Tunnel_Entrance" ||
        mesh.name == "PetrolStation_Canopy") return false;
    return mesh.kind == MeshKind::Building || mesh.kind == MeshKind::Landmark ||
           mesh.kind == MeshKind::PetrolStation || mesh.kind == MeshKind::StadiumWall ||
           mesh.kind == MeshKind::Cathedral || mesh.kind == MeshKind::VoxelTower ||
           mesh.kind == MeshKind::CupmarkedStone || mesh.kind == MeshKind::Aircraft ||
           mesh.kind == MeshKind::LightPole || mesh.kind == MeshKind::Goalpost ||
           mesh.kind == MeshKind::ForestTree;
}

bool overlapsBuilding(const std::vector<StaticMesh>& meshes, const Vec3& position,
                      float halfWidth, float halfDepth) {
    for (const StaticMesh& mesh : meshes) {
        if (!isSolidWorldMesh(mesh)) continue;
        float mx = mesh.scale.x * 0.5f;
        float mz = mesh.scale.z * 0.5f;
        if (mesh.kind == MeshKind::ForestTree) {
            mx = std::min(mx, 3.5f);
            mz = std::min(mz, 3.5f);
        }
        if (std::fabs(position.x - mesh.position.x) < halfWidth + mx &&
            std::fabs(position.z - mesh.position.z) < halfDepth + mz) {
            return true;
        }
    }
    return false;
}

StaticMesh* findOverlappingBuilding(std::vector<StaticMesh>& meshes, const Vec3& position,
                                    float halfWidth, float halfDepth) {
    for (StaticMesh& mesh : meshes) {
        if (!isSolidWorldMesh(mesh)) continue;
        float mx = mesh.scale.x * 0.5f;
        float mz = mesh.scale.z * 0.5f;
        if (mesh.kind == MeshKind::ForestTree) {
            mx = std::min(mx, 3.5f);
            mz = std::min(mz, 3.5f);
        }
        if (std::fabs(position.x - mesh.position.x) < halfWidth + mx &&
            std::fabs(position.z - mesh.position.z) < halfDepth + mz) {
            return &mesh;
        }
    }
    return nullptr;
}
}  // namespace

// ============================================================================
// Mat4 Helpers (Vulkan clip space: Y flipped, Z in [0, 1])
// ============================================================================
Mat4 Mat4::perspective(float fovYRad, float aspect, float zNear, float zFar) {
    Mat4 r{};
    for (float& v : r.m) v = 0.0f;
    float f = 1.0f / std::tan(fovYRad * 0.5f);
    r.m[0] = f / std::max(aspect, 0.01f);
    r.m[5] = -f;  // Vulkan NDC Y-down
    r.m[10] = zFar / (zNear - zFar);
    r.m[11] = -1.0f;
    r.m[14] = (zFar * zNear) / (zNear - zFar);
    return r;
}

Mat4 Mat4::lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
    Vec3 f = normalize(center - eye);
    Vec3 s = normalize(cross(f, up));
    Vec3 u = cross(s, f);
    Mat4 r = Mat4::identity();
    r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;  r.m[12] = -dot(s, eye);
    r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;  r.m[13] = -dot(u, eye);
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot(f, eye);
    return r;
}

Mat4 Mat4::translateRotateScale(const Vec3& pos, float yawRad, const Vec3& scale) {
    float c = std::cos(yawRad);
    float s = std::sin(yawRad);
    Mat4 r = Mat4::identity();
    r.m[0] = c * scale.x;   r.m[4] = 0.0f;    r.m[8]  = s * scale.z;  r.m[12] = pos.x;
    r.m[1] = 0.0f;          r.m[5] = scale.y; r.m[9]  = 0.0f;         r.m[13] = pos.y;
    r.m[2] = -s * scale.x;  r.m[6] = 0.0f;    r.m[10] = c * scale.z;  r.m[14] = pos.z;
    return r;
}

Mat4 Mat4::operator*(const Mat4& rhs) const {
    Mat4 out{};
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += m[k * 4 + r] * rhs.m[c * 4 + k];
            }
            out.m[c * 4 + r] = sum;
        }
    }
    return out;
}

// ============================================================================
// DriveVerseGame Constructor & Initialization
// ============================================================================
DriveVerseGame::DriveVerseGame() {
    initializeWorld();
}

float DriveVerseGame::nextRand01() {
    rngState_ ^= rngState_ << 13;
    rngState_ ^= rngState_ >> 7;
    rngState_ ^= rngState_ << 17;
    return static_cast<float>((rngState_ & 0xFFFFFFULL)) / static_cast<float>(0x1000000ULL);
}

void DriveVerseGame::initializeWorld() {
    catalog_.clear();
    vehicles_.clear();
    staticMeshes_.clear();
    lights_.clear();
    npcs_.clear();
    stockMarket_.clear();
    player_.position = {0.0f, 0.0f, 0.0f};
    player_.yawRad = 0.0f;

    trafficDatabase_.clear();
    buildVehicleCatalog();
    buildTrafficVehicleDatabase();
    buildStaticCityWorld();
    buildLights();
    spawnVehicles();
    spawnNPCsAndFootball();
    initializePolicePool();
    buildTenYearStockMarket();
}

// ============================================================================
// All 33 Active Vehicles with Real-Life Top Speeds & Transmission Specs
// (Alfa Romeo 33 Stradale, Lotus Elise, BYD Song, 2015 Fortuner, 2016 Ciaz excluded)
// ============================================================================
void DriveVerseGame::buildVehicleCatalog() {
    auto add = [&](const char* id, const char* name, const char* asset,
                   VehicleCategory cat, DoorMechanism door, DriveSide side,
                   float topKmh, int gears, float shiftCut, float accel,
                   float redline, Vec3 dims, Vec3 col, int price,
                   bool police = false, bool emerg = false, bool taxi = false) {
        VehicleSpec s;
        s.id = id;
        s.displayName = name;
        s.assetFile = asset;
        s.category = cat;
        s.doorMechanism = door;
        s.driveSide = side;
        s.topSpeedKmh = topKmh;
        s.gearCount = gears;
        s.shiftCutSeconds = shiftCut;
        s.accelMps2 = accel;
        s.redlineRpm = redline;
        s.dimensions = dims;
        s.color = col;
        s.priceInr = price;
        s.isPolice = police;
        s.isEmergency = emerg;
        s.isTaxi = taxi;
        catalog_.push_back(s);
    };

    // Supercars & Sports (9)
    add("lamborghini_aventador", "Lamborghini Aventador", "lamborghini_aventador.glb",
        VehicleCategory::SupercarSports, DoorMechanism::ScissorUpward, DriveSide::LHD,
        350.0f, 7, 0.16f, 11.2f, 8500.0f, {2.03f, 1.14f, 4.78f}, {0.95f, 0.42f, 0.05f}, 50100000);
    add("ferrari_f40_lbwk", "Liberty Walk Ferrari F40", "lb_ferrari_f40.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::LHD,
        324.0f, 5, 0.18f, 10.1f, 7750.0f, {1.98f, 1.12f, 4.43f}, {0.86f, 0.08f, 0.08f}, 160000000);
    add("porsche_911_c4s", "Porsche 911 Carrera 4S", "toyota_altezza_trd.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::LHD,
        308.0f, 8, 0.16f, 9.8f, 7500.0f, {1.85f, 1.30f, 4.52f}, {0.78f, 0.80f, 0.83f}, 21000000);
    add("audi_r8_v10_plus", "Audi R8 V10 Plus", "lamborghini_aventador.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::LHD,
        330.0f, 7, 0.16f, 10.6f, 8700.0f, {1.94f, 1.24f, 4.43f}, {0.10f, 0.35f, 0.82f}, 27200000);
    add("audi_s5_cabriolet", "Audi S5 Cabriolet 2020", "audi_s5_cabriolet_2020.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::LHD,
        250.0f, 8, 0.22f, 8.2f, 6800.0f, {1.85f, 1.38f, 4.70f}, {0.15f, 0.17f, 0.22f}, 8500000);
    add("dodge_challenger_2015", "2015 Dodge Challenger", "dodge_challenger_lb.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::LHD,
        280.0f, 8, 0.22f, 8.9f, 6400.0f, {1.92f, 1.46f, 5.02f}, {0.22f, 0.22f, 0.26f}, 6800000);
    add("nissan_gtr_nismo", "Nissan GT-R NISMO", "nissan_gtr_patrol_2013.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::RHD,
        315.0f, 6, 0.16f, 10.8f, 7100.0f, {1.89f, 1.37f, 4.69f}, {0.92f, 0.92f, 0.94f}, 21200000);
    add("nissan_skyline_r34", "Nissan Skyline GT-R R34", "nissan_r34_ff.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::RHD,
        250.0f, 6, 0.20f, 8.6f, 8000.0f, {1.78f, 1.36f, 4.60f}, {0.08f, 0.24f, 0.78f}, 14500000);
    add("toyota_altezza_trd", "Toyota Altezza TRD", "toyota_altezza_trd.glb",
        VehicleCategory::SupercarSports, DoorMechanism::StandardHinged, DriveSide::RHD,
        235.0f, 6, 0.24f, 7.6f, 7800.0f, {1.72f, 1.41f, 4.40f}, {0.88f, 0.85f, 0.15f}, 3200000);

    // SUVs, MPVs & Pickups (10)
    add("mg_hector", "MG Hector", "mg_hector.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        195.0f, 6, 0.34f, 5.8f, 6000.0f, {1.84f, 1.76f, 4.70f}, {0.58f, 0.08f, 0.12f}, 1850000);
    add("maruti_ertiga", "Maruti Suzuki Ertiga", "suzuki_ertiga_2022.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        170.0f, 6, 0.36f, 5.2f, 6000.0f, {1.74f, 1.69f, 4.39f}, {0.82f, 0.83f, 0.86f}, 1150000);
    add("tata_safari_2021", "Tata Safari 2021", "tata_safari_2021.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        175.0f, 6, 0.36f, 5.6f, 5000.0f, {1.89f, 1.79f, 4.66f}, {0.10f, 0.19f, 0.42f}, 2150000);
    add("bmw_x7", "BMW X7", "bmw_x7_2019.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        250.0f, 8, 0.24f, 7.9f, 6500.0f, {2.00f, 1.84f, 5.18f}, {0.16f, 0.18f, 0.22f}, 13000000);
    add("mercedes_amg_g63", "Mercedes-AMG G 63", "toyota_hilux_2022.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        220.0f, 9, 0.22f, 8.4f, 6500.0f, {1.98f, 1.97f, 4.87f}, {0.12f, 0.12f, 0.14f}, 33000000);
    add("range_rover_sport", "Range Rover Sport", "range_rover_sport.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        250.0f, 8, 0.24f, 7.8f, 6500.0f, {2.05f, 1.82f, 4.95f}, {0.72f, 0.74f, 0.77f}, 16400000);
    add("toyota_alphard_2025", "Toyota Alphard 2025", "toyota_alphard_2025.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::SlidingRear, DriveSide::RHD,
        180.0f, 8, 0.34f, 5.9f, 6200.0f, {1.85f, 1.95f, 5.01f}, {0.94f, 0.94f, 0.96f}, 12200000);
    add("toyota_innova_zenix_2023", "Toyota Innova Zenix 2023", "toyota_innova_zenix_2023.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        180.0f, 6, 0.34f, 5.7f, 6000.0f, {1.85f, 1.79f, 4.76f}, {0.26f, 0.28f, 0.32f}, 2850000);
    add("toyota_hilux_2022", "Toyota Hilux 2022", "toyota_hilux_2022.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::RHD,
        180.0f, 6, 0.38f, 5.5f, 4800.0f, {1.86f, 1.82f, 5.33f}, {0.78f, 0.12f, 0.12f}, 3790000);
    add("toyota_tacoma_2024", "Toyota Tacoma 2024", "toyota_tacoma_2024.glb",
        VehicleCategory::SuvMpvPickup, DoorMechanism::StandardHinged, DriveSide::LHD,
        185.0f, 8, 0.35f, 6.2f, 6000.0f, {1.98f, 1.88f, 5.41f}, {0.20f, 0.44f, 0.56f}, 4500000);

    // City Cars, Taxis, Bus, Bike & Emergency (14)
    add("ford_mondeo_taxi", "Ford Mondeo City Taxi", "city_taxi.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::LHD,
        210.0f, 6, 0.34f, 6.1f, 6200.0f, {1.85f, 1.48f, 4.87f}, {0.96f, 0.78f, 0.08f}, 1600000, false, false, true);
    add("chevrolet_malibu_taxi", "Chevrolet Malibu Taxi", "malibu_taxi.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::LHD,
        210.0f, 6, 0.34f, 6.0f, 6200.0f, {1.85f, 1.46f, 4.93f}, {0.95f, 0.72f, 0.05f}, 1700000, false, false, true);
    add("indian_auto_rickshaw", "Indian Auto-Rickshaw", "autorikshaw_indian_tuktuk.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::OpenSide, DriveSide::RHD,
        65.0f, 4, 0.42f, 3.6f, 5500.0f, {1.30f, 1.71f, 2.635f}, {0.10f, 0.58f, 0.22f}, 240000, false, false, true);
    add("laksana_sr2_bus", "Laksana SR2 Coach Bus", "laksana_sr2_bus.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::CoachPneumatic, DriveSide::RHD,
        110.0f, 6, 0.48f, 3.2f, 2800.0f, {2.55f, 3.70f, 12.00f}, {0.14f, 0.38f, 0.74f}, 8500000);
    add("kawasaki_ninja_bike", "Kawasaki Ninja ZX-10R", "kawasaki_ninja_3d.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::NoneMotorcycle, DriveSide::Center,
        299.0f, 6, 0.16f, 11.5f, 14000.0f, {0.75f, 1.185f, 2.085f}, {0.18f, 0.80f, 0.18f}, 1679000);
    add("maruti_alto_800", "Maruti Alto 800", "tata_tiago.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        140.0f, 5, 0.38f, 4.4f, 6000.0f, {1.68f, 1.54f, 3.77f}, {0.88f, 0.89f, 0.91f}, 450000);
    add("tata_tiago", "Tata Tiago", "tata_tiago.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        150.0f, 5, 0.36f, 4.9f, 6000.0f, {1.68f, 1.54f, 3.77f}, {0.82f, 0.18f, 0.14f}, 680000);
    add("maruti_swift", "Maruti Suzuki Swift", "suzuki_swift_2022.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        165.0f, 5, 0.36f, 5.4f, 6200.0f, {1.73f, 1.53f, 3.85f}, {0.85f, 0.12f, 0.16f}, 820000);
    add("nissan_march_12sr", "Nissan March 12SR", "nissan_march_12sr.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        175.0f, 5, 0.34f, 5.7f, 6900.0f, {1.66f, 1.52f, 3.72f}, {0.75f, 0.77f, 0.80f}, 720000);
    add("toyota_corolla_2017", "Toyota Corolla 2017", "toyota_corolla_2017.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        195.0f, 6, 0.34f, 5.9f, 6400.0f, {1.77f, 1.47f, 4.62f}, {0.90f, 0.91f, 0.93f}, 1850000);
    add("nissan_gtr_patrol", "Nissan GT-R Patrol 2013", "nissan_gtr_patrol_2013.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        315.0f, 6, 0.16f, 10.6f, 7100.0f, {1.89f, 1.42f, 4.69f}, {0.10f, 0.14f, 0.24f}, 0, true);
    add("lexus_lfa_patrol", "Lexus LFA Patrol", "lexus_lfa_2012_patrol.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        325.0f, 6, 0.16f, 10.4f, 9000.0f, {1.90f, 1.24f, 4.50f}, {0.10f, 0.16f, 0.28f}, 0, true);
    add("shelby_gt500_patrol", "Ford Shelby GT500 Patrol", "ford_shelby_gt500_patrol.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::LHD,
        290.0f, 7, 0.18f, 9.9f, 7500.0f, {1.94f, 1.40f, 4.81f}, {0.09f, 0.13f, 0.22f}, 0, true);
    add("city_ambulance_108", "City Ambulance 108", "ambulance_shvan92.glb",
        VehicleCategory::CityTaxiBusBikeEmergency, DoorMechanism::StandardHinged, DriveSide::RHD,
        145.0f, 5, 0.40f, 4.6f, 4500.0f, {1.88f, 2.45f, 5.05f}, {0.96f, 0.96f, 0.98f}, 0, false, true);
}

const TrafficVehicleProfile* DriveVerseGame::findTrafficProfile(const std::string& specId) const {
    for (const auto& p : trafficDatabase_) {
        if (p.specId == specId) return &p;
    }
    return nullptr;
}

void DriveVerseGame::buildTrafficVehicleDatabase() {
    trafficDatabase_.clear();
    trafficDatabase_.reserve(33);
    auto mkPaint = [](const char* name, const char* hex, float r, float g, float b, PaintFinish finish, float weight) {
        FactoryPaintOption opt;
        opt.name = name;
        opt.hexCode = hex;
        opt.rgb = {r, g, b};
        opt.finish = finish;
        opt.marketWeight = weight;
        switch (finish) {
            case PaintFinish::Solid:    opt.roughness = 0.22f; opt.metallic = 0.05f; opt.clearcoat = 0.88f; break;
            case PaintFinish::Metallic: opt.roughness = 0.16f; opt.metallic = 0.72f; opt.clearcoat = 0.95f; break;
            case PaintFinish::Pearl:    opt.roughness = 0.14f; opt.metallic = 0.45f; opt.clearcoat = 1.00f; break;
            case PaintFinish::Gloss:    opt.roughness = 0.12f; opt.metallic = 0.18f; opt.clearcoat = 1.00f; break;
        }
        return opt;
    };
    auto addP = [&](const char* id, const char* make, const char* model, const char* gen, int year, VehicleBodyType body,
                    float len, float wid, float hgt, float wb, float gc, float wr, bool est,
                    std::vector<FactoryPaintOption> paints) {
        TrafficVehicleProfile p;
        p.specId = id; p.make = make; p.model = model; p.generation = gen; p.modelYear = year;
        p.bodyType = body; p.lengthM = len; p.widthM = wid; p.heightM = hgt;
        p.wheelbaseM = wb; p.groundClearanceM = gc; p.wheelRadiusM = wr;
        p.dimensionsEstimated = est; p.factoryPaints = std::move(paints);
        trafficDatabase_.push_back(std::move(p));
    };

    // 9 Sports & Supercars
    addP("lamborghini_aventador", "Lamborghini", "Aventador LP 700-4", "LB834", 2016, VehicleBodyType::Supercar, 4.780f, 2.030f, 1.136f, 2.700f, 0.100f, 0.35f, false, {
        mkPaint("Arancio Argos", "#E65C00", 0.90f, 0.36f, 0.00f, PaintFinish::Pearl, 1.8f),
        mkPaint("Giallo Orion", "#F2C500", 0.95f, 0.77f, 0.00f, PaintFinish::Pearl, 1.6f),
        mkPaint("Bianco Isis", "#F4F5F2", 0.96f, 0.96f, 0.95f, PaintFinish::Solid, 1.4f),
        mkPaint("Nero Aldebaran", "#111214", 0.07f, 0.07f, 0.08f, PaintFinish::Solid, 1.2f),
        mkPaint("Verde Ithaca", "#5BB318", 0.36f, 0.70f, 0.09f, PaintFinish::Pearl, 1.0f)
    });
    addP("ferrari_f40_lbwk", "Ferrari", "F40 LBWK", "F40 Widebody", 1992, VehicleBodyType::Supercar, 4.430f, 2.080f, 1.120f, 2.450f, 0.090f, 0.33f, true, {
        mkPaint("Rosso Corsa", "#CC1B1B", 0.80f, 0.11f, 0.11f, PaintFinish::Solid, 3.0f),
        mkPaint("Bianco Fuji", "#EAEBE6", 0.92f, 0.92f, 0.90f, PaintFinish::Pearl, 1.2f),
        mkPaint("Giallo Modena", "#F2CC19", 0.95f, 0.80f, 0.10f, PaintFinish::Solid, 0.9f),
        mkPaint("Nero Daytona", "#141416", 0.08f, 0.08f, 0.09f, PaintFinish::Metallic, 0.8f)
    });
    addP("porsche_911_c4s", "Porsche", "911 Carrera 4S", "992.1", 2021, VehicleBodyType::Coupe, 4.519f, 1.852f, 1.300f, 2.450f, 0.109f, 0.34f, false, {
        mkPaint("GT Silver Metallic", "#B0B5BA", 0.69f, 0.71f, 0.73f, PaintFinish::Metallic, 2.0f),
        mkPaint("Guards Red", "#C91C1C", 0.79f, 0.11f, 0.11f, PaintFinish::Gloss, 1.5f),
        mkPaint("Carrara White Metallic", "#F0F2F0", 0.94f, 0.95f, 0.94f, PaintFinish::Metallic, 1.8f),
        mkPaint("Gentian Blue Metallic", "#1D3B73", 0.11f, 0.23f, 0.45f, PaintFinish::Metallic, 1.4f),
        mkPaint("Jet Black Metallic", "#151619", 0.08f, 0.09f, 0.10f, PaintFinish::Metallic, 1.5f)
    });
    addP("audi_r8_v10_plus", "Audi", "R8 V10 Plus", "Type 4S", 2018, VehicleBodyType::Supercar, 4.426f, 1.940f, 1.240f, 2.650f, 0.105f, 0.34f, false, {
        mkPaint("Suzuka Grey Metallic", "#DCDEE0", 0.86f, 0.87f, 0.88f, PaintFinish::Metallic, 1.8f),
        mkPaint("Vegas Yellow", "#EAB308", 0.92f, 0.70f, 0.03f, PaintFinish::Solid, 1.4f),
        mkPaint("Tango Red Metallic", "#B81D24", 0.72f, 0.11f, 0.14f, PaintFinish::Metallic, 1.5f),
        mkPaint("Mythos Black Metallic", "#141517", 0.08f, 0.08f, 0.09f, PaintFinish::Metallic, 1.4f),
        mkPaint("Kemora Grey Metallic", "#5F6B7A", 0.37f, 0.42f, 0.48f, PaintFinish::Metallic, 1.3f)
    });
    addP("audi_s5_cabriolet", "Audi", "S5 Cabriolet", "B9", 2020, VehicleBodyType::Coupe, 4.692f, 1.846f, 1.382f, 2.765f, 0.120f, 0.33f, false, {
        mkPaint("Navarra Blue Metallic", "#1C355E", 0.11f, 0.21f, 0.37f, PaintFinish::Metallic, 1.8f),
        mkPaint("Glacier White Metallic", "#F1F3F5", 0.95f, 0.95f, 0.96f, PaintFinish::Metallic, 2.0f),
        mkPaint("Daytona Grey Pearl", "#4E5359", 0.31f, 0.33f, 0.35f, PaintFinish::Pearl, 1.8f),
        mkPaint("Tango Red Metallic", "#B81D24", 0.72f, 0.11f, 0.14f, PaintFinish::Metallic, 1.2f)
    });
    addP("dodge_challenger_2015", "Dodge", "Challenger SRT", "LA", 2015, VehicleBodyType::Coupe, 5.027f, 1.923f, 1.455f, 2.946f, 0.132f, 0.36f, false, {
        mkPaint("TorRed", "#C1121F", 0.76f, 0.07f, 0.12f, PaintFinish::Solid, 1.9f),
        mkPaint("Pitch Black", "#141414", 0.08f, 0.08f, 0.08f, PaintFinish::Solid, 2.0f),
        mkPaint("B5 Blue Pearl", "#1D4E89", 0.11f, 0.31f, 0.54f, PaintFinish::Pearl, 1.5f),
        mkPaint("Granite Crystal Metallic", "#53565A", 0.33f, 0.34f, 0.35f, PaintFinish::Metallic, 1.6f),
        mkPaint("White Knuckle", "#F2F2F0", 0.95f, 0.95f, 0.94f, PaintFinish::Solid, 1.4f)
    });
    addP("nissan_gtr_nismo", "Nissan", "GT-R NISMO", "R35", 2020, VehicleBodyType::Supercar, 4.690f, 1.895f, 1.370f, 2.780f, 0.110f, 0.35f, false, {
        mkPaint("Brilliant White Pearl", "#F0F1EE", 0.94f, 0.95f, 0.93f, PaintFinish::Pearl, 2.2f),
        mkPaint("Jet Black Pearl", "#141518", 0.08f, 0.08f, 0.09f, PaintFinish::Pearl, 1.6f),
        mkPaint("Ultimate Silver", "#A5AAB0", 0.65f, 0.67f, 0.69f, PaintFinish::Metallic, 1.5f),
        mkPaint("Vibrant Red", "#C21807", 0.76f, 0.09f, 0.03f, PaintFinish::Solid, 1.3f),
        mkPaint("Stealth Gray", "#666C73", 0.40f, 0.42f, 0.45f, PaintFinish::Solid, 1.4f)
    });
    addP("nissan_skyline_r34", "Nissan", "Skyline GT-R V-Spec", "BNR34", 1999, VehicleBodyType::Coupe, 4.600f, 1.785f, 1.360f, 2.665f, 0.125f, 0.32f, false, {
        mkPaint("Bayside Blue", "#1A4D8F", 0.10f, 0.30f, 0.56f, PaintFinish::Metallic, 2.6f),
        mkPaint("White", "#EEF0EC", 0.93f, 0.94f, 0.93f, PaintFinish::Solid, 1.5f),
        mkPaint("Sonic Silver", "#A8ADB3", 0.66f, 0.68f, 0.70f, PaintFinish::Metallic, 1.4f),
        mkPaint("Black Pearl", "#141517", 0.08f, 0.08f, 0.09f, PaintFinish::Pearl, 1.3f),
        mkPaint("Midnight Purple II", "#2F1B41", 0.18f, 0.11f, 0.25f, PaintFinish::Pearl, 1.0f)
    });
    addP("toyota_altezza_trd", "Toyota", "Altezza RS200 TRD", "XE10", 2001, VehicleBodyType::Sedan, 4.400f, 1.720f, 1.410f, 2.670f, 0.135f, 0.31f, true, {
        mkPaint("Super White II", "#F2F3EF", 0.95f, 0.95f, 0.94f, PaintFinish::Solid, 2.0f),
        mkPaint("Silver Metallic", "#B3B7BC", 0.70f, 0.72f, 0.74f, PaintFinish::Metallic, 2.0f),
        mkPaint("Dark Blue Mica", "#1D314F", 0.11f, 0.19f, 0.31f, PaintFinish::Pearl, 1.4f),
        mkPaint("Black", "#161719", 0.09f, 0.09f, 0.10f, PaintFinish::Solid, 1.4f),
        mkPaint("Super Red V", "#C1272D", 0.76f, 0.15f, 0.18f, PaintFinish::Solid, 1.0f)
    });

    // 10 SUVs, MPVs & Pickups
    addP("mg_hector", "MG", "Hector", "Facelift", 2023, VehicleBodyType::SUV, 4.699f, 1.835f, 1.760f, 2.750f, 0.192f, 0.36f, false, {
        mkPaint("Candy White", "#F4F5F2", 0.96f, 0.96f, 0.95f, PaintFinish::Solid, 2.6f),
        mkPaint("Glaze Red", "#A81C22", 0.66f, 0.11f, 0.13f, PaintFinish::Metallic, 1.4f),
        mkPaint("Aurora Silver", "#B8BDC2", 0.72f, 0.74f, 0.76f, PaintFinish::Metallic, 1.8f),
        mkPaint("Starry Black", "#16171A", 0.09f, 0.09f, 0.10f, PaintFinish::Metallic, 1.7f),
        mkPaint("Havana Grey", "#5E6368", 0.37f, 0.39f, 0.41f, PaintFinish::Metallic, 1.6f)
    });
    addP("maruti_ertiga", "Maruti Suzuki", "Ertiga", "2nd Gen Facelift", 2022, VehicleBodyType::MPV, 4.395f, 1.735f, 1.690f, 2.740f, 0.180f, 0.32f, false, {
        mkPaint("Pearl Arctic White", "#F3F4F0", 0.95f, 0.96f, 0.94f, PaintFinish::Pearl, 3.0f),
        mkPaint("Splendid Silver", "#BFC3C7", 0.75f, 0.76f, 0.78f, PaintFinish::Metallic, 2.0f),
        mkPaint("Magma Grey", "#595D62", 0.35f, 0.36f, 0.38f, PaintFinish::Metallic, 1.8f),
        mkPaint("Auburn Red", "#8B2428", 0.55f, 0.14f, 0.16f, PaintFinish::Metallic, 1.0f),
        mkPaint("Prime Oxford Blue", "#203D6E", 0.13f, 0.24f, 0.43f, PaintFinish::Metallic, 1.2f),
        mkPaint("Dignity Brown", "#4E3A2F", 0.31f, 0.23f, 0.18f, PaintFinish::Metallic, 0.9f),
        mkPaint("Bluish Black", "#151922", 0.08f, 0.10f, 0.13f, PaintFinish::Metallic, 1.1f)
    });
    addP("tata_safari_2021", "Tata", "Safari", "2nd Gen", 2021, VehicleBodyType::SUV, 4.661f, 1.894f, 1.786f, 2.741f, 0.205f, 0.37f, false, {
        mkPaint("Frost White", "#F2F3F0", 0.95f, 0.95f, 0.94f, PaintFinish::Solid, 2.5f),
        mkPaint("Daytona Grey", "#55595E", 0.33f, 0.35f, 0.37f, PaintFinish::Metallic, 2.1f),
        mkPaint("Royal Blue", "#1C3F7A", 0.11f, 0.25f, 0.48f, PaintFinish::Metallic, 1.5f),
        mkPaint("Stealth Black", "#131416", 0.07f, 0.08f, 0.09f, PaintFinish::Metallic, 1.8f),
        mkPaint("Supernova Copper", "#9E5130", 0.62f, 0.32f, 0.19f, PaintFinish::Metallic, 0.9f)
    });
    addP("bmw_x7", "BMW", "X7", "G07", 2023, VehicleBodyType::SUV, 5.181f, 2.000f, 1.835f, 3.105f, 0.221f, 0.39f, false, {
        mkPaint("Mineral White", "#F1F2EE", 0.95f, 0.95f, 0.93f, PaintFinish::Metallic, 2.2f),
        mkPaint("Black Sapphire", "#121316", 0.07f, 0.07f, 0.09f, PaintFinish::Metallic, 2.4f),
        mkPaint("Dravit Grey", "#4D5054", 0.30f, 0.31f, 0.33f, PaintFinish::Metallic, 1.6f),
        mkPaint("Tanzanite Blue", "#182848", 0.09f, 0.16f, 0.28f, PaintFinish::Metallic, 1.4f),
        mkPaint("Phytonic Blue", "#234975", 0.14f, 0.29f, 0.46f, PaintFinish::Metallic, 1.2f)
    });
    addP("mercedes_amg_g63", "Mercedes-AMG", "G 63", "W463A", 2022, VehicleBodyType::SUV, 4.873f, 1.984f, 1.966f, 2.890f, 0.241f, 0.39f, false, {
        mkPaint("Obsidian Black", "#111214", 0.07f, 0.07f, 0.08f, PaintFinish::Metallic, 2.8f),
        mkPaint("Opalite White", "#F2F3EF", 0.95f, 0.95f, 0.94f, PaintFinish::Metallic, 2.0f),
        mkPaint("Selenite Grey", "#5F6368", 0.37f, 0.39f, 0.41f, PaintFinish::Metallic, 1.6f),
        mkPaint("Emerald Green", "#163829", 0.09f, 0.22f, 0.16f, PaintFinish::Metallic, 1.2f),
        mkPaint("Rubellite Red", "#5E1622", 0.37f, 0.09f, 0.13f, PaintFinish::Metallic, 1.0f)
    });
    addP("range_rover_sport", "Land Rover", "Range Rover Sport", "L461", 2023, VehicleBodyType::SUV, 4.946f, 2.047f, 1.820f, 2.997f, 0.216f, 0.39f, false, {
        mkPaint("Fuji White", "#F4F5F2", 0.96f, 0.96f, 0.95f, PaintFinish::Solid, 2.3f),
        mkPaint("Santorini Black", "#121315", 0.07f, 0.07f, 0.08f, PaintFinish::Metallic, 2.2f),
        mkPaint("Carpathian Grey", "#494D52", 0.29f, 0.30f, 0.32f, PaintFinish::Metallic, 1.6f),
        mkPaint("Giola Green", "#334A42", 0.20f, 0.29f, 0.26f, PaintFinish::Metallic, 1.1f),
        mkPaint("Varesine Blue", "#23395B", 0.14f, 0.22f, 0.36f, PaintFinish::Metallic, 1.2f)
    });
    addP("toyota_alphard_2025", "Toyota", "Alphard", "AH40", 2025, VehicleBodyType::MPV, 4.995f, 1.850f, 1.935f, 3.000f, 0.160f, 0.35f, false, {
        mkPaint("Platinum White Pearl", "#F2F2ED", 0.95f, 0.95f, 0.93f, PaintFinish::Pearl, 3.0f),
        mkPaint("Black", "#121315", 0.07f, 0.07f, 0.08f, PaintFinish::Solid, 2.4f),
        mkPaint("Noble Grey", "#666B70", 0.40f, 0.42f, 0.44f, PaintFinish::Metallic, 1.3f),
        mkPaint("Elegant Gold", "#BFA882", 0.75f, 0.66f, 0.51f, PaintFinish::Metallic, 1.0f)
    });
    addP("toyota_innova_zenix_2023", "Toyota", "Innova Zenix", "AG10", 2023, VehicleBodyType::MPV, 4.755f, 1.850f, 1.795f, 2.850f, 0.185f, 0.35f, false, {
        mkPaint("Platinum White Pearl Mica", "#F2F2ED", 0.95f, 0.95f, 0.93f, PaintFinish::Pearl, 2.8f),
        mkPaint("Attitude Black Mica", "#141517", 0.08f, 0.08f, 0.09f, PaintFinish::Metallic, 2.0f),
        mkPaint("Silver Metallic", "#B7BCC1", 0.72f, 0.74f, 0.76f, PaintFinish::Metallic, 1.8f),
        mkPaint("Gray Metallic", "#5D6267", 0.36f, 0.38f, 0.40f, PaintFinish::Metallic, 1.6f),
        mkPaint("Dark Steel Mica", "#363E4A", 0.21f, 0.24f, 0.29f, PaintFinish::Metallic, 1.2f)
    });
    addP("toyota_hilux_2022", "Toyota", "Hilux", "AN120/130", 2022, VehicleBodyType::Pickup, 5.325f, 1.855f, 1.815f, 3.085f, 0.216f, 0.38f, false, {
        mkPaint("Emotional Red", "#B31922", 0.70f, 0.10f, 0.13f, PaintFinish::Metallic, 1.4f),
        mkPaint("White Pearl", "#F3F4F0", 0.95f, 0.96f, 0.94f, PaintFinish::Pearl, 2.8f),
        mkPaint("Attitude Black", "#141517", 0.08f, 0.08f, 0.09f, PaintFinish::Metallic, 1.8f),
        mkPaint("Silver Metallic", "#B8BDC2", 0.72f, 0.74f, 0.76f, PaintFinish::Metallic, 1.9f),
        mkPaint("Grey Metallic", "#585D63", 0.35f, 0.36f, 0.39f, PaintFinish::Metallic, 1.6f)
    });
    addP("toyota_tacoma_2024", "Toyota", "Tacoma", "N400", 2024, VehicleBodyType::Pickup, 5.385f, 1.979f, 1.872f, 3.350f, 0.240f, 0.39f, false, {
        mkPaint("Ice Cap White", "#F4F5F2", 0.96f, 0.96f, 0.95f, PaintFinish::Solid, 2.4f),
        mkPaint("Underground Grey", "#4D5156", 0.30f, 0.32f, 0.34f, PaintFinish::Solid, 1.8f),
        mkPaint("Celestial Silver", "#BFC4C9", 0.75f, 0.77f, 0.79f, PaintFinish::Metallic, 1.8f),
        mkPaint("Supersonic Red", "#C11B24", 0.76f, 0.11f, 0.14f, PaintFinish::Metallic, 1.3f),
        mkPaint("Terra", "#8C3B2B", 0.55f, 0.23f, 0.17f, PaintFinish::Solid, 1.0f)
    });

    // 14 City, Taxi, Bus, Bike & Emergency
    addP("ford_mondeo_taxi", "Ford", "Mondeo City Taxi", "CD391", 2019, VehicleBodyType::Taxi, 4.871f, 1.852f, 1.482f, 2.850f, 0.145f, 0.33f, false, {
        mkPaint("Taxi Yellow", "#F5C400", 0.96f, 0.77f, 0.00f, PaintFinish::Gloss, 3.0f),
        mkPaint("Signal Amber", "#E6A800", 0.90f, 0.66f, 0.00f, PaintFinish::Gloss, 1.0f)
    });
    addP("chevrolet_malibu_taxi", "Chevrolet", "Malibu Taxi", "V400", 2020, VehicleBodyType::Taxi, 4.933f, 1.854f, 1.466f, 2.829f, 0.140f, 0.33f, false, {
        mkPaint("Cab Yellow", "#F2B800", 0.95f, 0.72f, 0.00f, PaintFinish::Gloss, 3.0f),
        mkPaint("Warm Ochre", "#E0A500", 0.88f, 0.65f, 0.00f, PaintFinish::Solid, 1.0f)
    });
    addP("indian_auto_rickshaw", "Bajaj", "RE Auto-Rickshaw", "Compact 4S", 2022, VehicleBodyType::AutoRickshaw, 2.635f, 1.300f, 1.710f, 2.000f, 0.170f, 0.21f, true, {
        mkPaint("Eco Green & Yellow", "#1A9438", 0.10f, 0.58f, 0.22f, PaintFinish::Solid, 3.0f),
        mkPaint("Black & Yellow", "#1B1C1E", 0.11f, 0.11f, 0.12f, PaintFinish::Solid, 1.5f),
        mkPaint("CNG Green", "#1F8A4C", 0.12f, 0.54f, 0.30f, PaintFinish::Solid, 1.2f)
    });
    addP("laksana_sr2_bus", "Laksana", "Legacy SR2 Coach Bus", "HD Prime", 2021, VehicleBodyType::Bus, 12.000f, 2.500f, 3.700f, 6.000f, 0.250f, 0.50f, true, {
        mkPaint("Intercity Blue", "#2461BD", 0.14f, 0.38f, 0.74f, PaintFinish::Gloss, 2.0f),
        mkPaint("Fleet White", "#F0F2F5", 0.94f, 0.95f, 0.96f, PaintFinish::Solid, 1.8f),
        mkPaint("Express Red", "#C2272D", 0.76f, 0.15f, 0.18f, PaintFinish::Gloss, 1.2f)
    });
    addP("kawasaki_ninja_bike", "Kawasaki", "Ninja ZX-10R", "ZXT02L", 2022, VehicleBodyType::Motorcycle, 2.085f, 0.750f, 1.185f, 1.450f, 0.135f, 0.31f, false, {
        mkPaint("Lime Green", "#2ECC2E", 0.18f, 0.80f, 0.18f, PaintFinish::Gloss, 2.6f),
        mkPaint("Metallic Diablo Black", "#141517", 0.08f, 0.08f, 0.09f, PaintFinish::Metallic, 1.4f),
        mkPaint("Pearl Robotic White", "#EEF0F2", 0.93f, 0.94f, 0.95f, PaintFinish::Pearl, 1.1f)
    });
    addP("maruti_alto_800", "Maruti Suzuki", "Alto 800", "2nd Gen", 2021, VehicleBodyType::Hatchback, 3.445f, 1.515f, 1.475f, 2.360f, 0.160f, 0.27f, false, {
        mkPaint("Solid White", "#F5F6F3", 0.96f, 0.96f, 0.95f, PaintFinish::Solid, 3.2f),
        mkPaint("Silky Silver", "#C4C8CC", 0.77f, 0.78f, 0.80f, PaintFinish::Metallic, 2.2f),
        mkPaint("Granite Grey", "#5F6469", 0.37f, 0.39f, 0.41f, PaintFinish::Metallic, 1.8f),
        mkPaint("Uptown Red", "#B82026", 0.72f, 0.13f, 0.15f, PaintFinish::Solid, 1.2f),
        mkPaint("Cerulean Blue", "#2B6DA8", 0.17f, 0.43f, 0.66f, PaintFinish::Metallic, 1.1f),
        mkPaint("Mojito Green", "#5E9E35", 0.37f, 0.62f, 0.21f, PaintFinish::Metallic, 0.7f)
    });
    addP("tata_tiago", "Tata", "Tiago", "Facelift", 2022, VehicleBodyType::Hatchback, 3.765f, 1.677f, 1.535f, 2.400f, 0.170f, 0.29f, false, {
        mkPaint("Pristine White", "#F3F4F1", 0.95f, 0.96f, 0.95f, PaintFinish::Solid, 2.6f),
        mkPaint("Daytona Grey", "#555A5F", 0.33f, 0.35f, 0.37f, PaintFinish::Metallic, 2.0f),
        mkPaint("Flame Red", "#C9242B", 0.79f, 0.14f, 0.17f, PaintFinish::Metallic, 1.4f),
        mkPaint("Arizona Blue", "#1D4E89", 0.11f, 0.31f, 0.54f, PaintFinish::Metallic, 1.4f)
    });
    addP("maruti_swift", "Maruti Suzuki", "Swift", "3rd Gen", 2022, VehicleBodyType::Hatchback, 3.845f, 1.735f, 1.530f, 2.450f, 0.163f, 0.30f, false, {
        mkPaint("Pearl Arctic White", "#F3F4F0", 0.95f, 0.96f, 0.94f, PaintFinish::Pearl, 2.8f),
        mkPaint("Sizzling Red", "#C81E24", 0.78f, 0.12f, 0.14f, PaintFinish::Metallic, 1.8f),
        mkPaint("Splendid Silver", "#BFC3C7", 0.75f, 0.76f, 0.78f, PaintFinish::Metallic, 1.9f),
        mkPaint("Magma Grey", "#585D63", 0.35f, 0.36f, 0.39f, PaintFinish::Metallic, 1.7f),
        mkPaint("Luster Blue", "#1F4F8C", 0.12f, 0.31f, 0.55f, PaintFinish::Metallic, 1.3f)
    });
    addP("nissan_march_12sr", "Nissan", "March 12SR", "K12", 2008, VehicleBodyType::Hatchback, 3.725f, 1.660f, 1.525f, 2.430f, 0.135f, 0.29f, false, {
        mkPaint("White Pearl", "#F2F3EF", 0.95f, 0.95f, 0.94f, PaintFinish::Pearl, 2.2f),
        mkPaint("Brilliant Silver", "#C0C5CA", 0.75f, 0.77f, 0.79f, PaintFinish::Metallic, 2.0f),
        mkPaint("Super Black", "#141517", 0.08f, 0.08f, 0.09f, PaintFinish::Solid, 1.4f),
        mkPaint("Burning Red", "#B82026", 0.72f, 0.13f, 0.15f, PaintFinish::Solid, 1.2f),
        mkPaint("Pacific Blue", "#255B8C", 0.15f, 0.36f, 0.55f, PaintFinish::Metallic, 1.3f)
    });
    addP("toyota_corolla_2017", "Toyota", "Corolla", "E170", 2017, VehicleBodyType::Sedan, 4.620f, 1.775f, 1.455f, 2.700f, 0.150f, 0.32f, false, {
        mkPaint("Super White", "#F4F5F2", 0.96f, 0.96f, 0.95f, PaintFinish::Solid, 2.8f),
        mkPaint("Classic Silver", "#BCC1C6", 0.74f, 0.76f, 0.78f, PaintFinish::Metallic, 2.3f),
        mkPaint("Slate Metallic", "#5D646B", 0.36f, 0.39f, 0.42f, PaintFinish::Metallic, 1.8f),
        mkPaint("Black Sand Pearl", "#161719", 0.09f, 0.09f, 0.10f, PaintFinish::Pearl, 1.7f),
        mkPaint("Barcelona Red", "#A81E24", 0.66f, 0.12f, 0.14f, PaintFinish::Metallic, 1.2f)
    });
    addP("nissan_gtr_patrol", "Nissan", "GT-R Patrol", "R35 Police", 2013, VehicleBodyType::Emergency, 4.670f, 1.895f, 1.370f, 2.780f, 0.110f, 0.35f, false, {
        mkPaint("Patrol Navy & White", "#19243D", 0.10f, 0.14f, 0.24f, PaintFinish::Gloss, 1.0f)
    });
    addP("lexus_lfa_patrol", "Lexus", "LFA Patrol", "LFA10 Police", 2012, VehicleBodyType::Emergency, 4.505f, 1.895f, 1.220f, 2.605f, 0.110f, 0.34f, false, {
        mkPaint("Patrol Royal Blue", "#192947", 0.10f, 0.16f, 0.28f, PaintFinish::Gloss, 1.0f)
    });
    addP("shelby_gt500_patrol", "Ford", "Shelby GT500 Patrol", "S550 Police", 2020, VehicleBodyType::Emergency, 4.813f, 1.943f, 1.379f, 2.720f, 0.120f, 0.35f, false, {
        mkPaint("Interceptor Dark Blue", "#172138", 0.09f, 0.13f, 0.22f, PaintFinish::Gloss, 1.0f)
    });
    addP("city_ambulance_108", "Force", "Traveller 108 Ambulance", "Emergency Van", 2021, VehicleBodyType::Emergency, 5.050f, 1.880f, 2.450f, 3.050f, 0.180f, 0.38f, true, {
        mkPaint("Emergency White", "#F5F5FA", 0.96f, 0.96f, 0.98f, PaintFinish::Solid, 1.0f)
    });
}

// ============================================================================
// 323+ Static 3D World Meshes:
// 5x5 City Avenues + Road Lines, 15 Skyscrapers, 24/7 Petrol Station, Cafe,
// RTO, Rentals, Taxi/Auto Stands, NY Blvd, 1 km North Bridge, Minecraft City,
// Dirt Bridge + Grand Cathedral, Solid Football Stadium, South Tunnel + 4K
// Waving Forest + 6 Cupmarked Stones, Railway Track, Airport + Boeing C-17B
// ============================================================================
void DriveVerseGame::buildStaticCityWorld() {
    uint32_t nextId = 1;
    auto push = [&](const std::string& name, const std::string& zone, MeshKind kind,
                    Vec3 pos, Vec3 scale, Vec3 color, float rough = 0.7f,
                    float metal = 0.05f, float wind = 0.0f, float yaw = 0.0f,
                    const std::string& assetFile = "", bool assetModelInstance = false) {
        StaticMesh m;
        m.id = nextId++;
        m.name = name;
        m.zone = zone;
        m.kind = kind;
        switch (kind) {
            case MeshKind::Road:
            case MeshKind::Runway:
            case MeshKind::Bridge:
                m.materialType = MaterialType4K::Asphalt4K;
                break;
            case MeshKind::River:
                m.materialType = MaterialType4K::RiverWater4K;
                break;
            case MeshKind::Ground:
                m.materialType = MaterialType4K::Asphalt4K;
                break;
            case MeshKind::Sand:
                m.materialType = MaterialType4K::Sand4K;
                break;
            case MeshKind::Building:
            case MeshKind::Landmark:
            case MeshKind::StadiumWall:
                m.materialType = MaterialType4K::GlassSkyscraper4K;
                break;
            case MeshKind::PetrolStation:
                m.materialType = MaterialType4K::CarClearcoat4K;
                break;
            case MeshKind::StadiumTurf:
            case MeshKind::ForestGrassPatch:
                m.materialType = MaterialType4K::TurfGrass4K;
                break;
            case MeshKind::Cathedral:
            
                m.materialType = MaterialType4K::CathedralStone4K;
                break;
            case MeshKind::VoxelTower:
                case MeshKind::CupmarkedStone:
                m.materialType = MaterialType4K::VoxelBlock4K;
                break;
            case MeshKind::ForestTree:
                m.materialType = MaterialType4K::FoliageBark4K;
                break;
            default:
                m.materialType = MaterialType4K::ChromeMetal4K;
                break;
        }
        m.position = pos;
        m.scale = scale;
        m.yawRad = yaw;
        m.albedo = color;
        m.roughness = rough;
        m.metallic = metal;
        m.windStrength = wind;
        m.assetFile = assetFile;
        m.assetModelInstance = assetModelInstance;
        const bool isRoadSurface = (kind == MeshKind::Road && name.find("Sidewalk_") != 0 && name.find("IcyRoad_Curb_") != 0 && name.find("YellowLine_") != 0 && name.find("RoadPuddle_") != 0 && name.find("Ramp_") == std::string::npos);
        if (isRoadSurface && assetFile.empty()) {
            m.assetFile = "road_hd.glb";
            m.assetModelInstance = true;
        }
        
        if (kind == MeshKind::Cathedral || kind == MeshKind::CupmarkedStone) {
            m.destructionMaterial = DestructionMaterial::Stone;
        } else if (kind == MeshKind::ForestTree || name == "Main_Town_Diner" || name == "City_Market_Shops") {
            m.destructionMaterial = DestructionMaterial::Wood;
        } else {
            m.destructionMaterial = DestructionMaterial::Concrete;
        }
        staticMeshes_.push_back(m);
    };

    push("City_Continuous_Terrain", "Terrain", MeshKind::Ground,
       {0.0f, -0.85f, 0.0f}, {22400.0f, 1.60f, 22400.0f},
         {0.12f, 0.14f, 0.16f}, 0.82f, 0.12f);
    push("Vice_Ocean_Golden_Beach", "ViceBeachfront", MeshKind::Sand,
         {0.0f, -0.10f, 320.0f}, {360.0f, 0.12f, 150.0f},
         {0.78f, 0.61f, 0.34f}, 0.94f, 0.0f);
    push("Central_Park_Green", "Downtown", MeshKind::ForestGrassPatch,
         {0.0f, -0.045f, 0.0f}, {40.0f, 0.05f, 40.0f},
         {0.12f, 0.34f, 0.14f}, 0.92f, 0.0f);

    // 1. Wet 5x5 City Avenues with raised curbs, puddles, and dashed lane markings.
    for (int i = -2; i <= 2; ++i) {
        float coord = static_cast<float>(i) * 80.0f;
        const Vec3 roadColor{0.105f, 0.110f, 0.118f};
        push("Avenue_NS_" + std::to_string(i + 3), "Downtown", MeshKind::Road,
             {coord, 0.0f, 0.0f}, {16.0f, 0.08f, 420.0f},
             roadColor, 0.24f, 0.38f);
        push("Avenue_EW_" + std::to_string(i + 3), "Downtown", MeshKind::Road,
             {0.0f, 0.0f, coord}, {420.0f, 0.08f, 16.0f},
             roadColor, 0.24f, 0.38f);
        for (int side : {-1, 1}) {
            const float edge = static_cast<float>(side) * 10.4f;
            push("Sidewalk_NS_" + std::to_string(i + 3) + "_" + std::to_string(side),
                 "Downtown", MeshKind::Road,
                 {coord + edge, 0.16f, 0.0f}, {3.6f, 0.32f, 420.0f},
                 {0.66f, 0.68f, 0.72f}, 0.78f, 0.04f);
            push("Sidewalk_EW_" + std::to_string(i + 3) + "_" + std::to_string(side),
                 "Downtown", MeshKind::Road,
                 {0.0f, 0.16f, coord + edge}, {420.0f, 0.32f, 3.6f},
                 {0.66f, 0.68f, 0.72f}, 0.78f, 0.04f);
            const float curbEdge = static_cast<float>(side) * 8.4f;
            push("IcyRoad_Curb_NS_" + std::to_string(i + 3) + "_" +
                     std::to_string(side), "Downtown", MeshKind::Road,
                 {coord + curbEdge, 0.18f, 0.0f}, {0.55f, 0.36f, 420.0f},
                 {0.58f, 0.59f, 0.61f}, 0.84f, 0.02f);
            push("IcyRoad_Curb_EW_" + std::to_string(i + 3) + "_" +
                     std::to_string(side), "Downtown", MeshKind::Road,
                 {0.0f, 0.18f, coord + curbEdge}, {420.0f, 0.36f, 0.55f},
                 {0.58f, 0.59f, 0.61f}, 0.84f, 0.02f);
        }
        for (int seg = -3; seg <= 2; ++seg) {
            float posAlong = static_cast<float>(seg) * 65.0f + 32.0f;
            const Vec3 lineColor{0.98f, 0.84f, 0.18f};
            push("YellowLine_NS_" + std::to_string(i + 3) + "_" + std::to_string(seg + 3),
                 "Downtown", MeshKind::RoadLine,
                 {coord, 0.055f, posAlong}, {0.35f, 0.03f, 18.0f},
                 lineColor, 0.5f);
            push("YellowLine_EW_" + std::to_string(i + 3) + "_" + std::to_string(seg + 3),
                 "Downtown", MeshKind::RoadLine,
                 {posAlong, 0.055f, coord}, {18.0f, 0.03f, 0.35f},
                 lineColor, 0.5f);
        }
        for (int segment = 0; segment < 4; ++segment) {
            const float along = (static_cast<float>(segment) - 1.5f) * 82.0f;
            for (int side : {-1, 1}) {
                const float lane = static_cast<float>(side) * 4.4f;
                const std::string suffix = std::to_string(i + 3) + "_" +
                    std::to_string(segment + 1) + "_" + std::to_string(side);
                push("RoadPuddle_NS_" + suffix, "Downtown", MeshKind::Road,
                     {coord + lane, 0.052f, along}, {1.5f, 0.012f, 25.0f},
                     {0.14f, 0.28f, 0.42f}, 0.04f, 0.65f);
                push("RoadPuddle_EW_" + suffix, "Downtown", MeshKind::Road,
                     {along, 0.052f, coord + lane}, {25.0f, 0.012f, 1.5f},
                     {0.14f, 0.28f, 0.42f}, 0.04f, 0.65f);
            }
        }
    }

    const float plazaCenters[4] = {-120.0f, -40.0f, 40.0f, 120.0f};
    for (int px = 0; px < 4; ++px) {
        for (int pz = 0; pz < 4; ++pz) {
            if (px == 2 && pz == 1) continue;
            push("CityBlockPlaza_" + std::to_string(px) + "_" + std::to_string(pz),
                 "Downtown", MeshKind::Road,
                 {plazaCenters[px], 0.04f, plazaCenters[pz]}, {54.0f, 0.08f, 54.0f},
                 {0.34f, 0.36f, 0.40f}, 0.80f, 0.04f);
        }
    }

    // 2. Cleanly arranged Downtown Skyscrapers (strictly on block centers, zero road/landmark overlap)
    int skyIdx = 0;
    const float blockCenters[4] = {-120.0f, -40.0f, 40.0f, 120.0f};
    for (int bx = 0; bx < 4; ++bx) {
        for (int bz = 0; bz < 4; ++bz) {
            const float x = blockCenters[bx];
            const float z = blockCenters[bz];
            // Reserve inner blocks for Petrol Station, RTO, Diner/Market, Showroom, Taxi & Auto Stands
            const bool isLandmarkBlock =
                (bx == 1 && bz == 1) || (bx == 2 && bz == 1) ||
                (bx == 1 && bz == 2) || (bx == 2 && bz == 2) ||
                (bx == 1 && bz == 3) || (bx == 2 && bz == 3);
            if (isLandmarkBlock) continue;
            ++skyIdx;
            const float h = 38.0f + static_cast<float>((skyIdx * 19) % 56);
            // Multi-tier native C++ Vulkan 3D Curtain-Wall Skyscraper (lobby plinth + main tower + stepped crown + spire)
            const std::string bldAsset = "building_pack_" + std::to_string(((skyIdx - 1) % 6) + 1) + ".glb";
            push("Skyscraper_" + std::to_string(skyIdx), "Downtown", MeshKind::Building,
                 {x, h * 0.5f, z}, {28.0f, h, 28.0f},
                 {0.92f, 0.94f, 0.96f}, 0.28f, 0.25f, 0.0f, 0.0f, bldAsset, true);
        }
    }

    // 3. 24/7 DriveVerse 3D Petrol Station on block (+40, -40) + Connecting Roads to Main Avenues
    push("PetrolStation_Forecourt", "PetrolStation", MeshKind::Road,
         {40.0f, 0.03f, -40.0f}, {42.0f, 0.08f, 36.0f}, {0.14f, 0.15f, 0.18f}, 0.55f);
    push("PetrolStation_WestDriveway", "PetrolStation", MeshKind::Road,
         {14.0f, 0.03f, -40.0f}, {22.0f, 0.08f, 12.0f}, {0.13f, 0.14f, 0.17f}, 0.55f);
    push("PetrolStation_SouthDriveway", "PetrolStation", MeshKind::Road,
         {40.0f, 0.03f, -15.0f}, {12.0f, 0.08f, 24.0f}, {0.13f, 0.14f, 0.17f}, 0.55f);
    push("PetrolStation_EntryLineW", "PetrolStation", MeshKind::Road,
         {14.0f, 0.08f, -40.0f}, {18.0f, 0.02f, 0.35f}, {0.96f, 0.78f, 0.14f}, 0.40f);
    push("PetrolStation_EntryLineS", "PetrolStation", MeshKind::Road,
         {40.0f, 0.08f, -15.0f}, {0.35f, 0.02f, 18.0f}, {0.96f, 0.78f, 0.14f}, 0.40f);
    push("PetrolStation_Canopy", "PetrolStation", MeshKind::PetrolStation,
         {40.0f, 3.8f, -40.0f}, {26.0f, 7.6f, 20.0f}, {0.94f, 0.94f, 0.96f}, 0.28f, 0.22f, 0.0f, 0.0f, "gas_station_4k.glb", true);
    push("PetrolStation_Office", "PetrolStation", MeshKind::PetrolStation,
         {55.0f, 2.8f, -40.0f}, {10.0f, 5.6f, 16.0f}, {0.94f, 0.94f, 0.96f}, 0.32f, 0.12f, 0.0f, 0.0f, "petrol_convenience_store.glb", true);
    push("PetrolStation_PriceTotem", "PetrolStation", MeshKind::PetrolStation,
         {19.0f, 4.2f, -31.0f}, {1.6f, 8.4f, 0.9f}, {0.92f, 0.15f, 0.12f}, 0.25f, 0.30f, 0.55f);

    // 4. Cleanly spaced Downtown landmarks (each on its own dedicated city block)
    push("RTO_Registration_Office", "Downtown", MeshKind::Landmark,
         {-40.0f, 4.5f, -40.0f}, {22.0f, 9.0f, 18.0f}, {0.86f, 0.82f, 0.72f}, 0.55f, 0.0f, 0.0f, 0.0f, "building_pack_1.glb", true);
    push("City_Clinic_Doctor", "Downtown", MeshKind::Landmark,
         {-55.0f, 0.9f, -40.0f}, {0.65f, 1.8f, 0.50f}, {0.92f, 0.92f, 0.94f}, 0.7f,
         0.0f, 0.0f, 0.0f, "source/Doctor.glb", true);
    push("Main_Town_Diner", "Downtown", MeshKind::Landmark,
         {-46.0f, 3.0f, 36.0f}, {18.0f, 6.0f, 14.0f}, {0.58f, 0.34f, 0.18f}, 0.6f,
         0.05f, 0.0f, 0.0f, "building_pack_2.glb", true);
    push("City_Market_Shops", "Downtown", MeshKind::Landmark,
         {-32.0f, 3.0f, 48.0f}, {20.0f, 6.0f, 14.0f}, {0.68f, 0.46f, 0.24f}, 0.72f, 0.0f, 0.0f, 0.0f, "building_pack_3.glb", true);
    push("Vehicle_Rentals_Showroom", "Downtown", MeshKind::Landmark,
         {40.0f, 3.8f, 40.0f}, {26.0f, 7.6f, 20.0f}, {0.18f, 0.52f, 0.78f}, 0.3f, 0.35f, 0.0f, 0.0f, "building_pack_4.glb", true);
    push("Taxi_Stand_Bay", "Downtown", MeshKind::Landmark,
         {40.0f, 1.8f, 120.0f}, {20.0f, 3.6f, 10.0f}, {0.96f, 0.78f, 0.10f}, 0.45f, 0.0f, 0.0f, 0.0f, "building_pack_5.glb", true);
    push("City_Bus_Shelter", "Downtown", MeshKind::Landmark,
         {40.0f, 1.5f, 108.0f}, {6.0f, 3.0f, 3.0f}, {0.30f, 0.48f, 0.58f}, 0.48f,
         0.15f, 0.0f, 0.0f, "ny_blvd_city.glb", true);
    push("Auto_Rickshaw_Stand", "Downtown", MeshKind::Landmark,
         {-40.0f, 1.8f, 120.0f}, {18.0f, 3.6f, 10.0f}, {0.14f, 0.60f, 0.24f}, 0.5f, 0.0f, 0.0f, 0.0f, "building_pack_6.glb", true);

    // Boulevard connectors (clear of the river & dirt bridge)
    push("Vice_Beachfront_Promenade", "ViceBeachfront", MeshKind::Road,
         {0.0f, 0.0f, 225.0f}, {280.0f, 0.12f, 12.0f}, {0.065f, 0.085f, 0.105f}, 0.24f, 0.38f);
    push("East_Tunnel_Entrance", "EastTunnel", MeshKind::Bridge,
         {230.0f, 5.5f, -160.0f}, {22.0f, 11.0f, 32.0f}, {0.30f, 0.32f, 0.35f}, 0.24f, 0.38f);
    push("East_Tunnel_Road", "EastTunnel", MeshKind::Road,
         {230.0f, 0.26f, -160.0f}, {140.0f, 0.12f, 16.0f}, {0.065f, 0.085f, 0.105f}, 0.24f, 0.38f);
    push("NY_Boulevard_Strip", "NYBoulevard", MeshKind::Road,
         {0.0f, -0.03f, -260.0f}, {24.0f, 0.12f, 180.0f}, {0.065f, 0.085f, 0.105f}, 0.24f, 0.38f);
    for (int b = 0; b < 6; ++b) {
        push("NY_Blvd_Tower_" + std::to_string(b + 1), "NYBoulevard", MeshKind::Building,
             {(b % 2 == 0 ? -28.0f : 28.0f), 26.0f, -210.0f - static_cast<float>(b / 2) * 45.0f},
             {18.0f, 52.0f, 18.0f}, {0.38f, 0.42f, 0.50f},
             0.22f, 0.4f, 0.0f, 0.0f, "building_pack_" + std::to_string((b % 6) + 1) + ".glb", true);
    }

    // 5. West Island & Scenic Bridge
    push("Island_Beach", "Island", MeshKind::Sand,
         {-420.0f, -0.10f, 0.0f}, {130.0f, 0.12f, 100.0f},
         {0.68f, 0.55f, 0.34f}, 0.94f, 0.0f);
    push("Island_Cupmarked_Stone", "Island", MeshKind::CupmarkedStone,
         {-420.0f, 1.2f, 0.0f}, {10.0f, 2.4f, 8.0f}, {0.50f, 0.49f, 0.46f}, 0.95f,
         0.05f, 0.0f, 0.0f, "cupmarked_stone.glb", true);
    push("Island_Bridge_Ocean", "IslandBridge", MeshKind::River,
         {-290.0f, -0.12f, 0.0f}, {180.0f, 0.20f, 60.0f},
         {0.025f, 0.20f, 0.42f}, 0.12f, 0.48f);
    for (int segment = 0; segment < 4; ++segment) {
        const float x = -220.0f - static_cast<float>(segment) * 45.0f;
        push("IslandBridge_Deck_" + std::to_string(segment + 1), "IslandBridge",
             MeshKind::Bridge, {x, 0.04f, 0.0f}, {45.0f, 0.08f, 14.0f},
             {0.065f, 0.085f, 0.105f}, 0.24f, 0.38f);
    }

    // 6. Scenic River + Raised Dirt Bridge leading straight to Cathedral & Minecraft City
    push("CastleRiver", "CathedralDistrict", MeshKind::River,
         {230.0f, -0.12f, 0.0f}, {70.0f, 0.12f, 440.0f},
         {0.035f, 0.24f, 0.42f}, 0.12f, 0.48f);
    for (int ramp = 0; ramp < 10; ++ramp) {
        const float westX = 176.0f + static_cast<float>(ramp) * 2.0f;
        const float eastX = 266.0f + static_cast<float>(ramp) * 2.0f;
        const float westTop = 0.2f + static_cast<float>(ramp) * 0.2f;
        const float eastTop = 2.0f - static_cast<float>(ramp) * 0.08f;
        push("DirtBridge_WestRamp_" + std::to_string(ramp + 1), "CathedralDistrict",
             MeshKind::Bridge, {westX, westTop - 0.10f, 0.0f}, {2.2f, 0.20f, 16.0f},
             {0.48f, 0.36f, 0.22f}, 0.95f, 0.0f);
        push("DirtBridge_EastRamp_" + std::to_string(ramp + 1), "CathedralDistrict",
             MeshKind::Bridge, {eastX, eastTop - 0.10f, 0.0f}, {2.2f, 0.20f, 16.0f},
             {0.48f, 0.36f, 0.22f}, 0.95f, 0.0f);
        for (int side : {-1, 1}) {
            const float guardZ = static_cast<float>(side) * 8.2f;
            push("DirtBridge_WestGuard_" + std::to_string(ramp + 1) + "_" + std::to_string(side),
                 "CathedralDistrict", MeshKind::Bridge,
                 {westX, westTop + 0.50f, guardZ}, {2.0f, 0.9f, 0.4f},
                 {0.34f, 0.26f, 0.18f}, 0.78f, 0.05f);
            push("DirtBridge_EastGuard_" + std::to_string(ramp + 1) + "_" + std::to_string(side),
                 "CathedralDistrict", MeshKind::Bridge,
                 {eastX, eastTop + 0.50f, guardZ}, {2.0f, 0.9f, 0.4f},
                 {0.34f, 0.26f, 0.18f}, 0.78f, 0.05f);
        }
    }
    push("DirtBridge_Deck", "CathedralDistrict", MeshKind::Bridge,
         {230.0f, 1.65f, 0.0f}, {72.0f, 0.70f, 16.0f},
         {0.48f, 0.36f, 0.22f}, 0.95f, 0.0f);
    for (int pillar = 0; pillar < 3; ++pillar) {
        push("DirtBridge_RiverPillar_" + std::to_string(pillar + 1),
             "CathedralDistrict", MeshKind::Bridge,
             {205.0f + static_cast<float>(pillar) * 25.0f, 0.55f, 0.0f},
             {2.8f, 2.0f, 2.8f}, {0.42f, 0.40f, 0.36f}, 0.84f, 0.08f);
    }
    for (int side : {-1, 1}) {
        const float guardZ = static_cast<float>(side) * 8.2f;
        push("DirtBridge_DeckGuard_" + std::to_string(side), "CathedralDistrict",
             MeshKind::Bridge, {230.0f, 2.55f, guardZ}, {72.0f, 0.9f, 0.4f},
             {0.34f, 0.26f, 0.18f}, 0.78f, 0.05f);
    }

    // 7. Cathedral & Minecraft Voxel City Dirt Plateau (directly across the Dirt Bridge!)
    push("CastlePlateau", "CathedralDistrict", MeshKind::Bridge,
         {382.0f, 0.6f, 0.0f}, {195.0f, 1.2f, 280.0f},
         {0.44f, 0.33f, 0.20f}, 0.98f, 0.0f);
    // Dirt plaza path from Dirt Bridge straight to Grand Cathedral & branching into Minecraft City
    push("Cathedral_Dirt_Plaza_Main", "CathedralDistrict", MeshKind::Road,
         {345.0f, 1.24f, 0.0f}, {120.0f, 0.08f, 16.0f},
         {0.52f, 0.39f, 0.24f}, 0.96f, 0.0f);
    push("MinecraftCity_Dirt_Crossroad", "MinecraftCity", MeshKind::Road,
         {385.0f, 1.24f, 0.0f}, {14.0f, 0.08f, 240.0f},
         {0.52f, 0.39f, 0.24f}, 0.96f, 0.0f);

    // Grand Cathedral centerpiece facing the Dirt Bridge
    push("GrandCathedral_Nave", "CathedralDistrict", MeshKind::Cathedral,
         {335.0f, 18.2f, 0.0f}, {44.0f, 34.0f, 28.0f}, {0.82f, 0.78f, 0.70f}, 0.75f,
         0.05f, 0.0f, 0.0f, "cathedral_mc.glb", true);

    // Minecraft Voxel City arranged cleanly on North & South wings of the Dirt Plateau
    for (int v = 0; v < 16; ++v) {
        const bool northWing = (v < 8);
        const int idx = v % 8;
        const int col = idx % 4;
        const int row = idx / 4;
        const float x = 315.0f + static_cast<float>(col) * 34.0f;
        const float z = northWing ? (-55.0f - static_cast<float>(row) * 38.0f)
                                  : ( 55.0f + static_cast<float>(row) * 38.0f);
        const float h = 16.0f + static_cast<float>((v * 7) % 24);
        push("VoxelTower_" + std::to_string(v + 1), "MinecraftCity", MeshKind::VoxelTower,
             {x, 1.2f + h * 0.5f, z}, {14.0f, h, 14.0f},
             {0.52f - 0.03f * (v % 3), 0.48f, 0.42f + 0.03f * (v % 2)}, 0.9f, 0.05f, 0.0f, 0.0f, "building_pack_" + std::to_string((v % 6) + 1) + ".glb", true);
    }

    // 8. Solid Football Stadium: 4-side walls, 4K turf, lines, goalposts, LED boards (19 meshes)
    const Vec3 st{340.0f, 0.0f, -220.0f};
    push("Stadium_4K_Turf", "FootballStadium", MeshKind::StadiumTurf,
         {st.x, 12.0f, st.z}, {124.0f, 24.0f, 94.0f}, {0.14f, 0.56f, 0.18f}, 0.9f,
         0.05f, 0.0f, 0.0f, "modern_stadium.glb", true);
    push("Stadium_Wall_North", "FootballStadium", MeshKind::StadiumWall,
         {st.x, 12.0f, st.z - 42.0f}, {124.0f, 24.0f, 10.0f}, {0.72f, 0.74f, 0.78f}, 0.6f,
         0.05f, 0.0f, 0.0f, "modern_stadium.glb");
    push("Stadium_Wall_South", "FootballStadium", MeshKind::StadiumWall,
         {st.x, 12.0f, st.z + 42.0f}, {124.0f, 24.0f, 10.0f}, {0.72f, 0.74f, 0.78f}, 0.6f,
         0.05f, 0.0f, 0.0f, "modern_stadium.glb");
    push("Stadium_Wall_East", "FootballStadium", MeshKind::StadiumWall,
         {st.x + 62.0f, 12.0f, st.z}, {10.0f, 24.0f, 94.0f}, {0.72f, 0.74f, 0.78f}, 0.6f,
         0.05f, 0.0f, 0.0f, "modern_stadium.glb");
    push("Stadium_Wall_West", "FootballStadium", MeshKind::StadiumWall,
         {st.x - 62.0f, 12.0f, st.z}, {10.0f, 24.0f, 94.0f}, {0.72f, 0.74f, 0.78f}, 0.6f,
         0.05f, 0.0f, 0.0f, "modern_stadium.glb");
    push("Stadium_CenterLine", "FootballStadium", MeshKind::RoadLine,
         {st.x, 0.09f, st.z}, {0.3f, 0.02f, 64.0f}, {0.98f, 0.98f, 0.98f}, 0.5f);
    push("Stadium_Touchline_N", "FootballStadium", MeshKind::RoadLine,
         {st.x, 0.09f, st.z - 32.0f}, {100.0f, 0.02f, 0.3f}, {0.98f, 0.98f, 0.98f}, 0.5f);
    push("Stadium_Touchline_S", "FootballStadium", MeshKind::RoadLine,
         {st.x, 0.09f, st.z + 32.0f}, {100.0f, 0.02f, 0.3f}, {0.98f, 0.98f, 0.98f}, 0.5f);
    push("Stadium_Goalpost_West", "FootballStadium", MeshKind::Goalpost,
         {st.x - 50.0f, 1.3f, st.z}, {1.2f, 2.6f, 7.5f}, {0.96f, 0.96f, 0.96f}, 0.3f, 0.5f);
    push("Stadium_Goalpost_East", "FootballStadium", MeshKind::Goalpost,
         {st.x + 50.0f, 1.3f, st.z}, {1.2f, 2.6f, 7.5f}, {0.96f, 0.96f, 0.96f}, 0.3f, 0.5f);
    for (int led = 0; led < 4; ++led) {
        push("Stadium_LED_Board_" + std::to_string(led + 1), "FootballStadium", MeshKind::Landmark,
             {st.x + (led < 2 ? 0.0f : (led == 2 ? 55.0f : -55.0f)),
              1.1f,
              st.z + (led >= 2 ? 0.0f : (led == 0 ? -36.0f : 36.0f))},
             {led < 2 ? 96.0f : 0.8f, 1.8f, led < 2 ? 0.8f : 62.0f},
             {0.08f, 0.72f, 0.95f}, 0.2f, 0.2f);
    }
    for (int f = 0; f < 4; ++f) {
        float fx = st.x + (f % 2 == 0 ? -58.0f : 58.0f);
        float fz = st.z + (f < 2 ? -40.0f : 40.0f);
        push("Stadium_FloodlightTower_" + std::to_string(f + 1), "FootballStadium", MeshKind::LightPole,
             {fx, 22.0f, fz}, {2.0f, 44.0f, 2.0f}, {0.82f, 0.84f, 0.88f}, 0.35f, 0.6f);
    }

    // 9. South Tunnel + 4K Waving Forest (36 trees + 36 waving grass patches + 6 Cupmarked Stones + 4 tunnel = 82 meshes)
    push("SouthTunnel_Arch", "SouthTunnel", MeshKind::Bridge,
         {0.0f, 5.5f, 260.0f}, {22.0f, 11.0f, 70.0f}, {0.30f, 0.32f, 0.35f}, 0.85f);
    push("SouthTunnel_Road", "SouthTunnel", MeshKind::Road,
         {0.0f, -0.04f, 260.0f}, {16.0f, 0.1f, 90.0f}, {0.065f, 0.085f, 0.105f}, 0.24f, 0.38f);
    for (int t = 0; t < 36; ++t) {
        int tx = (t % 6) - 3;
        int tz = (t / 6);
        float x = static_cast<float>(tx) * 28.0f + 14.0f;
        float z = 448.0f + static_cast<float>(tz) * 24.0f;
        push("ForestGrass4K_" + std::to_string(t + 1), "WavingForest4K", MeshKind::ForestGrassPatch,
               {x + 5.0f, 0.45f, z + 4.0f}, {8.0f, 0.9f, 8.0f}, {0.18f, 0.54f, 0.18f}, 0.92f,
               0.0f, 0.65f, 0.0f,
               t % 2 == 0 ? "rostlinka_07c_ske.glb" : "clover_spring_ske.glb", true);
    }
    push("Forest_Waterfall_House", "WavingForest4K", MeshKind::ForestTree,
         {95.0f, 9.5f, 505.0f}, {145.0f, 22.0f, 145.0f},
         {0.92f, 0.94f, 0.92f}, 0.82f, 0.0f, 0.0f, 0.0f,
         "forest_waterfall_house (1).glb", true);
    for (int c = 0; c < 6; ++c) {
        push("CupmarkedStone_" + std::to_string(c + 1), "WavingForest4K", MeshKind::CupmarkedStone,
             {-76.0f + static_cast<float>(c) * 8.0f, 1.2f, 485.0f + (c % 2) * 14.0f},
             {2.6f, 2.4f, 2.2f}, {0.50f, 0.49f, 0.46f}, 0.95f,
             0.05f, 0.0f, 0.0f, "cupmarked_stone.glb", true);
    }

    // 10. Railway Track + International Airport + Boeing C-17B (24 meshes)
    for (int r = 0; r < 14; ++r) {
        push("RailwayTrack_Seg_" + std::to_string(r + 1), "Railway", MeshKind::RailwayTrack,
             {-560.0f + static_cast<float>(r) * 85.0f, 0.12f, 420.0f},
             {85.0f, 0.25f, 4.2f}, {0.36f, 0.30f, 0.26f}, 0.85f, 0.35f);
    }
    push("Airport_Runway_Main", "InternationalAirport", MeshKind::Runway,
         {-420.0f, -0.02f, 200.0f}, {48.0f, 0.1f, 320.0f}, {0.17f, 0.18f, 0.20f}, 0.82f);
    push("Airport_Terminal", "InternationalAirport", MeshKind::Building,
         {-525.0f, 18.0f, 200.0f}, {140.0f, 36.0f, 200.0f}, {0.82f, 0.86f, 0.90f}, 0.35f, 0.3f,
         0.0f, 0.0f, "international_airport.glb", true);
    push("Airport_ATC_Tower", "InternationalAirport", MeshKind::Building,
         {-480.0f, 24.0f, 130.0f}, {10.0f, 48.0f, 10.0f}, {0.88f, 0.90f, 0.92f}, 0.3f, 0.35f,
         0.0f, 0.0f, "international_airport.glb");
    // Boeing C-17B Globemaster (Fuselage, Wings, Tail, 4 Engines = 7 meshes)
    push("Boeing_C17B_Fuselage", "InternationalAirport", MeshKind::Aircraft,
         {-420.0f, 8.0f, 180.0f}, {51.7f, 16.0f, 53.0f}, {0.52f, 0.55f, 0.58f}, 0.45f, 0.55f,
         0.0f, 0.0f, "boeing_c17b_globemaster.glb", true);
    push("Boeing_C17B_Wings", "InternationalAirport", MeshKind::Aircraft,
         {-420.0f, 7.4f, 182.0f}, {51.7f, 0.9f, 7.5f}, {0.50f, 0.53f, 0.56f}, 0.45f, 0.55f,
         0.0f, 0.0f, "boeing_c17b_globemaster.glb");
    push("Boeing_C17B_Tail", "InternationalAirport", MeshKind::Aircraft,
         {-420.0f, 11.8f, 204.0f}, {1.2f, 11.0f, 6.8f}, {0.48f, 0.51f, 0.55f}, 0.45f, 0.55f,
         0.0f, 0.0f, "boeing_c17b_globemaster.glb");
    for (int e = 0; e < 4; ++e) {
        float ex = -420.0f + (e < 2 ? -15.0f + e * 6.5f : 8.5f + (e - 2) * 6.5f);
        push("Boeing_C17B_Engine_" + std::to_string(e + 1), "InternationalAirport", MeshKind::Aircraft,
             {ex, 5.8f, 179.0f}, {2.4f, 2.4f, 4.6f}, {0.36f, 0.38f, 0.42f}, 0.35f, 0.7f,
             0.0f, 0.0f, "boeing_c17b_globemaster.glb");
    }

    // 11. City Streetlight Poles (24 poles so total static meshes >= 325)
    for (int i = 0; i < 24; ++i) {
        float x = static_cast<float>((i % 6) - 2) * 80.0f + 9.5f;
        float z = static_cast<float>((i / 6) - 2) * 80.0f + 9.5f;
        push("StreetlightPole_" + std::to_string(i + 1), "Downtown", MeshKind::LightPole,
             {x, 4.5f, z}, {0.35f, 9.0f, 0.35f}, {0.45f, 0.47f, 0.50f}, 0.4f, 0.7f);
    }

// 12. 1,200+ High-Detail Open-World Street Props, Lamps, Traffic Signals, Neon Signs & Waterfront Details
// (All props stay compact so vulkan_renderer.cpp's 65m micro-prop culling keeps mobile FPS smooth)
int detailId = 0;
// 12a. Downtown 5x5 Avenues: Streetlamp poles, arms & glowing warm LED heads (~320 meshes)
for (int i = -2; i <= 2; ++i) {
const float ave = static_cast<float>(i) * 80.0f;
for (int s = -8; s <= 8; ++s) {
const float along = static_cast<float>(s) * 24.0f;
const float mod80 = std::fabs(std::fmod(std::fabs(along), 80.0f));
if (mod80 < 15.0f || mod80 > 65.0f) continue;
const float side = (s % 2 == 0) ? 11.4f : -11.4f;
const float armIn = (s % 2 == 0) ? -0.7f : 0.7f;
++detailId;
push("AveLampPole_NS_" + std::to_string(detailId), "Downtown", MeshKind::LightPole,
{ave + side, 3.1f, along}, {0.22f, 6.2f, 0.22f}, {0.24f, 0.26f, 0.30f}, 0.38f, 0.78f);
push("AveLampHead_NS_" + std::to_string(detailId), "Downtown", MeshKind::LightPole,
{ave + side + armIn, 6.15f, along}, {1.1f, 0.22f, 0.42f}, {1.00f, 0.86f, 0.56f}, 0.20f, 0.25f);
push("AveLampPole_EW_" + std::to_string(detailId), "Downtown", MeshKind::LightPole,
{along, 3.1f, ave + side}, {0.22f, 6.2f, 0.22f}, {0.24f, 0.26f, 0.30f}, 0.38f, 0.78f);
push("AveLampHead_EW_" + std::to_string(detailId), "Downtown", MeshKind::LightPole,
{along, 6.15f, ave + side + armIn}, {0.42f, 0.22f, 1.1f}, {1.00f, 0.86f, 0.56f}, 0.20f, 0.25f);
}
}

// 12b. Downtown 9 Inner Intersections: Traffic Light Gantries & Glowing Red/Amber/Green Signals (144 meshes)
int sigId = 0;
for (int ix = -1; ix <= 1; ++ix) {
for (int iz = -1; iz <= 1; ++iz) {
const float cx = static_cast<float>(ix) * 80.0f;
const float cz = static_cast<float>(iz) * 80.0f;
for (int c = 0; c < 2; ++c) {
const float sx = (c == 0) ? 11.2f : -11.2f;
const float sz = (c == 0) ? 11.2f : -11.2f;
const float armX = (c == 0) ? -2.2f : 2.2f;
++sigId;
push("TrafficPole_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx, 3.2f, cz + sz}, {0.26f, 6.4f, 0.26f}, {0.22f, 0.24f, 0.28f}, 0.35f, 0.80f);
push("TrafficArm_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx + armX, 6.1f, cz + sz}, {4.4f, 0.22f, 0.22f}, {0.25f, 0.27f, 0.31f}, 0.35f, 0.80f);
push("TrafficBox_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx + armX * 1.4f, 5.55f, cz + sz}, {0.48f, 1.25f, 0.44f}, {0.10f, 0.11f, 0.13f}, 0.45f, 0.40f);
push("TrafficRed_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx + armX * 1.4f, 5.92f, cz + sz + (c == 0 ? 0.24f : -0.24f)}, {0.26f, 0.26f, 0.10f}, {0.98f, 0.12f, 0.10f}, 0.20f, 0.10f);
push("TrafficAmber_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx + armX * 1.4f, 5.55f, cz + sz + (c == 0 ? 0.24f : -0.24f)}, {0.26f, 0.26f, 0.10f}, {0.98f, 0.72f, 0.08f}, 0.20f, 0.10f);
push("TrafficGreen_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx + armX * 1.4f, 5.18f, cz + sz + (c == 0 ? 0.24f : -0.24f)}, {0.26f, 0.26f, 0.10f}, {0.10f, 0.94f, 0.32f}, 0.20f, 0.10f);
push("CornerBollardA_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx * 0.88f, 0.55f, cz + sz * 1.04f}, {0.24f, 0.85f, 0.24f}, {0.92f, 0.76f, 0.12f}, 0.35f, 0.45f);
push("CornerBollardB_" + std::to_string(sigId), "Downtown", MeshKind::LightPole,
{cx + sx * 1.04f, 0.55f, cz + sz * 0.88f}, {0.24f, 0.85f, 0.24f}, {0.92f, 0.76f, 0.12f}, 0.35f, 0.45f);
}
}
}

// 12c. Downtown Sidewalk Furniture: Planters, Hedges, Benches, Hydrants, Bins & Bollards (~420 meshes)
int propId = 0;
for (int i = -2; i <= 2; ++i) {
const float ave = static_cast<float>(i) * 80.0f;
for (int s = -7; s <= 7; ++s) {
const float along = static_cast<float>(s) * 26.0f + 13.0f;
const float mod80 = std::fabs(std::fmod(std::fabs(along), 80.0f));
if (mod80 < 16.0f || mod80 > 64.0f) continue;
const float side = (s % 2 == 0) ? -11.5f : 11.5f;
++propId;
if (propId % 3 == 0) {
push("PlanterBox_NS_" + std::to_string(propId), "Downtown", MeshKind::CupmarkedStone,
{ave + side, 0.48f, along}, {1.15f, 0.55f, 2.2f}, {0.58f, 0.56f, 0.52f}, 0.82f, 0.05f);
push("PlanterHedge_NS_" + std::to_string(propId), "Downtown", MeshKind::ForestGrassPatch,
{ave + side, 1.05f, along}, {0.95f, 0.75f, 1.95f}, {0.14f, 0.46f, 0.18f}, 0.90f, 0.0f);
push("BenchSeat_EW_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{along, 0.56f, ave + side}, {2.1f, 0.14f, 0.65f}, {0.52f, 0.32f, 0.16f}, 0.72f, 0.08f);
push("BenchBack_EW_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{along, 0.92f, ave + side + (side > 0 ? 0.26f : -0.26f)}, {2.1f, 0.55f, 0.10f}, {0.48f, 0.28f, 0.14f}, 0.72f, 0.08f);
} else if (propId % 3 == 1) {
push("FireHydrant_NS_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{ave + side, 0.62f, along}, {0.32f, 0.78f, 0.32f}, {0.88f, 0.12f, 0.10f}, 0.30f, 0.55f);
push("TrashBin_NS_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{ave + side, 0.68f, along + 2.4f}, {0.52f, 0.92f, 0.52f}, {0.20f, 0.36f, 0.28f}, 0.45f, 0.60f);
push("PlanterBox_EW_" + std::to_string(propId), "Downtown", MeshKind::CupmarkedStone,
{along, 0.48f, ave + side}, {2.2f, 0.55f, 1.15f}, {0.58f, 0.56f, 0.52f}, 0.82f, 0.05f);
push("PlanterHedge_EW_" + std::to_string(propId), "Downtown", MeshKind::ForestGrassPatch,
{along, 1.05f, ave + side}, {1.95f, 0.75f, 0.95f}, {0.14f, 0.46f, 0.18f}, 0.90f, 0.0f);
} else {
push("BenchSeat_NS_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{ave + side, 0.56f, along}, {0.65f, 0.14f, 2.1f}, {0.52f, 0.32f, 0.16f}, 0.72f, 0.08f);
push("RoadSignPole_NS_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{ave + side, 1.65f, along + 3.0f}, {0.12f, 2.9f, 0.12f}, {0.72f, 0.75f, 0.78f}, 0.32f, 0.82f);
push("RoadSignBoard_NS_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{ave + side, 2.95f, along + 3.0f}, {0.14f, 0.75f, 0.75f}, {0.12f, 0.42f, 0.86f}, 0.28f, 0.25f);
push("ReflectiveBollard_EW_" + std::to_string(propId), "Downtown", MeshKind::LightPole,
{along, 0.55f, ave + side}, {0.22f, 0.82f, 0.22f}, {0.96f, 0.52f, 0.08f}, 0.32f, 0.35f);
}
}
}

// 12d. NY Boulevard Neon Storefront Signs, Lamps & Barriers (108 meshes)
const Vec3 neonPalette[4] = {
{0.08f, 0.92f, 0.98f}, {0.98f, 0.16f, 0.68f}, {1.00f, 0.78f, 0.12f}, {0.18f, 0.96f, 0.46f}
};
for (int n = 0; n < 18; ++n) {
const float z = -182.0f - static_cast<float>(n) * 9.5f;
for (int s = 0; s < 2; ++s) {
const float x = (s == 0) ? -14.2f : 14.2f;
const Vec3 col = neonPalette[(n + s) % 4];
const std::string tag = std::to_string(n + 1) + "_" + std::to_string(s + 1);
push("NYBlvd_NeonPost_" + tag, "NYBoulevard", MeshKind::LightPole,
{x, 3.6f, z}, {0.24f, 7.2f, 0.24f}, {0.18f, 0.20f, 0.26f}, 0.35f, 0.82f);
push("NYBlvd_NeonSign_" + tag, "NYBoulevard", MeshKind::LightPole,
{x + (s == 0 ? 0.65f : -0.65f), 5.6f, z}, {0.22f, 2.8f, 1.35f}, col, 0.18f, 0.20f);
push("NYBlvd_Barrier_" + tag, "NYBoulevard", MeshKind::CupmarkedStone,
{x + (s == 0 ? 1.5f : -1.5f), 0.45f, z}, {0.42f, 0.90f, 3.8f}, {0.42f, 0.44f, 0.48f}, 0.78f, 0.10f);
}
}

// 12e. Vice Beachfront Promenade: Umbrellas, Poles, Boardwalk Bollards & Pier Lanterns (100 meshes)
const Vec3 umbrellaColors[4] = {
{0.94f, 0.20f, 0.18f}, {0.12f, 0.72f, 0.94f}, {0.98f, 0.80f, 0.14f}, {0.96f, 0.96f, 0.98f}
};
for (int b = 0; b < 25; ++b) {
const float x = -120.0f + static_cast<float>(b) * 10.0f;
const std::string tag = std::to_string(b + 1);
push("BeachUmbrellaPole_" + tag, "Downtown", MeshKind::LightPole,
{x, 1.35f, 242.0f + (b % 2) * 8.0f}, {0.12f, 2.7f, 0.12f}, {0.82f, 0.78f, 0.72f}, 0.45f, 0.65f);
push("BeachUmbrellaTop_" + tag, "Downtown", MeshKind::LightPole,
{x, 2.75f, 242.0f + (b % 2) * 8.0f}, {3.2f, 0.35f, 3.2f}, umbrellaColors[b % 4], 0.65f, 0.05f);
push("PierBollard_" + tag, "Downtown", MeshKind::LightPole,
{x, 0.65f, 214.0f}, {0.28f, 1.3f, 0.28f}, {0.42f, 0.28f, 0.16f}, 0.80f, 0.05f);
push("PierLantern_" + tag, "Downtown", MeshKind::LightPole,
{x, 1.42f, 214.0f}, {0.32f, 0.32f, 0.32f}, {1.00f, 0.82f, 0.44f}, 0.20f, 0.20f);
}

// 12f. International Airport: Runway Edge Beacons, Taxiway Lights & Cargo Containers (96 meshes)
const Vec3 cargoColors[3] = {
{0.82f, 0.18f, 0.14f}, {0.14f, 0.38f, 0.76f}, {0.88f, 0.62f, 0.12f}
};
for (int a = 0; a < 36; ++a) {
const float z = 48.0f + static_cast<float>(a) * 8.6f;
const std::string tag = std::to_string(a + 1);
push("RunwayBeaconW_" + tag, "InternationalAirport", MeshKind::LightPole,
{-445.5f, 0.32f, z}, {0.45f, 0.55f, 0.45f}, {0.95f, 0.96f, 1.00f}, 0.20f, 0.25f);
push("RunwayBeaconE_" + tag, "InternationalAirport", MeshKind::LightPole,
{-394.5f, 0.32f, z}, {0.45f, 0.55f, 0.45f}, {0.20f, 0.72f, 1.00f}, 0.20f, 0.25f);
}
for (int k = 0; k < 24; ++k) {
const float cx = -458.0f - static_cast<float>(k % 4) * 5.2f;
const float cz = 85.0f + static_cast<float>(k / 4) * 9.5f;
push("AirportCargo_" + std::to_string(k + 1), "InternationalAirport", MeshKind::CupmarkedStone,
{cx, 1.4f, cz}, {2.6f, 2.8f, 6.2f}, cargoColors[k % 3], 0.55f, 0.45f);
}

    // === 500 KM^2 REGIONAL EXPRESSWAYS & 6 OUTER BIOME DISTRICTS ===
    const Vec3 hwyColor{0.06f, 0.08f, 0.12f};
    // 4 Cardinal Asphalt Expressways (22m wide, non-solid road surface strips)
    push("Expressway_North", "RegionalHighway", MeshKind::Road, {0.0f, 0.01f, -5150.0f}, {22.0f, 0.08f, 9300.0f}, hwyColor, 0.28f, 0.30f);
    push("Expressway_South", "RegionalHighway", MeshKind::Road, {0.0f, 0.01f, 5200.0f}, {22.0f, 0.08f, 9200.0f}, hwyColor, 0.28f, 0.30f);
    push("Expressway_East", "RegionalHighway", MeshKind::Road, {5175.0f, 0.01f, 0.0f}, {9250.0f, 0.08f, 22.0f}, hwyColor, 0.28f, 0.30f);
    push("Expressway_West", "RegionalHighway", MeshKind::Road, {-5225.0f, 0.01f, 0.0f}, {9150.0f, 0.08f, 22.0f}, hwyColor, 0.28f, 0.30f);
    // 4 Outer Ring Highway segments at +/-5200m
    push("RingHighway_North", "RegionalHighway", MeshKind::Road, {0.0f, 0.01f, -5200.0f}, {10400.0f, 0.08f, 22.0f}, hwyColor, 0.28f, 0.30f);
    push("RingHighway_South", "RegionalHighway", MeshKind::Road, {0.0f, 0.01f, 5200.0f}, {10400.0f, 0.08f, 22.0f}, hwyColor, 0.28f, 0.30f);
    push("RingHighway_East", "RegionalHighway", MeshKind::Road, {5200.0f, 0.01f, 0.0f}, {22.0f, 0.08f, 10400.0f}, hwyColor, 0.28f, 0.30f);
    push("RingHighway_West", "RegionalHighway", MeshKind::Road, {-5200.0f, 0.01f, 0.0f}, {22.0f, 0.08f, 10400.0f}, hwyColor, 0.28f, 0.30f);

    // a. NorthAlpineObservatory (x=0, z=-2600, elevated plateau y=worldGroundHeight)
    const float obsY = worldGroundHeight({180.0f, 0.0f, -2600.0f});
    push("Alpine_Terrace", "NorthAlpineObservatory", MeshKind::CupmarkedStone, {180.0f, obsY + 0.25f, -2600.0f}, {90.0f, 0.50f, 90.0f}, {0.62f, 0.64f, 0.68f}, 0.85f, 0.05f);
    push("Alpine_Guardrail_S", "NorthAlpineObservatory", MeshKind::CupmarkedStone, {180.0f, obsY + 0.9f, -2555.0f}, {86.0f, 1.2f, 1.2f}, {0.72f, 0.74f, 0.78f}, 0.75f, 0.15f);
    push("Alpine_Observatory_Base", "NorthAlpineObservatory", MeshKind::Landmark, {180.0f, obsY + 8.0f, -2600.0f}, {26.0f, 16.0f, 26.0f}, {0.86f, 0.88f, 0.92f}, 0.38f, 0.30f);
    push("Alpine_Observatory_Tower", "NorthAlpineObservatory", MeshKind::Landmark, {180.0f, obsY + 22.0f, -2600.0f}, {18.0f, 14.0f, 18.0f}, {0.92f, 0.94f, 0.97f}, 0.24f, 0.65f);
    push("Alpine_Observatory_Dome", "NorthAlpineObservatory", MeshKind::Landmark, {180.0f, obsY + 32.0f, -2600.0f}, {15.0f, 9.0f, 15.0f}, {0.84f, 0.88f, 0.94f}, 0.18f, 0.85f);
    for (int i = 0; i < 10; ++i) {
        const float px = 115.0f + static_cast<float>(i % 5) * 32.0f;
        const float pz = (i < 5) ? -2535.0f : -2665.0f;
        const float py = worldGroundHeight({px, 0.0f, pz});
        push("Alpine_Pine_" + std::to_string(i + 1), "NorthAlpineObservatory", MeshKind::ForestTree, {px, py + 5.5f, pz}, {3.2f, 11.0f, 3.2f}, {0.10f, 0.28f, 0.14f}, 0.90f, 0.0f, 0.18f);
    }

    // b. EastContainerPort (x=2400, z=0)
    push("Port_Pier_Slab", "EastContainerPort", MeshKind::CupmarkedStone, {2400.0f, 0.20f, 235.0f}, {220.0f, 0.40f, 260.0f}, {0.42f, 0.44f, 0.46f}, 0.86f, 0.08f);
    for (int g = 0; g < 3; ++g) {
        const float gz = 160.0f + static_cast<float>(g) * 75.0f;
        const std::string tag = std::to_string(g + 1);
        push("Port_GantryLegA_" + tag, "EastContainerPort", MeshKind::Landmark, {2465.0f, 16.0f, gz - 12.0f}, {2.6f, 32.0f, 2.6f}, {0.86f, 0.24f, 0.14f}, 0.45f, 0.65f);
        push("Port_GantryLegB_" + tag, "EastContainerPort", MeshKind::Landmark, {2465.0f, 16.0f, gz + 12.0f}, {2.6f, 32.0f, 2.6f}, {0.86f, 0.24f, 0.14f}, 0.45f, 0.65f);
        push("Port_GantryBoom_" + tag, "EastContainerPort", MeshKind::Landmark, {2475.0f, 33.0f, gz}, {48.0f, 2.8f, 4.2f}, {0.90f, 0.30f, 0.16f}, 0.42f, 0.68f);
    }
    const Vec3 portColors[4] = {{0.82f, 0.16f, 0.14f}, {0.14f, 0.42f, 0.78f}, {0.90f, 0.66f, 0.12f}, {0.16f, 0.56f, 0.36f}};
    for (int c = 0; c < 12; ++c) {
        const float cx = 2350.0f + static_cast<float>(c % 3) * 16.0f;
        const float cz = 175.0f + static_cast<float>((c / 3) % 2) * 36.0f;
        const float cy = 1.6f + static_cast<float>(c / 6) * 2.9f;
        push("Port_Container_" + std::to_string(c + 1), "EastContainerPort", MeshKind::CupmarkedStone, {cx, cy, cz}, {12.0f, 2.8f, 3.0f}, portColors[c % 4], 0.58f, 0.42f);
    }
    push("Port_Lighthouse_Tower", "EastContainerPort", MeshKind::Landmark, {2510.0f, 14.0f, 115.0f}, {6.5f, 28.0f, 6.5f}, {0.94f, 0.94f, 0.96f}, 0.40f, 0.25f);
    push("Port_Lighthouse_Beacon", "EastContainerPort", MeshKind::LightPole, {2510.0f, 29.5f, 115.0f}, {3.2f, 3.2f, 3.2f}, {1.0f, 0.90f, 0.45f}, 0.10f, 0.20f);

    // c. SouthMarinaResort (x=0, z=2400)
    push("Marina_Beach_Strip", "SouthMarinaResort", MeshKind::Sand, {260.0f, -0.02f, 2400.0f}, {320.0f, 0.12f, 180.0f}, {0.82f, 0.66f, 0.38f}, 0.94f, 0.0f);
    push("Marina_Wood_Pier", "SouthMarinaResort", MeshKind::CupmarkedStone, {260.0f, 0.35f, 2510.0f}, {18.0f, 0.70f, 95.0f}, {0.48f, 0.32f, 0.18f}, 0.84f, 0.04f);
    for (int v = 0; v < 6; ++v) {
        const float vx = 150.0f + static_cast<float>(v) * 44.0f;
        const std::string tag = std::to_string(v + 1);
        push("Marina_Villa_Podium_" + tag, "SouthMarinaResort", MeshKind::CupmarkedStone, {vx, 1.2f, 2370.0f}, {22.0f, 2.4f, 18.0f}, {0.92f, 0.90f, 0.86f}, 0.72f, 0.08f);
        push("Marina_Villa_Body_" + tag, "SouthMarinaResort", MeshKind::Building, {vx, 6.2f, 2370.0f}, {18.0f, 8.0f, 14.0f}, {0.96f, 0.96f, 0.98f}, 0.18f, 0.65f);
        push("Marina_Villa_Balcony_" + tag, "SouthMarinaResort", MeshKind::Building, {vx, 6.8f, 2378.0f}, {16.0f, 1.4f, 3.2f}, {0.22f, 0.74f, 0.88f}, 0.10f, 0.85f);
    }
    for (int p = 0; p < 8; ++p) {
        const float px = 135.0f + static_cast<float>(p) * 36.0f;
        push("Marina_Palm_" + std::to_string(p + 1), "SouthMarinaResort", MeshKind::ForestTree, {px, 4.8f, 2432.0f}, {2.4f, 9.6f, 2.4f}, {0.18f, 0.44f, 0.16f}, 0.88f, 0.0f, 0.22f);
    }

    // d. WestCanyonMesa (x=-2400, z=0)
    const Vec3 mesaColors[3] = {{0.68f, 0.30f, 0.18f}, {0.74f, 0.36f, 0.20f}, {0.58f, 0.24f, 0.14f}};
    for (int m = 0; m < 6; ++m) {
        const float mx = -2360.0f - static_cast<float>(m % 3) * 75.0f;
        const float mz = (m < 3) ? 140.0f : 260.0f;
        const float mh = 18.0f + static_cast<float>(m % 3) * 10.0f;
       { const std::string mtag = std::to_string(m + 1); push("Canyon_WetRock_Tier1_" + mtag, "WestCanyonMesa", MeshKind::CupmarkedStone, {mx, mh * 0.25f, mz}, {48.0f, mh * 0.50f, 40.0f}, mesaColors[m % 3] * 0.72f, 0.18f, 0.12f); push("Canyon_WetRock_Tier2_" + mtag, "WestCanyonMesa", MeshKind::CupmarkedStone, {mx + ((m % 2 == 0) ? 4.5f : -4.5f), mh * 0.62f, mz - 3.0f}, {32.0f, mh * 0.36f, 28.0f}, mesaColors[(m + 1) % 3] * 0.78f, 0.18f, 0.14f); push("Canyon_WetRock_Spire_" + mtag, "WestCanyonMesa", MeshKind::CupmarkedStone, {mx - ((m % 2 == 0) ? 6.0f : -6.0f), mh * 0.92f, mz + 2.5f}, {18.0f, mh * 0.30f, 16.0f}, {0.36f, 0.24f, 0.18f}, 0.18f, 0.16f); for (int g = 0; g < 3; ++g) { const float gx = mx + (static_cast<float>(g) - 1.0f) * 14.0f; const float gz = mz + ((g % 2 == 0) ? 18.0f : -18.0f); push("Canyon_AlpineGrass_" + mtag + "_" + std::to_string(g + 1), "WestCanyonMesa", MeshKind::ForestGrassPatch, {gx, 0.45f, gz}, {5.2f, 0.90f, 5.2f}, {0.22f, 0.46f, 0.18f}, 0.72f, 0.02f); } } //  push("Canyon_Mesa_Base_" + std::to_string(m + 1), "WestCanyonMesa", MeshKin// d::CupmarkedStone, {mx, mh * 0.5f, mz}, {46.0f, mh, 38.0f}, mesaColors[m % 3], 0.92f, 0.02f);
       //  push("Canyon_Mesa_Cap_" + std::to_string(m + 1), "WestCanyonMesa", MeshKind::CupmarkedStone, {mx, mh + 4.0f, mz}, {30.0f, 8.0f, 26.0f}, mesaColors[(m + 1) % 3], 0.90f, 0.02f);
    }
    push("Canyon_TruckStop_Canopy", "WestCanyonMesa", MeshKind::PetrolStation, {-2400.0f, 6.2f, 195.0f}, {26.0f, 1.4f, 14.0f}, {0.90f, 0.22f, 0.16f}, 0.28f, 0.65f);
    push("Canyon_Diner", "WestCanyonMesa", MeshKind::Building, {-2400.0f, 3.2f, 213.0f}, {22.0f, 6.4f, 12.0f}, {0.86f, 0.80f, 0.72f}, 0.45f, 0.30f);
    push("Canyon_Pump_1", "WestCanyonMesa", MeshKind::PetrolStation, {-2406.0f, 1.4f, 195.0f}, {1.2f, 2.8f, 1.8f}, {0.94f, 0.94f, 0.96f}, 0.24f, 0.55f);
    push("Canyon_Pump_2", "WestCanyonMesa", MeshKind::PetrolStation, {-2394.0f, 1.4f, 195.0f}, {1.2f, 2.8f, 1.8f}, {0.94f, 0.94f, 0.96f}, 0.24f, 0.55f);

    // e. NortheastTechPark (x=1800, z=-1800)
    push("TechPark_Plaza", "NortheastTechPark", MeshKind::CupmarkedStone, {1800.0f, 0.18f, -1800.0f}, {150.0f, 0.36f, 150.0f}, {0.68f, 0.72f, 0.76f}, 0.68f, 0.18f);
    for (int t = 0; t < 6; ++t) {
        const float tx = 1750.0f + static_cast<float>(t % 3) * 50.0f;
        const float tz = (t < 3) ? -1755.0f : -1845.0f;
        const float th = 36.0f + static_cast<float>(t % 3) * 14.0f;
        const std::string tag = std::to_string(t + 1);
        push("TechPark_Tower_" + tag, "NortheastTechPark", MeshKind::Building, {tx, th * 0.5f, tz}, {24.0f, th, 24.0f}, {0.20f, 0.42f, 0.62f}, 0.10f, 0.90f);
        push("TechPark_Tier_" + tag, "NortheastTechPark", MeshKind::Building, {tx, th + 7.0f, tz}, {16.0f, 14.0f, 16.0f}, {0.32f, 0.58f, 0.78f}, 0.08f, 0.92f);
        push("TechPark_Antenna_" + tag, "NortheastTechPark", MeshKind::LightPole, {tx, th + 21.0f, tz}, {0.6f, 14.0f, 0.6f}, {0.86f, 0.88f, 0.92f}, 0.18f, 0.90f);
    }

    // f. SouthwestWindmillValley (x=-1800, z=1800)
    for (int w = 0; w < 4; ++w) {
        const float wx = -1880.0f + static_cast<float>(w) * 55.0f;
        const float wz = 1760.0f + (w % 2) * 35.0f;
        const std::string tag = std::to_string(w + 1);
        push("Windmill_Tower_" + tag, "SouthwestWindmillValley", MeshKind::Landmark, {wx, 18.0f, wz}, {2.6f, 36.0f, 2.6f}, {0.94f, 0.95f, 0.96f}, 0.34f, 0.35f);
        push("Windmill_Nacelle_" + tag, "SouthwestWindmillValley", MeshKind::Landmark, {wx, 36.8f, wz}, {3.2f, 2.6f, 6.4f}, {0.88f, 0.90f, 0.94f}, 0.28f, 0.45f);
    }
    for (int f = 0; f < 4; ++f) {
        const float fx = -1860.0f + static_cast<float>(f % 2) * 85.0f;
        const float fz = 1850.0f + static_cast<float>(f / 2) * 45.0f;
        const std::string tag = std::to_string(f + 1);
        push("Valley_Barn_" + tag, "SouthwestWindmillValley", MeshKind::CupmarkedStone, {fx, 3.6f, fz}, {16.0f, 7.2f, 11.0f}, (f % 2 == 0) ? Vec3{0.64f, 0.18f, 0.16f} : Vec3{0.76f, 0.72f, 0.64f}, 0.80f, 0.05f);
        push("Valley_PastureWall_" + tag, "SouthwestWindmillValley", MeshKind::CupmarkedStone, {fx + 18.0f, 0.75f, fz}, {14.0f, 1.5f, 0.9f}, {0.56f, 0.54f, 0.50f}, 0.92f, 0.02f);
    }
    // Single-Layer Always-Wet Mountain Range (northern foothills)  
    { const Vec3 grassSpecies[4] = {{0.18f, 0.46f, 0.14f}, {0.62f, 0.56f, 0.18f}, {0.36f, 0.48f, 0.34f}, {0.10f, 0.30f, 0.12f}}; const float grassHeights[4] = {0.45f, 1.05f, 1.60f, 2.20f}; const float xMin[2] = {-560.0f, 160.0f}; const float xMax[2] = {-150.0f, 480.0f}; int mRockIdx = 0; int mGrassIdx = 0; int mPineIdx = 0; for (int side = 0; side < 2; ++side) { for (float z = -440.0f; z >= -980.0f; z -= 90.0f) { for (float x = xMin[side]; x <= xMax[side]; x += 95.0f) { const float jx = x + std::sin(z * 0.031f + x * 0.019f) * 14.0f; const float jz = z + std::cos(x * 0.027f - z * 0.017f) * 14.0f; const float gy = worldGroundHeight({jx, 0.0f, jz}); const float rh = 9.0f + std::fabs(std::sin(jx * 0.013f + jz * 0.011f)) * 18.0f; const std::string rtag = std::to_string(++mRockIdx); push("WetMtn_Rock_" + rtag, "NorthWetMountains", MeshKind::CupmarkedStone, {jx, gy + rh * 0.35f, jz}, {28.0f, rh, 24.0f}, {0.26f, 0.28f, 0.31f}, 0.18f, 0.16f); push("WetMtn_Ledge_" + rtag, "NorthWetMountains", MeshKind::CupmarkedStone, {jx + 8.0f, gy + rh * 0.18f, jz - 6.0f}, {16.0f, rh * 0.55f, 15.0f}, {0.20f, 0.23f, 0.26f}, 0.18f, 0.18f); for (int gs = 0; gs < 4; ++gs) { const float ang = static_cast<float>(gs) * 1.5708f + jx * 0.05f; const float gx = jx + std::cos(ang) * 20.0f; const float gz = jz + std::sin(ang) * 18.0f; const float ggy = worldGroundHeight({gx, 0.0f, gz}); const float gh = grassHeights[(mGrassIdx + gs) % 4]; const int gIdx = ++mGrassIdx;
    push("WetMtn_Grass_" + std::to_string(gIdx), "NorthWetMountains", MeshKind::ForestGrassPatch, {gx, ggy + gh * 0.5f, gz}, {4.2f + static_cast<float>(gs) * 0.6f, gh, 4.2f + static_cast<float>(gs) * 0.5f}, grassSpecies[gIdx % 4], 0.62f, 0.04f); } if ((mRockIdx % 2) == 0) { const float px = jx - 16.0f; const float pz = jz + 14.0f; const float pgy = worldGroundHeight({px, 0.0f, pz}); const float ph = 11.0f + static_cast<float>(mPineIdx % 3) * 3.5f; push("WetMtn_Pine_" + std::to_string(++mPineIdx), "NorthWetMountains", MeshKind::ForestTree, {px, pgy + ph * 0.5f, pz}, {4.6f, ph, 4.6f}, {0.10f, 0.28f, 0.12f}, 0.68f, 0.02f); } } } } }
    { const float vy = worldGroundHeight({102.0f, 0.0f, -404.0f}); push("FoothillVillage_Lane", "FoothillVillage", MeshKind::CupmarkedStone, {102.0f, vy + 0.08f, -404.0f}, {66.0f, 0.16f, 8.5f}, {0.34f, 0.35f, 0.38f}, 0.52f, 0.08f); const float hx[5] = {82.0f, 104.0f, 124.0f, 88.0f, 118.0f}; const float hz[5] = {-419.0f, -421.0f, -418.0f, -388.0f, -387.0f}; const float hw[5] = {10.5f, 11.5f, 9.8f, 12.0f, 10.8f}; const float hh[5] = {5.2f, 6.0f, 4.8f, 5.6f, 5.4f}; const float hd[5] = {8.5f, 9.0f, 8.0f, 8.8f, 8.4f}; const Vec3 wallCol[5] = {{0.88f, 0.82f, 0.72f}, {0.56f, 0.68f, 0.58f}, {0.82f, 0.70f, 0.48f}, {0.58f, 0.66f, 0.76f}, {0.76f, 0.46f, 0.42f}}; const Vec3 roofCol[5] = {{0.68f, 0.28f, 0.18f}, {0.28f, 0.32f, 0.38f}, {0.44f, 0.26f, 0.16f}, {0.22f, 0.24f, 0.28f}, {0.26f, 0.36f, 0.30f}}; for (int v = 0; v < 5; ++v) { const std::string vtag = std::to_string(v + 1); const float hy = worldGroundHeight({hx[v], 0.0f, hz[v]}); const float doorDir = (hz[v] < -404.0f) ? 1.0f : -1.0f; push("VillageHouse_Plinth_" + vtag, "FoothillVillage", MeshKind::CupmarkedStone, {hx[v], hy + 0.4f, hz[v]}, {hw[v] + 1.2f, 0.8f, hd[v] + 1.2f}, {0.46f, 0.45f, 0.43f}, 0.78f, 0.04f); push("VillageHouse_Walls_" + vtag, "FoothillVillage", MeshKind::Cathedral, {hx[v], hy + 0.8f + hh[v] * 0.5f, hz[v]}, {hw[v], hh[v], hd[v]}, wallCol[v], 0.72f, 0.04f); push("VillageHouse_RoofBase_" + vtag, "FoothillVillage", MeshKind::CupmarkedStone, {hx[v], hy + 0.8f + hh[v] + 0.8f, hz[v]}, {hw[v] + 1.4f, 1.6f, hd[v] + 1.4f}, roofCol[v], 0.60f, 0.08f); push("VillageHouse_RoofPeak_" + vtag, "FoothillVillage", MeshKind::CupmarkedStone, {hx[v], hy + 0.8f + hh[v] + 2.2f, hz[v]}, {hw[v] + 0.8f, 1.4f, hd[v] * 0.55f}, roofCol[v] * 0.88f, 0.58f, 0.08f); push("VillageHouse_Chimney_" + vtag, "FoothillVillage", MeshKind::CupmarkedStone, {hx[v] + hw[v] * 0.28f, hy + 0.8f + hh[v] + 3.1f, hz[v] - hd[v] * 0.2f}, {1.1f, 2.6f, 1.1f}, {0.48f, 0.30f, 0.24f}, 0.82f, 0.04f); push("VillageHouse_DoorFrame_" + vtag, "FoothillVillage", MeshKind::CupmarkedStone, {hx[v], hy + 0.8f + 1.35f, hz[v] + doorDir * (hd[v] * 0.5f + 0.08f)}, {2.1f, 2.7f, 0.24f}, {0.32f, 0.22f, 0.14f}, 0.68f, 0.04f); push("VillageHouse_Door_" + vtag, "FoothillVillage", MeshKind::Building, {hx[v], hy + 0.8f + 1.25f, hz[v] + doorDir * (hd[v] * 0.5f + 0.14f)}, {1.5f, 2.3f, 0.18f}, {0.52f, 0.34f, 0.18f}, 0.56f, 0.06f); } } { const float beltX[6] = {-300.0f, -180.0f, -60.0f, 60.0f, 180.0f, 300.0f}; const float beltZ[4] = {-540.0f, -480.0f, -420.0f, -360.0f}; int fIdx = 0; for (int ix = 0; ix < 6; ++ix) { for (int iz = 0; iz < 4; ++iz) { const float jx = std::sin(static_cast<float>(ix * 7 + iz * 13)) * 18.0f; const float jz = std::cos(static_cast<float>(ix * 11 + iz * 5)) * 14.0f; const float tx = std::clamp(beltX[ix] + jx, -320.0f, 320.0f); const float tz = std::clamp(beltZ[iz] + jz, -560.0f, -340.0f); if (std::fabs(tx) < 36.0f || std::hypot(tx - 102.0f, tz + 404.0f) < 35.0f) continue; const float ty = worldGroundHeight({tx, 0.0f, tz}); const float scXZ = 18.0f + static_cast<float>((ix + iz) % 3) * 4.5f; const float scY = 14.0f + static_cast<float>((ix * 3 + iz) % 3) * 3.5f; const float yaw = static_cast<float>((ix * 5 + iz * 3) % 12) * 0.52f; push("WetMtn_ForestTrees_" + std::to_string(++fIdx), "NorthWetMountains", MeshKind::ForestTree, {tx, ty + scY * 0.5f, tz}, {scXZ, scY, scXZ}, {0.92f, 0.96f, 0.92f}, 0.88f, 0.0f, 0.32f, yaw, "forest_trees_scene.glb", true); } } }
    const Vec3 roadColor{0.105f, 0.110f, 0.118f};
    {
        trees_.clear(); trees_.reserve(1280); auto isClearOfRoads = [](float tx, float tz) -> bool { if (std::fabs(tx) < 24.0f || std::fabs(tz) < 24.0f) return false; if (std::fabs(tx) <= 225.0f && std::fabs(tz) <= 225.0f && (std::fabs(tx - std::round(tx / 80.0f) * 80.0f) < 13.5f || std::fabs(tz - std::round(tz / 80.0f) * 80.0f) < 13.5f)) return false; if (std::fabs(std::fabs(tx) - 5200.0f) < 24.0f || std::fabs(std::fabs(tz) - 5200.0f) < 24.0f) return false; return true; };
        auto th = [](uint32_t s) -> uint32_t { uint32_t h = s * 747796405u + 2891336453u; h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u; return (h >> 22u) ^ h; };
        auto hf = [&](uint32_t s) -> float { return static_cast<float>(th(s) & 0x00FFFFFFu) / static_cast<float>(0x01000000u); };
        auto addT = [&](float tx, float tz, uint8_t sp, uint32_t s) { if (!isClearOfRoads(tx, tz)) return;
            const float ty = worldGroundHeight({tx, 0.0f, tz});
            const float r0 = hf(s + 1u), r1 = hf(s + 2u), r2 = hf(s + 3u);
            ProceduralTreeInstance t; t.position = {tx, ty, tz}; t.yawRad = r2 * 6.2831853f; t.species = sp; t.seed = s;
            if (sp == 5) { t.trunkRadius = 0.0f; t.trunkHeight = 0.0f; t.crownRadius = 0.9f + 0.7f * r0; }
            else if (sp == 3) { t.trunkRadius = 0.28f + 0.08f * r0; t.trunkHeight = 7.5f + 3.5f * r1; t.crownRadius = 2.8f + r0; }
            else if (sp == 0) { t.trunkRadius = 0.34f + 0.14f * r0; t.trunkHeight = 6.2f + 4.0f * r1; t.crownRadius = 2.4f + 1.3f * r0; }
            else if (sp == 4) { t.trunkRadius = 0.24f + 0.08f * r0; t.trunkHeight = 5.4f + 2.2f * r1; t.crownRadius = 2.3f + 0.8f * r0; }
            else { t.trunkRadius = 0.36f + 0.16f * r0; t.trunkHeight = 5.8f + 2.8f * r1; t.crownRadius = 3.0f + 1.5f * r0; }
            trees_.push_back(t);
        };
        uint32_t sg = 1001u; int n = 0;
        while (n < 550) {
            const uint32_t s = sg++; const float tx = -580.0f + 1160.0f * hf(s * 3u + 1u), tz = -1050.0f + 720.0f * hf(s * 3u + 2u);
            if (std::fabs(tx) < 34.0f || std::hypot(tx - 102.0f, tz + 404.0f) < 52.0f || worldGroundHeight({tx, 0.0f, tz}) < -0.5f) continue;
            const uint32_t r = th(s * 7u) % 100u; addT(tx, tz, (r < 42u) ? 0 : (r < 68u) ? 1 : (r < 86u) ? 2 : 5, s); ++n;
        }
             n = 0;
        for (int i = 0; i < 45 && n < 180; ++i) {
            const float zb = -320.0f + static_cast<float>(i) * 14.5f;
            if (std::fabs(std::fmod(std::fabs(zb) + 20.0f, 80.0f) - 20.0f) < 12.0f) continue;
            for (int side = -1; side <= 1 && n < 180; side += 2) { const uint32_t s = sg++; addT(static_cast<float>(side) * (15.0f + 7.0f * hf(s)), zb, ((th(s) % 2u) == 0u) ? 4 : 1, s); ++n; }
        }
        for (int i = 0; i < 120 && n < 180; ++i) { const uint32_t s = sg++; addT(((i % 2) == 0 ? -1.0f : 1.0f) * (16.5f + 5.0f * hf(s)), -1040.0f + static_cast<float>(i) * 5.8f, (i % 3 == 0) ? 1 : 4, s); ++n; }
        n = 0;
        while (n < 140) {
            const uint32_t s = sg++; const bool m = (n >= 70);
            const float tx = m ? (-60.0f + 460.0f * hf(s * 5u + 1u)) : (-420.0f + 840.0f * hf(s * 5u + 1u));
            const float tz = m ? (2310.0f + 175.0f * hf(s * 5u + 2u)) : (248.0f + 137.0f * hf(s * 5u + 2u));
            if (std::fabs(tx) < 22.0f || (m && tx > 120.0f && tx < 400.0f && tz > 2350.0f && tz < 2410.0f)) continue;
            addT(tx, tz, ((th(s * 11u) % 10u) < 7u) ? 3 : 5, s); ++n;
        }
        n = 0;
        while (n < 350) {
            const uint32_t s = sg++; const uint32_t z = th(s * 13u) % 3u; float tx = 0.0f, tz = 0.0f;
            if (z == 0u) { tx = -2150.0f + 700.0f * hf(s * 3u + 1u); tz = 1450.0f + 700.0f * hf(s * 3u + 2u); }
            else if (z == 1u) { tx = 1450.0f + 700.0f * hf(s * 3u + 1u); tz = -2150.0f + 700.0f * hf(s * 3u + 2u); if (std::fabs(tx - 1800.0f) < 95.0f && std::fabs(tz + 1800.0f) < 95.0f) continue; }
            else { const float a = hf(s * 3u + 1u) * 6.2831853f, rad = 750.0f + 900.0f * hf(s * 3u + 2u); tx = std::cos(a) * rad; tz = std::sin(a) * rad; }
            if (std::fabs(tx) < 28.0f || std::fabs(tz) < 28.0f || std::fabs(std::fabs(tx) - 1800.0f) < 24.0f || std::fabs(std::fabs(tz) - 1800.0f) < 24.0f || worldGroundHeight({tx, 0.0f, tz}) < -0.5f) continue;
            const uint32_t r = th(s * 17u) % 100u; addT(tx, tz, (r < 38u) ? 1 : (r < 62u) ? 2 : (r < 84u) ? 0 : 5, s); ++n;
        }   
    }
    push("North_Connector_Highway", "HighwayRing", MeshKind::Road, {0.0f, 0.01f, -425.0f}, {22.0f, 0.08f, 160.0f}, roadColor, 0.24f, 0.38f); push("South_Connector_Causeway", "HighwayRing", MeshKind::Road, {0.0f, 0.05f, 452.5f}, {18.0f, 0.10f, 300.0f}, roadColor, 0.24f, 0.38f); for (int r = 0; r < 8; ++r) { const float rx = 478.0f + static_cast<float>(r) * 10.0f; const float ry = 1.15f - (static_cast<float>(r) / 7.0f) * (1.15f - 0.02f); push("East_Castle_Connector_Ramp_" + std::to_string(r + 1), "HighwayRing", MeshKind::Road, {rx, ry, 0.0f}, {11.0f, 0.12f, 16.0f}, roadColor, 0.24f, 0.38f); } push("West_Island_Causeway", "HighwayRing", MeshKind::Road, {-567.5f, 0.04f, 0.0f}, {170.0f, 0.10f, 16.0f}, roadColor, 0.24f, 0.38f); for (int a = 0; a < 5; ++a) { const float ax = 16.0f + static_cast<float>(a) * 12.0f; const float ay = worldGroundHeight({ax, 0.0f, -404.0f}) + 0.05f; push("FoothillVillage_Access_" + std::to_string(a + 1), "FoothillVillage", MeshKind::Road, {ax, ay, -404.0f}, {14.0f, 0.10f, 10.0f}, roadColor, 0.24f, 0.38f); } push("AlpineObservatory_Spur", "AlpineObservatory", MeshKind::Road, {90.0f, worldGroundHeight({90.0f, 0.0f, -2600.0f}) + 0.05f, -2600.0f}, {180.0f, 0.10f, 16.0f}, roadColor, 0.24f, 0.38f); push("ContainerPort_Spur", "ContainerPort", MeshKind::Road, {2400.0f, 0.04f, 65.0f}, {16.0f, 0.08f, 130.0f}, roadColor, 0.24f, 0.38f); push("MarinaResort_Spur", "MarinaResort", MeshKind::Road, {65.0f, 0.02f, 2400.0f}, {130.0f, 0.08f, 16.0f}, roadColor, 0.24f, 0.38f); push("CanyonMesa_Spur", "CanyonMesa", MeshKind::Road, {-2400.0f, 0.02f, 98.0f}, {16.0f, 0.08f, 196.0f}, roadColor, 0.24f, 0.38f); push("TechPark_Spur_W", "NortheastTechPark", MeshKind::Road, {900.0f, 0.01f, -1800.0f}, {1800.0f, 0.08f, 16.0f}, roadColor, 0.24f, 0.38f); push("TechPark_Spur_S", "NortheastTechPark", MeshKind::Road, {1800.0f, 0.01f, -900.0f}, {16.0f, 0.08f, 1800.0f}, roadColor, 0.24f, 0.38f); push("WindmillValley_Spur_E", "SouthwestWindmillValley", MeshKind::Road, {-900.0f, 0.01f, 1800.0f}, {1800.0f, 0.08f, 16.0f}, roadColor, 0.24f, 0.38f); push("WindmillValley_Spur_N", "SouthwestWindmillValley", MeshKind::Road, {-1800.0f, 0.01f, 900.0f}, {16.0f, 0.08f, 1800.0f}, roadColor, 0.24f, 0.38f); { const float kBlockZMin[4] = {-147.0f, -67.0f, 13.0f, 93.0f}; const float kBlockZMax[4] = {-93.0f, -13.0f, 67.0f, 147.0f}; const Vec3 kPalette[5] = {{0.76f, 0.24f, 0.20f}, {0.88f, 0.72f, 0.26f}, {0.28f, 0.54f, 0.36f}, {0.86f, 0.46f, 0.20f}, {0.91f, 0.89f, 0.84f}}; for (int blockIdx = 0; blockIdx < 4; ++blockIdx) { const float zMin = kBlockZMin[blockIdx]; const float zCenter = 0.5f * (zMin + kBlockZMax[blockIdx]); const std::string blk = std::to_string(blockIdx); push("OldTown_QuayWall_" + blk, "OldTownWaterfront", MeshKind::Cathedral, {193.6f, 0.75f, zCenter}, {2.0f, 1.6f, 54.0f}, {0.54f, 0.53f, 0.50f}, 0.86f, 0.05f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; push("OldTown_Promenade_" + blk, "OldTownWaterfront", MeshKind::Cathedral, {189.0f, 0.08f, zCenter}, {7.2f, 0.16f, 54.0f}, {0.60f, 0.58f, 0.55f}, 0.88f, 0.03f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; const float width = 6.75f; const float depth = 11.2f; const float xCenter = 179.4f; for (int hIdx = 0; hIdx < 8; ++hIdx) { const float hz = zMin + (static_cast<float>(hIdx) + 0.5f) * width; const int floors = 3 + ((blockIdx * 7 + hIdx * 3) % 3); const float wallH = static_cast<float>(floors) * 3.15f; const float roofH = 3.8f + static_cast<float>(hIdx % 3) * 0.65f; const Vec3 wallCol = kPalette[(blockIdx * 3 + hIdx) % 5]; const Vec3 roofCol = ((blockIdx + hIdx) % 2 == 0) ? Vec3{0.64f, 0.21f, 0.14f} : Vec3{0.24f, 0.31f, 0.40f}; const std::string tag = blk + "_" + std::to_string(hIdx); push("OldTown_House_" + tag, "OldTownWaterfront", MeshKind::Cathedral, {xCenter, wallH * 0.5f, hz}, {depth, wallH, width - 0.06f}, wallCol, 0.82f, 0.04f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; push("OldTown_GableWall_" + tag, "OldTownWaterfront", MeshKind::Cathedral, {xCenter, wallH + roofH * 0.5f, hz}, {depth + 0.14f, roofH, width - 0.12f}, wallCol, 0.82f, 0.04f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; staticMeshes_.back().isGablePrism = true; push("OldTown_GableRoof_" + tag, "OldTownWaterfront", MeshKind::Cathedral, {xCenter, wallH + roofH * 0.5f + 0.16f, hz}, {depth + 0.75f, roofH + 0.28f, width + 0.42f}, roofCol, 0.76f, 0.06f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; staticMeshes_.back().isGablePrism = true; for (int fl = 0; fl < floors; ++fl) { const float wy = 1.65f + static_cast<float>(fl) * 3.15f; for (int w = 0; w < 2; ++w) { const float wz = hz + (w == 0 ? -1.55f : 1.55f); push("OldTown_Win_" + tag + "_" + std::to_string(fl) + "_" + std::to_string(w), "OldTownWaterfront", MeshKind::Cathedral, {185.05f, wy, wz}, {0.14f, 1.55f, 1.15f}, {0.14f, 0.20f, 0.26f}, 0.16f, 0.72f); staticMeshes_.back().materialType = MaterialType4K::GlassSkyscraper4K; } } if (hIdx % 2 == 0) { push("OldTown_DormerRoof_" + tag, "OldTownWaterfront", MeshKind::Cathedral, {xCenter + depth * 0.30f, wallH + roofH * 0.42f, hz}, {1.65f, 1.15f, 2.25f}, roofCol, 0.76f, 0.06f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; staticMeshes_.back().yawRad = 1.5707963f; staticMeshes_.back().isGablePrism = true; push("OldTown_DormerWin_" + tag, "OldTownWaterfront", MeshKind::Cathedral, {xCenter + depth * 0.30f + 0.85f, wallH + roofH * 0.30f, hz}, {0.16f, 0.95f, 0.95f}, {0.14f, 0.20f, 0.26f}, 0.18f, 0.70f); staticMeshes_.back().materialType = MaterialType4K::GlassSkyscraper4K; } if (hIdx % 2 == 1 || hIdx % 3 == 0) { push("OldTown_Chimney_" + tag, "OldTownWaterfront", MeshKind::Cathedral, {xCenter - depth * 0.22f, wallH + roofH + 0.55f, hz + (hIdx % 2 == 0 ? 1.45f : -1.45f)}, {0.85f, 1.85f, 0.85f}, {0.58f, 0.28f, 0.22f}, 0.86f, 0.04f); staticMeshes_.back().materialType = MaterialType4K::CathedralStone4K; } } } } rebuildSpatialCellGrid();
}
void DriveVerseGame::rebuildSpatialCellGrid() { spatialCells_.clear(); globalMacroMeshIndices_.clear(); constexpr float kCellSize = 120.0f; std::unordered_map<int64_t, size_t> cellLookup;
for (size_t i = 0; i < staticMeshes_.size(); ++i) { const StaticMesh& m = staticMeshes_[i]; const float maxDim = std::max({m.scale.x, m.scale.y, m.scale.z}); if (maxDim >= 180.0f) { globalMacroMeshIndices_.push_back(i); continue; } const int cx = static_cast<int>(std::floor(m.position.x / kCellSize)); const int cz = static_cast<int>(std::floor(m.position.z / kCellSize)); const int64_t key = (static_cast<int64_t>(cx) << 32) ^ static_cast<uint32_t>(cz); const Vec3 half = m.scale * 0.5f; const float maxXZ = std::max(half.x, half.z); const Vec3 mMin{m.position.x - maxXZ, m.position.y - half.y, m.position.z - maxXZ}; const Vec3 mMax{m.position.x + maxXZ, m.position.y + half.y, m.position.z + maxXZ}; auto it = cellLookup.find(key); if (it == cellLookup.end()) { cellLookup[key] = spatialCells_.size(); spatialCells_.push_back(SpatialCell{cx, cz, mMin, mMax, {i}}); } else { SpatialCell& cell = spatialCells_[it->second]; cell.boundsMin = {std::min(cell.boundsMin.x, mMin.x), std::min(cell.boundsMin.y, mMin.y), std::min(cell.boundsMin.z, mMin.z)}; cell.boundsMax = {std::max(cell.boundsMax.x, mMax.x), std::max(cell.boundsMax.y, mMax.y), std::max(cell.boundsMax.z, mMax.z)}; cell.meshIndices.push_back(i); } } }

// ============================================================================
// 34+ Dynamic Point Lights (24 City Streetlights + 6 Cathedral + 4 Stadium)
// ============================================================================
void DriveVerseGame::buildLights() {
    for (int i = 0; i < 24; ++i) {
        float x = static_cast<float>((i % 6) - 2) * 80.0f + 9.5f;
        float z = static_cast<float>((i / 6) - 2) * 80.0f + 9.5f;
        lights_.push_back({"Streetlight_" + std::to_string(i + 1),
                           {x, 8.8f, z}, {1.0f, 0.88f, 0.65f}, 14.0f, 38.0f, true});
    }
    for (int i = 0; i < 6; ++i) {
        lights_.push_back({"CathedralGoldenLight_" + std::to_string(i + 1),
                           {274.0f + static_cast<float>(i) * 6.5f, 14.0f, 40.0f},
                           {1.0f, 0.78f, 0.36f}, 24.0f, 55.0f, false});
    }
    const Vec3 st{340.0f, 0.0f, -220.0f};
    for (int f = 0; f < 4; ++f) {
        float fx = st.x + (f % 2 == 0 ? -58.0f : 58.0f);
        float fz = st.z + (f < 2 ? -40.0f : 40.0f);
        lights_.push_back({"StadiumFloodlight_" + std::to_string(f + 1),
                           {fx, 43.0f, fz}, {0.96f, 0.98f, 1.0f}, 85.0f, 160.0f, false});
    }
}

// ============================================================================
// Spawn All 33 Vehicles with Configured Doors & Real-Life Plates
// ============================================================================
void DriveVerseGame::spawnVehicles() {
    vehicles_.reserve(catalog_.size());
    std::string lastPickedHex;
    for (size_t i = 0; i < catalog_.size(); ++i) {
        const VehicleSpec& spec = catalog_[i];
        VehicleInstance v;
        v.specIndex = static_cast<int>(i);
        char plateBuf[32];
        std::snprintf(plateBuf, sizeof(plateBuf), "KL 07 DV %04zu", 1001 + i);
        v.plateNumber = plateBuf;

        // Place first vehicle (Lamborghini Aventador) & Tata Tiago near player spawn
        if (spec.id == "tata_tiago") {
            v.position = {16.0f, 0.0f, 12.0f};
            v.isTrafficAI = false;
        } else if (i == 0) {
            v.position = {0.0f, 0.0f, 4.0f};
            v.isTrafficAI = false;
        } else {
            int lane = static_cast<int>(i % 5) - 2;
            const bool northbound = (i % 2 == 0);
            v.aiLaneIndex = lane;
            v.position = {
                static_cast<float>(lane) * 80.0f + (northbound ? 4.0f : -4.0f),
                0.0f,
                -180.0f + static_cast<float>(i) * 12.0f
            };
            v.yawRad = northbound ? 0.0f : kPi;
            v.aiTargetSpeedKmh = std::min(55.0f, spec.topSpeedKmh * 0.45f);
            v.isTrafficAI = true;
            v.offeringLift = (i % 3 == 0);
            if (v.isTrafficAI) {
                if (const TrafficVehicleProfile* p = findTrafficProfile(spec.id)) {
                    v.hasTrafficIdentity = true;
                    v.trafficDimensions = {p->widthM, p->heightM, p->lengthM};
                    v.trafficWheelbaseM = p->wheelbaseM;
                    v.trafficGroundClearanceM = p->groundClearanceM;
                    v.trafficWheelRadiusM = p->wheelRadiusM;
                    if (!p->factoryPaints.empty()) {
                        float totalWeight = 0.0f;
                        for (const auto& opt : p->factoryPaints) {
                            if (p->factoryPaints.size() > 1 && opt.hexCode == lastPickedHex) continue;
                            totalWeight += opt.marketWeight;
                        }
                        const uint32_t seed = static_cast<uint32_t>(i * 2654435761u + 1013904223u);
                        float roll = (static_cast<float>(seed % 10000u) / 10000.0f) * totalWeight;
                        const FactoryPaintOption* chosen = &p->factoryPaints[0];
                        for (const auto& opt : p->factoryPaints) {
                            if (p->factoryPaints.size() > 1 && opt.hexCode == lastPickedHex) continue;
                            roll -= opt.marketWeight;
                            if (roll <= 0.0f) { chosen = &opt; break; }
                        }
                        v.trafficPaintColor = chosen->rgb;
                        v.trafficPaintRoughness = chosen->roughness;
                        v.trafficPaintMetallic = chosen->metallic;
                        v.trafficPaintClearcoat = chosen->clearcoat;
                        v.trafficPaintFinish = chosen->finish;
                        v.trafficPaintName = chosen->name;
                        v.trafficPaintHex = chosen->hexCode;
                        lastPickedHex = chosen->hexCode;
                    }
                }
            }
        }

        if (spec.isPolice && police_.patrolVehicleIndex < 0) {
            police_.patrolVehicleIndex = static_cast<int>(i);
        }

        // Configure 5 door hinge/handle sockets relative to vehicle dimensions
        float halfW = spec.dimensions.x * 0.5f;
        float halfL = spec.dimensions.z * 0.5f;
        float handleH = spec.dimensions.y * 0.58f;

        // 0: Front Right, 1: Front Left, 2: Rear Right, 3: Rear Left, 4: Boot
        v.doors[0] = {0.0f, 0.0f, { halfW, handleH,  0.45f}, { 0.04f, 0.0f, -0.82f}, 1.18f, true};
        v.doors[1] = {0.0f, 0.0f, {-halfW, handleH,  0.45f}, {-0.04f, 0.0f, -0.82f}, 1.18f, false};
        v.doors[2] = {0.0f, 0.0f, { halfW, handleH, -0.55f}, { 0.04f, 0.0f, -0.78f}, 1.15f, true};
        v.doors[3] = {0.0f, 0.0f, {-halfW, handleH, -0.55f}, {-0.04f, 0.0f, -0.78f}, 1.15f, false};
        v.doors[4] = {0.0f, 0.0f, { 0.0f,  handleH + 0.25f, -halfL}, {0.0f, -0.25f, -0.15f}, 1.25f, true};

        vehicles_.push_back(v);
    }
}

void DriveVerseGame::spawnNPCsAndFootball() {
    // 24 Walking City NPCs
    for (int i = 0; i < 24; ++i) {
        WalkingNPC n;
        n.id = static_cast<uint32_t>(i + 1);
        n.name = "Citizen_" + std::to_string(i + 1);
        float bx = static_cast<float>((i % 5) - 2) * 80.0f + 10.5f;
        float bz = static_cast<float>((i / 5) - 2) * 80.0f + 10.5f;
        n.position = {bx, 0.0f, bz};
        n.patrolMin = {bx, 0.0f, bz - 35.0f};
        n.patrolMax = {bx, 0.0f, bz + 35.0f};
        n.walkSpeed = 1.2f + 0.1f * static_cast<float>(i % 5);
        n.shirtColor = {0.2f + 0.15f * (i % 5), 0.3f + 0.12f * (i % 4), 0.7f - 0.1f * (i % 4)};
        npcs_.push_back(n);
    }

    // 5v5 Football Match (10 players + 1 Referee = 11 actors)
    football_.actors.clear();
    const Vec3 st{340.0f, 0.0f, -220.0f};
    const std::array<Vec3, 5> blueOffsets = {{
        {-42.0f, 0.0f, 0.0f}, {-24.0f, 0.0f, -12.0f}, {-24.0f, 0.0f, 12.0f},
        {-10.0f, 0.0f, -8.0f}, {-8.0f, 0.0f, 8.0f}
    }};
    for (int i = 0; i < 5; ++i) {
        Vec3 bp = st + blueOffsets[i];
        football_.actors.push_back({"Blue_" + std::to_string(i + 1), 0, bp, bp, 0.0f});
        Vec3 rp = st + Vec3{-blueOffsets[i].x, 0.0f, -blueOffsets[i].z};
        football_.actors.push_back({"Red_" + std::to_string(i + 1), 1, rp, rp, kPi});
    }
    football_.actors.push_back({"Referee", 2, st + Vec3{0.0f, 0.0f, -16.0f}, st + Vec3{0.0f, 0.0f, -16.0f}, 0.0f});
    football_.ballPos = st + Vec3{0.0f, 0.35f, 0.0f};
}

// ============================================================================
// 130,000+ 10-Year Stock Market (36 Tickers x 3,650 Daily Candles = 131,400)
// ============================================================================
void DriveVerseGame::buildTenYearStockMarket() {
    static const char* kSymbols[36] = {
        "DVAUTO", "LSCORP", "PETROX", "AERO17", "VOXEL", "STADIA",
        "HCTRMG", "TIAGO",  "ALPHD",  "GTRNSM", "RTOFIN", "METRO7",
        "CATHGD", "FORST4", "CABNET", "BIKEX",  "BUSLN",  "SKYBLD",
        "NYBLVD", "BRDG1K", "AMBLNC", "PATROL", "CAFE24", "RENTAL",
        "SOLARX", "VULK3D", "CHIPARM","CLOUDG", "STEELX", "TIRES9",
        "OILTNK", "BANKDV", "INSURE", "INFRA8", "RAIL7W", "LOGIST"
    };

    constexpr int kDaysInTenYears = 3650;
    stockMarket_.reserve(36);
    for (int i = 0; i < 36; ++i) {
        StockTicker t;
        t.symbol = kSymbols[i];
        t.companyName = std::string(kSymbols[i]) + " Industries Ltd.";
        t.volatility = 0.012f + 0.004f * static_cast<float>(i % 6);
        float price = 120.0f + static_cast<float>(i * 47 % 900);
        t.tenYearDailyHistory.resize(kDaysInTenYears);
        for (int d = 0; d < kDaysInTenYears; ++d) {
            float delta = (nextRand01() - 0.492f) * 2.0f * t.volatility;
            price = std::max(15.0f, price * (1.0f + delta));
            t.tenYearDailyHistory[d] = price;
        }
        t.openPrice = price;
        t.currentPrice = price;
        stockMarket_.push_back(t);
    }
}

// ============================================================================
// 2-Bone Analytical Hand-IK Solver (Law of Cosines + Pole Vector Constraint)
// ============================================================================
TwoBoneIKResult DriveVerseGame::solveTwoBoneHandIK(
    const Vec3& shoulder,
    const Vec3& target,
    const Vec3& poleHint,
    float upperLen,
    float lowerLen) {
    TwoBoneIKResult res;
    res.shoulderPos = shoulder;

    Vec3 toTarget = target - shoulder;
    float dist = length(toTarget);
    float maxReach = (upperLen + lowerLen) * 0.999f;
    float minReach = std::fabs(upperLen - lowerLen) + 0.01f;
    float clampedDist = clampf(dist, minReach, maxReach);

    Vec3 dir = normalize(toTarget);
    Vec3 poleDir = poleHint - shoulder;
    // Project poleHint perpendicular to shoulder->target axis
    poleDir = poleDir - dir * dot(poleDir, dir);
    if (length(poleDir) < 1e-4f) {
        poleDir = {0.0f, -1.0f, 0.0f};
        poleDir = poleDir - dir * dot(poleDir, dir);
    }
    Vec3 bendAxis = normalize(poleDir);

    // Law of cosines for shoulder angle alpha
    float cosAlpha = (upperLen * upperLen + clampedDist * clampedDist - lowerLen * lowerLen) /
                     (2.0f * upperLen * clampedDist);
    cosAlpha = clampf(cosAlpha, -1.0f, 1.0f);
    float sinAlpha = std::sqrt(std::max(0.0f, 1.0f - cosAlpha * cosAlpha));

    res.elbowPos = shoulder + dir * (upperLen * cosAlpha) + bendAxis * (upperLen * sinAlpha);
    res.handPos = shoulder + dir * clampedDist;
    res.reachError = length(target - res.handPos);
    res.targetReached = (res.reachError < 0.03f);
    return res;
}

Vec3 DriveVerseGame::computeDoorHandleWorldPos(const VehicleInstance& veh, int doorIdx) const {
    const VehicleSpec& spec = catalog_[veh.specIndex];
    const DoorState& door = veh.doors[static_cast<size_t>(doorIdx)];
    float angle = door.openAmount * door.maxAngleRad;

    Vec3 localHandle;
    if (spec.doorMechanism == DoorMechanism::ScissorUpward) {
        // Rotate upward around local X axis (scissor door)
        float c = std::cos(angle);
        float s = std::sin(angle);
        localHandle = {
            door.localHingeOffset.x + door.localHandleOffset.x,
            door.localHingeOffset.y + (-door.localHandleOffset.z * s),
            door.localHingeOffset.z + ( door.localHandleOffset.z * c)
        };
    } else if (spec.doorMechanism == DoorMechanism::SlidingRear && (doorIdx == 2 || doorIdx == 3)) {
        // Slide rearward along local Z axis (Toyota Alphard)
        localHandle = {
            door.localHingeOffset.x + (door.isRightSide ? 0.14f : -0.14f) * std::min(1.0f, door.openAmount * 4.0f),
            door.localHingeOffset.y,
            door.localHingeOffset.z + door.localHandleOffset.z - 0.85f * door.openAmount
        };
    } else if (doorIdx == 4) {
        // Boot lid hinges upward
        float c = std::cos(angle);
        float s = std::sin(angle);
        localHandle = {
            door.localHingeOffset.x,
            door.localHingeOffset.y + door.localHandleOffset.y * c - door.localHandleOffset.z * s,
            door.localHingeOffset.z + door.localHandleOffset.y * s + door.localHandleOffset.z * c
        };
    } else {
        // Standard outward swing around Y axis
        float signedAngle = door.isRightSide ? -angle : angle;
        float c = std::cos(signedAngle);
        float s = std::sin(signedAngle);
        localHandle = {
            door.localHingeOffset.x + door.localHandleOffset.x * c + door.localHandleOffset.z * s,
            door.localHingeOffset.y + door.localHandleOffset.y,
            door.localHingeOffset.z - door.localHandleOffset.x * s + door.localHandleOffset.z * c
        };
    }

    float cy = std::cos(veh.yawRad);
    float sy = std::sin(veh.yawRad);
    return {
        veh.position.x + localHandle.x * cy + localHandle.z * sy,
        veh.position.y + localHandle.y,
        veh.position.z - localHandle.x * sy + localHandle.z * cy
    };
}

bool DriveVerseGame::triggerNearestDoorHandIK() {
    int bestVeh = -1;
    int bestDoor = 0;
    float bestDist = 4.5f;

    for (size_t i = 0; i < vehicles_.size(); ++i) {
        const VehicleSpec& spec = catalog_[vehicles_[i].specIndex];
        if (spec.doorMechanism == DoorMechanism::NoneMotorcycle ||
            spec.doorMechanism == DoorMechanism::OpenSide) {
            continue;
        }
        int doorCount = (spec.category == VehicleCategory::SupercarSports) ? 2 : 5;
        for (int d = 0; d < doorCount; ++d) {
            Vec3 handle = computeDoorHandleWorldPos(vehicles_[i], d);
            float dist = length(handle - (player_.position + Vec3{0.0f, 1.1f, 0.0f}));
            if (dist <= bestDist) {
                bestDist = dist;
                bestVeh = static_cast<int>(i);
                bestDoor = d;
            }
        }
    }

    if (bestVeh < 0) return false;

    auto& door = vehicles_[bestVeh].doors[static_cast<size_t>(bestDoor)];
    bool shouldOpen = (door.openAmount < 0.5f);
    door.targetOpen = shouldOpen ? 1.0f : 0.0f;

    player_.handIK.targetVehicleIndex = bestVeh;
    player_.handIK.targetDoorIndex = bestDoor;
    player_.handIK.openingDoor = shouldOpen;
    player_.handIK.phase = HandIKPhase::ReachingHandle;
    player_.handIK.phaseProgress = 0.0f;
    return true;
}

void DriveVerseGame::stepHandIKDoor(float dt) {
    auto& ik = player_.handIK;
    if (ik.phase == HandIKPhase::Idle || ik.targetVehicleIndex < 0) return;

    VehicleInstance& veh = vehicles_[static_cast<size_t>(ik.targetVehicleIndex)];
    DoorState& door = veh.doors[static_cast<size_t>(ik.targetDoorIndex)];
    Vec3 handleWorld = computeDoorHandleWorldPos(veh, ik.targetDoorIndex);

    // Position player shoulder at natural reach distance beside the door
    Vec3 shoulder = player_.position + Vec3{0.22f, 1.38f, 0.0f};
    Vec3 poleHint = shoulder + Vec3{0.25f, -0.35f, -0.20f};

    if (ik.phase == HandIKPhase::ReachingHandle) {
        ik.phaseProgress = std::min(1.0f, ik.phaseProgress + dt * 3.2f);
        Vec3 restHand = shoulder + Vec3{0.05f, -0.45f, 0.18f};
        Vec3 target = lerp3(restHand, handleWorld, ik.phaseProgress);
        ik.currentPose = solveTwoBoneHandIK(shoulder, target, poleHint, ik.upperArmLen, ik.forearmLen);
        if (ik.phaseProgress >= 1.0f) {
            ik.phase = HandIKPhase::MovingDoor;
            ik.phaseProgress = 0.0f;
        }
    } else if (ik.phase == HandIKPhase::MovingDoor) {
        ik.phaseProgress = std::min(1.0f, ik.phaseProgress + dt * 1.45f);
        door.openAmount = ik.openingDoor ? ik.phaseProgress : (1.0f - ik.phaseProgress);
        handleWorld = computeDoorHandleWorldPos(veh, ik.targetDoorIndex);
        ik.currentPose = solveTwoBoneHandIK(shoulder, handleWorld, poleHint, ik.upperArmLen, ik.forearmLen);
        if (ik.phaseProgress >= 1.0f) {
            door.openAmount = door.targetOpen;
            ik.phase = HandIKPhase::Retracting;
            ik.phaseProgress = 0.0f;
        }
    } else if (ik.phase == HandIKPhase::Retracting) {
        ik.phaseProgress = std::min(1.0f, ik.phaseProgress + dt * 3.5f);
        Vec3 restHand = shoulder + Vec3{0.05f, -0.45f, 0.18f};
        Vec3 target = lerp3(handleWorld, restHand, ik.phaseProgress);
        ik.currentPose = solveTwoBoneHandIK(shoulder, target, poleHint, ik.upperArmLen, ik.forearmLen);
        if (ik.phaseProgress >= 1.0f) {
            ik.phase = HandIKPhase::Idle;
            ik.phaseProgress = 0.0f;
        }
    }
}

// ============================================================================
// Realistic Automatic Transmission with Real-Life Speed Limit & Shift Speed-Dip
// ============================================================================
void DriveVerseGame::stepVehicleTransmission(VehicleInstance& veh, float throttle, float dt) {
    const VehicleSpec& spec = catalog_[veh.specIndex];
    float speedMps = veh.speedKmh * kKmhToMps;

    // Gear speed band thresholds
    float gearTopKmh = spec.topSpeedKmh * (static_cast<float>(veh.currentGear) / static_cast<float>(spec.gearCount));
    float prevGearTopKmh = (veh.currentGear > 1)
        ? spec.topSpeedKmh * (static_cast<float>(veh.currentGear - 1) / static_cast<float>(spec.gearCount))
        : 0.0f;

    // Automatic upshift trigger
    if (veh.shiftTimer <= 0.0f && !veh.isReversing && throttle > 0.25f &&
        veh.currentGear < spec.gearCount && veh.speedKmh >= gearTopKmh * 0.96f) {
        veh.currentGear++;
        veh.shiftTimer = spec.shiftCutSeconds;
        veh.inShiftDip = true;
        veh.lastShiftSpeedDropKmh = 0.0f;
    }

    // Automatic downshift trigger
    if (veh.shiftTimer <= 0.0f && !veh.isReversing && veh.currentGear > 1 &&
        veh.speedKmh < prevGearTopKmh * 0.80f) {
        veh.currentGear--;
    }

    // Aerodynamic + rolling drag
    float aeroDrag = 0.00042f * speedMps * speedMps + 0.22f;

    if (veh.shiftTimer > 0.0f) {
        // Torque cut during automatic shift -> natural slight speed dip (~1.5 - 3.5 km/h)
        veh.shiftTimer = std::max(0.0f, veh.shiftTimer - dt);
        float beforeKmh = veh.speedKmh;
        float dipDecelMps2 = std::max(aeroDrag + 1.45f, 1.8f);
        speedMps = std::max(0.0f, speedMps - dipDecelMps2 * dt);
        veh.speedKmh = speedMps * kMpsToKmh;
        veh.lastShiftSpeedDropKmh += std::max(0.0f, beforeKmh - veh.speedKmh);
        if (veh.shiftTimer <= 0.0f) {
            veh.inShiftDip = false;
        }
    } else {
        float gearFactor = 1.18f - 0.08f * static_cast<float>(veh.currentGear - 1);
        float netAccel = 0.0f;
        if (veh.isReversing && throttle < -0.01f && veh.fuelPercent > 0.0f) {
            netAccel = spec.accelMps2 * (-throttle) * 0.45f - aeroDrag;
            veh.fuelPercent = std::max(0.0f, veh.fuelPercent - 0.008f * (-throttle) * dt);
            veh.brakeLightsOn = false;
        } else if (throttle > 0.01f && veh.isReversing) {
            netAccel = -spec.brakeMps2 * throttle - aeroDrag;
            veh.brakeLightsOn = true;
        } else if (throttle > 0.01f && veh.fuelPercent > 0.0f) {
            netAccel = spec.accelMps2 * throttle * gearFactor - aeroDrag;
            veh.fuelPercent = std::max(0.0f, veh.fuelPercent - 0.008f * throttle * dt);
            veh.brakeLightsOn = false;
        } else if (throttle < -0.01f) {
            netAccel = -spec.brakeMps2 * (-throttle) - aeroDrag;
            veh.brakeLightsOn = true;
        } else {
            netAccel = -aeroDrag * 1.4f;
            veh.brakeLightsOn = false;
        }
        speedMps = std::max(0.0f, speedMps + netAccel * dt);
        if (speedMps < 0.05f) {
            if (throttle < -0.01f) {
                veh.isReversing = true;
                veh.currentGear = 1;
            } else if (throttle > 0.01f) {
                veh.isReversing = false;
            }
}
        const float speedLimitKmh = veh.isReversing ? 35.0f : spec.topSpeedKmh;
        veh.speedKmh = std::min(speedLimitKmh, speedMps * kMpsToKmh);
    }

    // Compute realistic engine RPM for current gear
    float newGearTop = spec.topSpeedKmh * (static_cast<float>(veh.currentGear) / static_cast<float>(spec.gearCount));
    float newGearFloor = (veh.currentGear > 1)
        ? spec.topSpeedKmh * (static_cast<float>(veh.currentGear - 1) / static_cast<float>(spec.gearCount)) * 0.65f
        : 0.0f;
    float normRpm = clampf((veh.speedKmh - newGearFloor) / std::max(10.0f, newGearTop - newGearFloor), 0.0f, 1.0f);
    veh.engineRpm = lerpf(spec.idleRpm, spec.redlineRpm, normRpm);
}

// ============================================================================
// Vehicle Entry/Exit, Hitchhiking, Economy & Main Update Loop
// ============================================================================
bool DriveVerseGame::enterOrExitNearestVehicle() {
    if (player_.activeVehicleIndex >= 0) {
        VehicleInstance& veh = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)];
        const VehicleSpec& spec = catalog_[veh.specIndex];
        veh.isPlayerControlled = false;
        float exitSide = (spec.driveSide == DriveSide::RHD) ? 2.1f : -2.1f;
        player_.position = veh.position + Vec3{std::cos(veh.yawRad) * exitSide, 0.0f, -std::sin(veh.yawRad) * exitSide};
        player_.activeVehicleIndex = -1;
        chaseCameraInitialized_ = false;
        return true;
    }

    int bestIdx = -1;
    float bestDist = 4.5f;
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        float d = length(vehicles_[i].position - player_.position);
        if (d <= bestDist) {
            bestDist = d;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx < 0) return false;

    player_.activeVehicleIndex = bestIdx;
    chaseCameraInitialized_ = false;
    vehicles_[static_cast<size_t>(bestIdx)].isPlayerControlled = true;
    vehicles_[static_cast<size_t>(bestIdx)].isTrafficAI = false;
    return true;
}

bool DriveVerseGame::selectVehicleForPlayer(int vehicleIndex) {
    if (vehicleIndex < 0 || static_cast<size_t>(vehicleIndex) >= vehicles_.size()) return false;
    if (player_.activeVehicleIndex == vehicleIndex) return true;

    if (player_.activeVehicleIndex >= 0) {
        VehicleInstance& previous = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)];
        previous.isPlayerControlled = false;
        previous.isTrafficAI = false;
    }

    VehicleInstance& selected = vehicles_[static_cast<size_t>(vehicleIndex)];
    selected.isPlayerControlled = true;
    selected.isTrafficAI = false;
    player_.activeVehicleIndex = vehicleIndex;
    chaseCameraInitialized_ = false;
    player_.position = selected.position;
    player_.yawRad = selected.yawRad;
    return true;
}

bool DriveVerseGame::askForLift() {
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        if (vehicles_[i].offeringLift &&
            length(vehicles_[i].position - player_.position) <= 18.0f) {
            vehicles_[i].aiTargetSpeedKmh = 0.0f;
            vehicles_[i].doors[1].targetOpen = 1.0f;
            vehicles_[i].doors[1].openAmount = 1.0f;
            return true;
        }
    }
    return false;
}

bool DriveVerseGame::refuelPlayerVehicle(float liters) {
    if (player_.activeVehicleIndex < 0) return false;
    VehicleInstance& veh = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)];
    if (length(veh.position - petrolStation_.stationPos) > 25.0f) return false;
    if (petrolStation_.undergroundTankLiters < liters) return false;
    double cost = static_cast<double>(liters) * 104.5;
    if (economy_.cashInr < cost) return false;

    economy_.cashInr -= cost;
    petrolStation_.undergroundTankLiters -= liters;
    petrolStation_.attendantFueling = true;
    petrolStation_.nozzleAnimProgress = 0.0f;
    veh.fuelPercent = std::min(100.0f, veh.fuelPercent + liters * 1.8f);
    return true;
}

bool DriveVerseGame::registerVehicleAtRTO(int vehicleIndex) {
    if (vehicleIndex < 0 || static_cast<size_t>(vehicleIndex) >= vehicles_.size()) return false;
    if (vehicles_[static_cast<size_t>(vehicleIndex)].rtoRegistered) return false;
    constexpr double kRtoFee = 18500.0;
    if (economy_.cashInr < kRtoFee) return false;
    economy_.cashInr -= kRtoFee;
    vehicles_[static_cast<size_t>(vehicleIndex)].rtoRegistered = true;
    economy_.registeredVehiclesCount++;
    return true;
}

bool DriveVerseGame::takeBankLoan(double amountInr) {
    if (amountInr <= 0.0 || amountInr > 50000000.0) return false;
    economy_.cashInr += amountInr;
    economy_.loanBalanceInr += amountInr;
    return true;
}

bool DriveVerseGame::buyStock(size_t tickerIdx, int shares) {
    if (tickerIdx >= stockMarket_.size() || shares <= 0) return false;
    double cost = static_cast<double>(stockMarket_[tickerIdx].currentPrice) * shares;
    if (economy_.cashInr < cost) return false;
    economy_.cashInr -= cost;
    stockMarket_[tickerIdx].sharesOwned += shares;
    return true;
}

bool DriveVerseGame::sellStock(size_t tickerIdx, int shares) {
    if (tickerIdx >= stockMarket_.size() || shares <= 0) return false;
    if (stockMarket_[tickerIdx].sharesOwned < shares) return false;
    economy_.cashInr += static_cast<double>(stockMarket_[tickerIdx].currentPrice) * shares;
    stockMarket_[tickerIdx].sharesOwned -= shares;
    return true;
}

void DriveVerseGame::update(float dt, const InputState& input) {
    dt = clampf(dt, 0.001f, 0.05f);

    // Advance 24h day-night clock (1 game hour = 60 real seconds)
    timeOfDayHours_ += dt / 60.0f;
    if (timeOfDayHours_ >= 24.0f) {
        timeOfDayHours_ -= 24.0f;
        currentDay_++;
        petrolStation_.tankerArrivedToday = false;
    }

    if (input.interactEnterExit) enterOrExitNearestVehicle();
    if (input.triggerHandIKDoor) triggerNearestDoorHandIK();
    if (input.askForLift) askForLift();
    if (input.cycleCamera) {
        const bool inBus = (player_.activeVehicleIndex >= 0 && static_cast<size_t>(player_.activeVehicleIndex) < vehicles_.size() && catalog_[static_cast<size_t>(vehicles_[static_cast<size_t>(player_.activeVehicleIndex)].specIndex)].dimensions.z > 9.0f); int nextCam = (static_cast<int>(player_.cameraMode) + 1) % (inBus ? 4 : 3);
        player_.cameraMode = static_cast<CameraMode>(nextCam);
    }

    player_.cameraYawOffset += input.lookDeltaX * 0.004f;
    player_.cameraPitchRad = clampf(player_.cameraPitchRad + input.lookDeltaY * 0.003f, -0.35f, 1.15f);

        if (player_.isDead) {
        player_.respawnTimer = std::max(0.0f, player_.respawnTimer - dt);
        player_.fallProgress = 1.0f;
        if (player_.respawnTimer <= 0.0f) {
            if (player_.activeVehicleIndex >= 0 &&
                static_cast<size_t>(player_.activeVehicleIndex) < vehicles_.size()) {
                vehicles_[static_cast<size_t>(player_.activeVehicleIndex)].isPlayerControlled = false;
                player_.activeVehicleIndex = -1;
            }
            player_.position = {-55.0f, worldGroundHeight({-55.0f, 0.0f, -40.0f}), -40.0f};
            player_.velocity = {};
            player_.health = player_.maxHealth;
            player_.isDead = false;
            player_.fallTimer = 0.0f;
            player_.fallProgress = 0.0f;
            police_.wantedStars = 0;
            police_.crimeHeat = 0.0f;
            economy_.cashInr = std::max(0.0, economy_.cashInr - 1500.0);
        }
    }

    if (player_.activeVehicleIndex < 0) {
        const float groundY = worldGroundHeight(player_.position);

        // Check oncoming traffic impact -> GTA 6 grounded collapse (ZERO sky-flying)
        if (player_.fallTimer <= 0.0f) {
            for (const auto& veh : vehicles_) {
                if (std::abs(veh.speedKmh) < 10.0f) continue;
                Vec3 diff = player_.position - veh.position;
                diff.y = 0.0f;
                const float dist = length(diff);
                if (dist < 2.25f) {
                    const float invD = dist > 0.01f ? (1.0f / dist) : 1.0f;
                    const float push = clampf(std::abs(veh.speedKmh) * 0.14f, 3.2f, 6.8f);
                    player_.velocity = {diff.x * invD * push, 0.0f, diff.z * invD * push};
                    player_.fallTimer = 2.6f;
                    player_.jiggleVel = 14.0f;
                    applyPlayerDamage(clampf(std::abs(veh.speedKmh) * 0.55f, 8.0f, 45.0f));
                    break;
                }
            }
        }

        if (player_.fallTimer > 0.0f) {
            player_.fallTimer = std::max(0.0f, player_.fallTimer - dt);
            const float targetFall = (player_.fallTimer > 0.7f) ? 1.0f : (player_.fallTimer / 0.7f);
            player_.fallProgress += (targetFall - player_.fallProgress) * clampf(dt * 9.0f, 0.0f, 1.0f);
            const float drag = std::max(0.0f, 1.0f - dt * 4.2f);
            player_.velocity.x *= drag;
            player_.velocity.z *= drag;
            player_.velocity.y = 0.0f;
            Vec3 slidePos = player_.position + player_.velocity * dt;
            if (!overlapsBuilding(staticMeshes_, slidePos, 0.35f, 0.24f)) {
                player_.position.x = slidePos.x;
                player_.position.z = slidePos.z;
            }
            player_.position.y = groundY;
        } else {
            player_.fallProgress = std::max(0.0f, player_.fallProgress - dt * 5.0f);
            const float camYaw = player_.yawRad + player_.cameraYawOffset;
        const Vec3 camFwd{std::sin(camYaw), 0.0f, std::cos(camYaw)};
        const Vec3 camRight{-std::cos(camYaw), 0.0f, std::sin(camYaw)};
        Vec3 moveDir{
            camFwd.x * input.moveForward + camRight.x * input.moveRight,
            0.0f,
            camFwd.z * input.moveForward + camRight.z * input.moveRight
        };
        const float moveMag = std::hypot(moveDir.x, moveDir.z);
        Vec3 targetVel{0.0f, 0.0f, 0.0f};
        if (moveMag > 0.05f) {
            const float clampedMag = clampf(moveMag, 0.0f, 1.0f);
            const float invMag = 1.0f / moveMag;
            const Vec3 dir{moveDir.x * invMag, 0.0f, moveDir.z * invMag};
            targetVel = dir * (clampedMag * 5.2f);
            const float targetYaw = std::atan2(dir.x, dir.z);
            float diff = targetYaw - player_.yawRad;
            while (diff > kPi) diff -= 2.0f * kPi;
            while (diff < -kPi) diff += 2.0f * kPi;
            const float turnStep = diff * clampf(dt * 12.0f, 0.0f, 1.0f);
            player_.yawRad += turnStep;
            player_.cameraYawOffset -= turnStep;
        }
        const float accelRate = clampf(dt * 10.0f, 0.0f, 1.0f);
        player_.velocity.x += (targetVel.x - player_.velocity.x) * accelRate;
        player_.velocity.z += (targetVel.z - player_.velocity.z) * accelRate;
        player_.velocity.y -= 9.81f * dt;

            Vec3 nextPos = player_.position + player_.velocity * dt;
            if (!overlapsBuilding(staticMeshes_, nextPos, 0.3f, 0.24f)) {
                player_.position.x = nextPos.x;
                player_.position.z = nextPos.z;
            }
            if (nextPos.y <= groundY) {
                if (player_.velocity.y < -2.0f) player_.jiggleVel += 6.5f;
                player_.position.y = groundY;
                player_.velocity.y = 0.0f;
            } else {
                player_.position.y = nextPos.y;
            }
            const float horizSpeed = std::sqrt(player_.velocity.x * player_.velocity.x +
                                               player_.velocity.z * player_.velocity.z);
            player_.moveBlend = clampf(horizSpeed / 5.2f, 0.0f, 1.0f);
            if (horizSpeed > 0.15f) {
                player_.walkCycle += dt * (4.2f + horizSpeed * 1.45f);
                player_.jiggleVel += std::sin(player_.walkCycle * 2.0f) * horizSpeed * 0.45f * dt;
            }
        }

        // GTA 6 Spring-damper secondary jiggle/recoil physics
        const float springForce = -72.0f * player_.jigglePos - 9.5f * player_.jiggleVel;
        player_.jiggleVel += springForce * dt;
        player_.jigglePos = clampf(player_.jigglePos + player_.jiggleVel * dt, -0.18f, 0.18f);
    } else if (input.toggleLights) {

        auto& v = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)];
        v.headlightsOn = !v.headlightsOn;
    }

    stepVehiclesAndCollisions(dt, input);
    stepDestructionAndDebris(dt);
    stepHandIKDoor(dt);
    stepNPCs(dt);
    stepFootball(dt);
    stepTrain(dt);
    stepPolice(dt);
    stepPetrolStationAndMorningTanker(dt);
    stepStockMarketTick(dt);
    updateChaseCamera(dt);
}

void DriveVerseGame::updateChaseCamera(float dt) {
    if (player_.activeVehicleIndex < 0 ||
        player_.cameraMode != CameraMode::ThirdPersonChase) {
        chaseCameraInitialized_ = false;
        return;
    }

    const VehicleInstance& vehicle =
        vehicles_[static_cast<size_t>(player_.activeVehicleIndex)];
    const VehicleSpec& spec = catalog_[static_cast<size_t>(vehicle.specIndex)]; const float dist = std::max(6.8f, spec.dimensions.z * 1.32f);
    const float height = std::max(2.5f, spec.dimensions.y * 1.42f); const float cyaw = vehicle.yawRad + player_.cameraYawOffset; const float pitchDelta = player_.cameraPitchRad - 0.25f; const float cp = std::cos(pitchDelta);
    const Vec3 desired{
        vehicle.position.x - std::sin(cyaw) * dist * cp,
        std::max(vehicle.position.y + height + std::sin(pitchDelta) * dist * 0.45f, worldGroundHeight({vehicle.position.x - std::sin(cyaw) * dist * cp, 0.0f, vehicle.position.z - std::cos(cyaw) * dist * cp}) + 0.90f),
        vehicle.position.z - std::cos(cyaw) * dist * cp
    };
    if (!chaseCameraInitialized_) {
        chaseCameraPosition_ = desired;
        chaseCameraInitialized_ = true;
        return;
    }
    const float follow = 1.0f - std::exp(-dt * 5.5f);
    chaseCameraPosition_ = lerp3(chaseCameraPosition_, desired, follow);
}

void DriveVerseGame::stepVehiclesAndCollisions(float dt, const InputState& input) {
    bool isNight = (timeOfDayHours_ < 6.0f || timeOfDayHours_ > 18.5f);

    for (size_t i = 0; i < vehicles_.size(); ++i) {
        VehicleInstance& v = vehicles_[i];
        if (v.isWrecked) {
            v.speedKmh = 0.0f;
            v.velocity = {};
            v.engineRpm = 0.0f;
            v.hazardLightsOn = true;
            continue;
        }
        if (v.isPlayerControlled) {
            v.steerAngleRad = lerpf(v.steerAngleRad, input.moveRight * 0.52f, dt * 8.0f);
            stepVehicleTransmission(v, input.moveForward, dt);
        } else if (v.isTrafficAI) {
            v.headlightsOn = isNight;
            v.isReversing = false;
            if (v.speedKmh < 0.0f) v.speedKmh = 0.0f;
            const float laneYaw = ((i % 2) == 0) ? 0.0f : kPi;
            const float yawErr = std::atan2(std::sin(laneYaw - v.yawRad), std::cos(laneYaw - v.yawRad));
            v.yawRad += yawErr * std::min(1.0f, dt * 4.5f);
            float throttle = (v.speedKmh < v.aiTargetSpeedKmh) ? 0.55f : 0.0f;
            stepVehicleTransmission(v, throttle, dt);
            // Keep AI cars on paved avenues and wrap cleanly at city bounds
            if (v.position.z > 205.0f) v.position.z = -205.0f;
            if (v.position.z < -205.0f) v.position.z = 205.0f;
        }

        float speedMps = v.speedKmh * kKmhToMps;
        if (std::fabs(speedMps) > 0.05f) {
            v.yawRad += v.steerAngleRad * (speedMps / 4.2f) * dt;
        }
        const float direction = v.isReversing ? -1.0f : 1.0f;
        v.velocity = {std::sin(v.yawRad) * speedMps * direction, 0.0f,
                      std::cos(v.yawRad) * speedMps * direction};
        const Vec3 previousPosition = v.position;
        v.position = v.position + v.velocity * dt;
        v.position.y = worldGroundHeight(v.position);
        const VehicleSpec& spec = catalog_[static_cast<size_t>(v.specIndex)];
        const Vec3 dims = (v.isTrafficAI && !v.isPlayerControlled && v.hasTrafficIdentity) ? v.trafficDimensions : spec.dimensions;
        if (StaticMesh* hitBuilding = findOverlappingBuilding(staticMeshes_, v.position,
                dims.x * 0.5f, dims.z * 0.5f)) {
            const float impactSpeed = std::abs(v.speedKmh);
            float wx = hitBuilding->position.x - v.position.x, wz = hitBuilding->position.z - v.position.z; const float wl = std::hypot(wx, wz); if (wl > 1e-4f) { wx /= wl; wz /= wl; } else { wx = 0.0f; wz = v.isReversing ? -1.0f : 1.0f; } const float cy = std::cos(-v.yawRad), sy = std::sin(-v.yawRad); const Vec3 localDir{wx * cy + wz * sy, 0.0f, -wx * sy + wz * cy}; applyVehicleCrashDamage(i, localDir, clampf(impactSpeed * 0.25f, 2.5f, 22.0f));
            if (impactSpeed >= 24.0f) {
                damageBuildingAtImpact(*hitBuilding, v.position, impactSpeed);
                if (v.isPlayerControlled) {
                    reportCrime(CrimeType::PropertyDestruction, v.position, clampf(impactSpeed / 50.0f, 0.7f, 2.5f));
                }
            }
            if (hitBuilding->collapsing && impactSpeed >= 85.0f) {
                v.speedKmh *= 0.48f;
            } else {
                v.position = previousPosition;
                if (v.isTrafficAI) { v.yawRad += 0.45f; v.position.x -= std::sin(v.yawRad) * 0.35f; v.position.z -= std::cos(v.yawRad) * 0.35f; v.speedKmh = 12.0f; } else { v.speedKmh = -v.speedKmh * 0.22f; }
                v.velocity = {};
            }
        }
        v.wheelSpinRad += (speedMps / 0.34f) * dt;

        if (v.isPlayerControlled) {
            player_.position = v.position;
            player_.yawRad = v.yawRad;
            if (std::abs(v.speedKmh) > police_.config.speedingThresholdKmh) {
                reportCrime(CrimeType::Speeding, v.position, 1.0f);
            }
        }
    }

    // Bounding-box crash physics between vehicles (momentum transfer)
    for (size_t a = 0; a < vehicles_.size(); ++a) {
        for (size_t b = a + 1; b < vehicles_.size(); ++b) {
            Vec3 delta = vehicles_[b].position - vehicles_[a].position;
            float dist = length(delta);
            float minDist = 3.2f;
            if (dist > 1e-4f && dist < minDist) {
                Vec3 n = delta / dist;
                float push = (minDist - dist) * 0.5f;
                vehicles_[a].position = vehicles_[a].position - n * push;
                vehicles_[b].position = vehicles_[b].position + n * push;
                const float impactForce = std::abs(vehicles_[a].speedKmh - vehicles_[b].speedKmh);
                vehicles_[a].speedKmh *= 0.42f;
                vehicles_[b].speedKmh *= 0.42f;
                vehicles_[a].yawRad += (vehicles_[b].position.x >= vehicles_[a].position.x ? -0.14f : 0.14f) * clampf(impactForce / 60.0f, 0.15f, 1.0f);
                vehicles_[b].yawRad += (vehicles_[a].position.x >= vehicles_[b].position.x ? -0.14f : 0.14f) * clampf(impactForce / 60.0f, 0.15f, 1.0f);
                const float cosA = std::cos(-vehicles_[a].yawRad);
                const float sinA = std::sin(-vehicles_[a].yawRad);
                const Vec3 localA = {n.x * cosA - n.z * sinA, 0.0f, n.x * sinA + n.z * cosA};
                const float cosB = std::cos(-vehicles_[b].yawRad);
                const float sinB = std::sin(-vehicles_[b].yawRad);
                const Vec3 localB = {-n.x * cosB + n.z * sinB, 0.0f, -n.x * sinB - n.z * cosB};
                const float crashDmg = clampf(impactForce * 0.22f, 2.0f, 20.0f);
                applyVehicleCrashDamage(a, localA, crashDmg);
                applyVehicleCrashDamage(b, localB, crashDmg);
                if ((vehicles_[a].isPlayerControlled || vehicles_[b].isPlayerControlled) &&
                    impactForce >= 18.0f) {
                    const size_t otherIdx = vehicles_[a].isPlayerControlled ? b : a;
                    const bool hitPolice = catalog_[static_cast<size_t>(vehicles_[otherIdx].specIndex)].isPolice;
                    if (hitPolice) {
                        reportCrime(CrimeType::PoliceRamming, vehicles_[otherIdx].position,
                                    clampf(impactForce / 40.0f, 1.0f, 3.0f));
                    } else if (impactForce >= police_.config.recklessImpactKmh) {
                        reportCrime(CrimeType::RecklessCollision, vehicles_[otherIdx].position,
                                    clampf(impactForce / 50.0f, 0.8f, 2.5f));
                    }
                }
            }
        }
    }
}

void DriveVerseGame::generateVoronoiFracture(const Vec3& impactPos, DestructionMaterial material, int cellCount, float blastSpeed, bool heavyCollapse) {
    if (cellCount <= 0) return;
    std::vector<Vec3> seeds;
    seeds.reserve(static_cast<size_t>(cellCount));
    const float spreadXZ = heavyCollapse ? 6.5f : 2.6f;
    const float spreadY = heavyCollapse ? 9.5f : 3.8f;
    for (int i = 0; i < cellCount; ++i) {
        const float angle = nextRand01() * 6.283185f;
        const float r = spreadXZ * std::sqrt(nextRand01());
        const float yOff = (nextRand01() - 0.15f) * spreadY;
        seeds.push_back({impactPos.x + std::cos(angle) * r,
                         std::max(0.4f, impactPos.y + yOff),
                         impactPos.z + std::sin(angle) * r});
    }

    auto evictOldest = [&](bool dustOnly, size_t maxCount) {
        size_t count = 0;
        for (const DebrisChunk& c : debris_) {
            if (c.isDust == dustOnly) ++count;
        }
        while (count >= maxCount) {
            bool removed = false;
            for (size_t idx = 0; idx < debris_.size(); ++idx) {
                if (debris_[idx].isDust == dustOnly) {
                    debris_.erase(debris_.begin() + static_cast<std::ptrdiff_t>(idx));
                    --count;
                    removed = true;
                    break;
                }
            }
            if (!removed) break;
        }
    };

    const uint32_t maxSolid = std::max(1u, destructionConfig_.maxPhysicsDebris);
    const uint32_t maxDust = std::max(1u, destructionConfig_.maxDustParticles);
    const float lodDist = destructionConfig_.physicsLodDistance;

    for (int i = 0; i < cellCount; ++i) {
        evictOldest(false, maxSolid);
        const Vec3& site = seeds[static_cast<size_t>(i)];
        float nearestDist = heavyCollapse ? 2.4f : 1.35f;
        for (int j = 0; j < cellCount; ++j) {
            if (i == j) continue;
            const Vec3& other = seeds[static_cast<size_t>(j)];
            const float dx = site.x - other.x;
            const float dy = site.y - other.y;
            const float dz = site.z - other.z;
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (dist < nearestDist) nearestDist = dist;
        }
        const float cellSize = clampf(nearestDist * 0.65f, 0.35f, heavyCollapse ? 1.85f : 1.25f);

        DebrisChunk d{};
        d.position = site;
        Vec3 dir = {site.x - impactPos.x, 0.6f + nextRand01() * 0.9f, site.z - impactPos.z};
        const float dirLen = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
        if (dirLen > 0.001f) {
            dir = dir * (1.0f / dirLen);
        } else {
            const float a = nextRand01() * 6.283185f;
            dir = {std::cos(a), 0.7f, std::sin(a)};
        }
        const float spd = blastSpeed * (0.5f + nextRand01() * 0.85f);
        d.velocity = dir * spd;
        d.velocity.y += heavyCollapse ? 3.5f : 2.0f;
        d.yawRad = nextRand01() * 6.283185f;
        d.spinRate = (nextRand01() - 0.5f) * 10.0f;
        d.material = material;
        d.isDust = false;
        d.isGlass = false;
        d.lifetime = heavyCollapse ? (9.5f + nextRand01() * 3.5f) : (8.0f + nextRand01() * 3.0f);

        switch (material) {
            case DestructionMaterial::Concrete:
                d.scale = {cellSize, cellSize * 0.65f, cellSize * 0.85f};
                d.roughness = 0.92f;
                d.metallic = 0.05f;
                d.massKg = 32.0f;
                d.albedo = {0.42f + nextRand01() * 0.14f, 0.43f + nextRand01() * 0.14f, 0.46f + nextRand01() * 0.12f};
                break;
            case DestructionMaterial::Glass:
                d.scale = {cellSize * 0.9f, 0.09f, cellSize * 0.8f};
                d.isGlass = true;
                d.roughness = 0.08f;
                d.metallic = 0.78f;
                d.massKg = 4.5f;
                d.albedo = {0.62f, 0.88f, 0.98f};
                break;
            case DestructionMaterial::Wood:
                d.scale = {cellSize * 0.28f, cellSize * 0.24f, cellSize * 1.65f};
                d.roughness = 0.84f;
                d.metallic = 0.02f;
                d.massKg = 11.0f;
                d.albedo = {0.50f + nextRand01() * 0.12f, 0.34f + nextRand01() * 0.08f, 0.20f + nextRand01() * 0.06f};
                break;
            case DestructionMaterial::Stone:
                d.scale = {cellSize * 1.1f, cellSize * 0.85f, cellSize * 0.95f};
                d.roughness = 0.95f;
                d.metallic = 0.04f;
                d.massKg = 55.0f;
                d.albedo = {0.36f + nextRand01() * 0.10f, 0.35f + nextRand01() * 0.10f, 0.34f + nextRand01() * 0.10f};
                break;
        }

        const float px = d.position.x - player_.position.x;
        const float py = d.position.y - player_.position.y;
        const float pz = d.position.z - player_.position.z;
        const float distToPlayer = std::sqrt(px * px + py * py + pz * pz);
        if (distToPlayer <= lodDist) {
            d.joltPoolSlot = static_cast<int>(nextDebrisPoolCursor_++ % maxSolid);
        } else {
            d.joltPoolSlot = -1;
            d.sleeping = true;
        }
        debris_.push_back(d);
    }

    if (destructionConfig_.gpuDustEnabled && (material == DestructionMaterial::Concrete || material == DestructionMaterial::Stone)) {
        const int dustCount = 3 + static_cast<int>(nextRand01() * 4.0f);
        for (int k = 0; k < dustCount; ++k) {
            evictOldest(true, maxDust);
            DebrisChunk dust{};
            const float a = nextRand01() * 6.283185f;
            const float r = (heavyCollapse ? 5.0f : 2.0f) * nextRand01();
            dust.position = {impactPos.x + std::cos(a) * r,
                             std::max(0.5f, impactPos.y + nextRand01() * (heavyCollapse ? 5.0f : 2.5f)),
                             impactPos.z + std::sin(a) * r};
            dust.velocity = {std::cos(a) * (1.2f + nextRand01() * 2.2f),
                             2.2f + nextRand01() * 2.8f,
                             std::sin(a) * (1.2f + nextRand01() * 2.2f)};
            const float s = (heavyCollapse ? 2.8f : 1.6f) + nextRand01() * 2.0f;
            dust.scale = {s, s, s};
            dust.albedo = {0.72f, 0.68f, 0.62f};
            dust.roughness = 1.0f;
            dust.metallic = 0.0f;
            dust.isDust = true;
            dust.lifetime = 3.2f + nextRand01() * 1.8f;
            debris_.push_back(dust);
        }
    }
}

void DriveVerseGame::triggerImpactDamageOnMesh(size_t meshIndex, const Vec3& impactPos, float impactSpeedKmh) {
    if (meshIndex >= staticMeshes_.size()) return;
    damageBuildingAtImpact(staticMeshes_[meshIndex], impactPos, impactSpeedKmh);
}

void DriveVerseGame::damageBuildingAtImpact(StaticMesh& building, const Vec3& impactPos,
                                            float impactSpeedKmh) {
    if (building.originalHeight <= 0.01f) building.originalHeight = building.scale.y;
    const float dmg = clampf(impactSpeedKmh * 0.72f, 18.0f, 85.0f);

    const float relY = clampf(impactPos.y / std::max(1.0f, building.originalHeight), 0.0f, 1.0f);
    const int tier = (relY < 0.34f) ? 0 : ((relY < 0.67f) ? 1 : 2);
    building.structuralTiers[tier] = std::max(0.0f, building.structuralTiers[tier] - dmg);
    if (tier > 0) {
        building.structuralTiers[tier - 1] = std::max(0.0f, building.structuralTiers[tier - 1] - 0.35f * dmg);
    }
    if (tier < 2) {
        building.structuralTiers[tier + 1] = std::max(0.0f, building.structuralTiers[tier + 1] - 0.35f * dmg);
    }

    const float minTier = std::min(building.structuralTiers[0], std::min(building.structuralTiers[1], building.structuralTiers[2]));
    building.integrity = (building.structuralTiers[0] + building.structuralTiers[1] + building.structuralTiers[2]) / 3.0f;
    building.crackLevel = clampf(1.0f - minTier / 100.0f, 0.0f, 1.0f);
    building.albedo = building.albedo * 0.90f;

    if (building.glassState == GlassState::Intact && building.integrity < 85.0f) {
        building.glassState = GlassState::Cracked;
    } else if (building.glassState != GlassState::Shattered && building.integrity < 55.0f) {
        building.glassState = GlassState::Shattered;
        generateVoronoiFracture(impactPos, DestructionMaterial::Glass,
                                std::max(4u, destructionConfig_.voronoiCellsPerImpact / 2),
                                clampf(impactSpeedKmh * 0.14f, 5.0f, 15.0f), false);
    }

    generateVoronoiFracture(impactPos, building.destructionMaterial,
                            destructionConfig_.voronoiCellsPerImpact,
                            clampf(impactSpeedKmh * 0.16f, 6.0f, 18.0f), false);

    if (!building.collapsing && (building.structuralTiers[0] <= 25.0f || building.integrity <= 30.0f || impactSpeedKmh >= 115.0f)) {
        const float bx = building.position.x;
        const float bz = building.position.z;
        for (StaticMesh& m : staticMeshes_) {
            if ((m.kind == MeshKind::Building || m.kind == MeshKind::Landmark) &&
                std::fabs(m.position.x - bx) < 3.0f &&
                std::fabs(m.position.z - bz) < 3.0f) {
                if (m.originalHeight <= 0.01f) m.originalHeight = m.scale.y;
                m.collapsing = true;
                m.integrity = 0.0f;
                m.structuralTiers[0] = 0.0f;
                m.structuralTiers[1] = 0.0f;
                m.structuralTiers[2] = 0.0f;
                m.crackLevel = 1.0f;
                m.glassState = GlassState::Shattered;
                generateVoronoiFracture(m.position, m.destructionMaterial,
                                        destructionConfig_.voronoiCellsPerImpact,
                                        clampf(impactSpeedKmh * 0.18f, 8.0f, 20.0f), true);
            }
        }
    }
}

void DriveVerseGame::stepDestructionAndDebris(float dt) {
    for (StaticMesh& m : staticMeshes_) {
        if (!m.collapsing) continue;
        if (m.originalHeight <= 0.01f) m.originalHeight = m.scale.y;
        m.collapseProgress = std::min(1.0f, m.collapseProgress + dt * 0.48f);
        const float targetH = std::max(1.4f, m.originalHeight * (1.0f - m.collapseProgress * 0.92f));
        m.scale.y = targetH;
        m.position.y = targetH * 0.5f;
        m.yawRad += dt * 0.18f * (1.0f - m.collapseProgress);
        if (m.collapseProgress > 0.15f && m.collapseProgress < 0.85f && nextRand01() < dt * 6.0f) {
            const float a = nextRand01() * 6.283185f;
            const Vec3 spawnPos = {m.position.x + std::cos(a) * m.scale.x * 0.45f,
                                   targetH * 0.85f,
                                   m.position.z + std::sin(a) * m.scale.z * 0.45f};
            generateVoronoiFracture(spawnPos, m.destructionMaterial,
                                    std::max(3u, destructionConfig_.voronoiCellsPerImpact / 3),
                                    6.5f, false);
        }
    }

    const float lodDist = destructionConfig_.physicsLodDistance;
    const float sleepThresh = destructionConfig_.sleepSpeedThreshold;
    for (size_t i = 0; i < debris_.size(); ) {
        DebrisChunk& d = debris_[i];
        d.age += dt;
        if (d.age >= d.lifetime) {
            debris_[i] = debris_.back();
            debris_.pop_back();
            continue;
        }
        if (d.isDust) {
            d.position = d.position + d.velocity * dt;
            d.velocity = d.velocity * (1.0f - clampf(dt * 0.85f, 0.0f, 0.5f));
            d.scale = d.scale * (1.0f + dt * 0.45f);
            ++i;
            continue;
        }

        const float px = d.position.x - player_.position.x;
        const float py = d.position.y - player_.position.y;
        const float pz = d.position.z - player_.position.z;
        const float distToPlayer = std::sqrt(px * px + py * py + pz * pz);
        if (distToPlayer > lodDist) {
            d.sleeping = true;
            ++i;
            continue;
        }

        if (!d.sleeping) {
            if (d.joltPoolSlot < 0) {
                d.velocity.y -= 18.0f * dt;
                d.position = d.position + d.velocity * dt;
                d.yawRad += d.spinRate * dt;
                const float groundY = d.scale.y * 0.5f;
                if (d.position.y < groundY) {
                    d.position.y = groundY;
                    d.velocity.y = -d.velocity.y * 0.32f;
                    d.velocity.x *= 0.68f;
                    d.velocity.z *= 0.68f;
                    d.spinRate *= 0.65f;
                }
            }
            const float speed = std::sqrt(d.velocity.x * d.velocity.x + d.velocity.y * d.velocity.y + d.velocity.z * d.velocity.z);
            const float groundY = d.scale.y * 0.5f;
            if (d.position.y <= groundY + 0.15f && speed < sleepThresh) {
                d.sleepTimer += dt;
                if (d.sleepTimer >= 0.6f) {
                    d.sleeping = true;
                    d.velocity = {0.0f, 0.0f, 0.0f};
                    d.spinRate = 0.0f;
                }
            } else {
                d.sleepTimer = 0.0f;
            }
        }
        ++i;
    }
}

void DriveVerseGame::stepNPCs(float dt) {
    for (auto& n : npcs_) {
        if (n.knockdownTimer > 0.0f) {
            n.knockdownTimer = std::max(0.0f, n.knockdownTimer - dt);
            if (n.knockdownTimer <= 0.0f && n.health <= 0.0f) {
                n.health = 100.0f;
            }
            continue;
        }
        n.walkPhase += dt * n.walkSpeed;
        float t = 0.5f + 0.5f * std::sin(n.walkPhase * 0.15f);
        Vec3 nextPos = lerp3(n.patrolMin, n.patrolMax, t);
        if (!overlapsBuilding(staticMeshes_, nextPos, 0.35f, 0.35f)) {
            n.position = nextPos;
        }
        n.yawRad = (std::cos(n.walkPhase * 0.15f) >= 0.0f) ? 0.0f : kPi;

        for (size_t vi = 0; vi < vehicles_.size(); ++vi) {
            const auto& v = vehicles_[vi];
            if (v.isWrecked || std::abs(v.speedKmh) < 8.0f) continue;
            const float dx = n.position.x - v.position.x;
            const float dz = n.position.z - v.position.z;
            if (dx * dx + dz * dz < 2.2f * 2.2f) {
                n.health = std::max(0.0f, n.health - clampf(std::abs(v.speedKmh) * 0.8f, 15.0f, 100.0f));
                n.knockdownTimer = (n.health <= 0.0f) ? 12.0f : 4.5f;
                if (v.isPlayerControlled) {
                    reportCrime(CrimeType::AssaultNPC, n.position, clampf(std::abs(v.speedKmh) / 30.0f, 1.0f, 3.0f));
                }
                break;
            }
        }
    }
}

void DriveVerseGame::stepFootball(float dt) {
    const Vec3 st{340.0f, 0.0f, -220.0f};
    football_.matchClockSec += dt;
    football_.ballPos = football_.ballPos + football_.ballVel * dt;
    football_.ballVel = football_.ballVel * (1.0f - 0.35f * dt);

    // Bounce off pitch boundaries & detect goals
    if (football_.ballPos.z < st.z - 31.0f || football_.ballPos.z > st.z + 31.0f) {
        football_.ballVel.z = -football_.ballVel.z;
    }
    if (football_.ballPos.x < st.x - 49.0f) {
        if (std::fabs(football_.ballPos.z - st.z) < 3.8f) {
            football_.scoreRed++;
            football_.ballPos = st + Vec3{0.0f, 0.35f, 0.0f};
            football_.ballVel = {5.0f, 0.0f, 2.0f};
        } else {
            football_.ballVel.x = std::fabs(football_.ballVel.x);
        }
    } else if (football_.ballPos.x > st.x + 49.0f) {
        if (std::fabs(football_.ballPos.z - st.z) < 3.8f) {
            football_.scoreBlue++;
            football_.ballPos = st + Vec3{0.0f, 0.35f, 0.0f};
            football_.ballVel = {-5.0f, 0.0f, -2.0f};
        } else {
            football_.ballVel.x = -std::fabs(football_.ballVel.x);
        }
    }

    // Move players toward ball / home zones and kick when close
    for (auto& actor : football_.actors) {
        Vec3 target = (actor.team == 2)
            ? Vec3{football_.ballPos.x, 0.0f, football_.ballPos.z - 12.0f}
            : lerp3(actor.homePosition, football_.ballPos, 0.45f);
        Vec3 diff = target - actor.position;
        float d = length(diff);
        if (d > 0.5f) {
            actor.position = actor.position + (diff / d) * 4.2f * dt;
            actor.yawRad = std::atan2(diff.x, diff.z);
        }
        if (actor.team != 2 && length(football_.ballPos - actor.position) < 1.6f) {
            float dirX = (actor.team == 0) ? 1.0f : -1.0f;
            football_.ballVel = {dirX * 14.0f, 0.0f, (nextRand01() - 0.5f) * 8.0f};
        }
    }
}

void DriveVerseGame::stepTrain(float dt) {
    train_.position.x += train_.speedMps * dt;
    if (train_.position.x > 620.0f) {
        train_.position.x = -620.0f;
    }
}

void DriveVerseGame::applyPlayerDamage(float amount) {
if (amount <= 0.0f || player_.isDead) return;
player_.health = std::max(0.0f, player_.health - amount);
if (player_.health <= 0.0f) {
player_.isDead = true;
player_.respawnTimer = 3.0f;
player_.fallTimer = 3.0f;
}
}

void DriveVerseGame::applyVehicleCrashDamage(size_t vehicleIndex, const Vec3& localImpactDir, float impulse) {
    if (vehicleIndex >= vehicles_.size() || impulse <= 1.2f) {
        return;
    }
    VehicleInstance& v = vehicles_[vehicleIndex];
    const float dirLen = std::hypot(localImpactDir.x, localImpactDir.z); const float dirX = (dirLen > 1e-4f) ? (localImpactDir.x / dirLen) : 0.0f; const float dirZ = (dirLen > 1e-4f) ? (localImpactDir.z / dirLen) : 1.0f; const float normForce = clampf((impulse - 1.2f) / 14.0f, 0.0f, 1.0f); const float dmg = clampf(impulse * (0.95f + 0.06f * impulse), 1.5f, 42.0f); const float wFront = std::max(0.0f, dirZ) * std::max(0.0f, dirZ); const float wRear = std::max(0.0f, -dirZ) * std::max(0.0f, -dirZ); const float wRight = std::max(0.0f, dirX) * std::max(0.0f, dirX); const float wLeft = std::max(0.0f, -dirX) * std::max(0.0f, -dirX); const float panelScale = 0.014f + 0.008f * normForce; const float structuralFactor = (wFront > 0.35f ? 0.85f : 0.45f) + (impulse > 6.5f ? 0.35f : 0.0f);
    v.health = std::max(0.0f, v.health - dmg * structuralFactor); v.chassisDamage = clampf(v.chassisDamage + (impulse > 6.0f ? dmg * 0.01f : 0.0f), 0.0f, 1.0f);
    v.lastCrashImpulse = impulse;

    if (wFront > 0.12f) { v.dentFront = clampf(v.dentFront + dmg * panelScale * wFront, 0.0f, 1.0f); }
if (wRear > 0.12f) { v.dentRear = clampf(v.dentRear + dmg * panelScale * wRear, 0.0f, 1.0f); }
if (wLeft > 0.12f) { v.dentLeft = clampf(v.dentLeft + dmg * panelScale * wLeft, 0.0f, 1.0f); }
if (wRight > 0.12f) { v.dentRight = clampf(v.dentRight + dmg * panelScale * wRight, 0.0f, 1.0f); }
if (wFront > 0.12f && wLeft > 0.12f) { v.wheelDamage[0] = clampf(v.wheelDamage[0] + dmg * 0.015f, 0.0f, 1.0f); }
if (wFront > 0.12f && wRight > 0.12f) { v.wheelDamage[1] = clampf(v.wheelDamage[1] + dmg * 0.015f, 0.0f, 1.0f); }
if (wRear > 0.12f && wLeft > 0.12f) { v.wheelDamage[2] = clampf(v.wheelDamage[2] + dmg * 0.015f, 0.0f, 1.0f); }
if (wRear > 0.12f && wRight > 0.12f) { v.wheelDamage[3] = clampf(v.wheelDamage[3] + dmg * 0.015f, 0.0f, 1.0f); }
    /* if (localImpactDir.z >= 0.25f) {
        v.dentFront = clampf(v.dentFront + dmg * 0.018f, 0.0f, 1.0f);
        dented = true;
    } else if (localImpactDir.z <= -0.25f) {
        v.dentRear = clampf(v.dentRear + dmg * 0.018f, 0.0f, 1.0f);
        dented = true;
    }
    if (localImpactDir.x >= 0.25f) {
        v.dentRight = clampf(v.dentRight + dmg * 0.018f, 0.0f, 1.0f);
        dented = true;
    } else if (localImpactDir.x <= -0.25f) {
        v.dentLeft = clampf(v.dentLeft + dmg * 0.018f, 0.0f, 1.0f);
        dented = true;
    }
    if (!dented) {
        v.dentFront = clampf(v.dentFront + dmg * 0.012f, 0.0f, 1.0f);
    } */

    if ((wFront > 0.35f && impulse > 3.8f) || impulse > 9.0f) {
        v.windshieldCrack = clampf(v.windshieldCrack + dmg * 0.016f, 0.0f, 1.0f);
        for (int g = 0; g < 2 && debris_.size() < 260; ++g) {
            DebrisChunk d{};
            d.position = v.position + Vec3{0.0f, 1.2f, 0.0f};
            d.velocity = Vec3{(g == 0 ? -1.8f : 1.8f), 2.4f + g * 0.6f, (localImpactDir.z >= 0.0f ? 2.2f : -2.2f)};
            d.scale = {0.22f, 0.14f, 0.04f};
            d.albedo = {0.72f, 0.86f, 0.96f};
            d.yawRad = v.yawRad + g * 0.8f;
            d.spinRate = 6.0f;
            d.lifetime = 6.0f;
            d.isGlass = true;
            debris_.push_back(d);
        }
    }

    if (v.health <= 0.0f) {
        v.isWrecked = true;
        v.hazardLightsOn = true;
        v.speedKmh = 0.0f;
        v.engineRpm = 0.0f;
    }

    if (v.isPlayerControlled && impulse > 5.0f) {
        applyPlayerDamage(clampf((impulse - 4.0f) * 2.8f, 3.0f, 32.0f));
    }
}

void DriveVerseGame::initializePolicePool() {
    police_.vehicleUnits.clear();
    police_.officers.clear();
    police_.radioLog.clear();
    police_.patrolVehicleIndex = -1;

    int uid = 0;
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        const VehicleInstance& v = vehicles_[i];
        if (v.specIndex >= 0 && static_cast<size_t>(v.specIndex) < catalog_.size() && catalog_[static_cast<size_t>(v.specIndex)].isPolice) {
            PoliceVehicleUnit unit{};
            unit.unitId = uid;
            unit.vehicleIndex = static_cast<int>(i);
            unit.state = PoliceAIState::Patrol;
            unit.homePos = v.position;
            unit.targetPos = v.position;
            unit.nextWaypoint = v.position;
            unit.lastKnownPlayerPos = v.position;
            unit.lastCheckPos = v.position;
            unit.flankSign = (uid % 2 == 0) ? 1.0f : -1.0f;
            unit.followDistance = 10.5f + static_cast<float>(uid) * 3.5f;
            unit.active = true;
            police_.vehicleUnits.push_back(unit);
            if (police_.patrolVehicleIndex < 0) {
                police_.patrolVehicleIndex = static_cast<int>(i);
            }
            ++uid;
        }
    }

    static const std::array<Vec3, 6> kOfficerSpawns{{
        {-80.0f, 0.0f, -40.0f},
        {80.0f, 0.0f, -40.0f},
        {0.0f, 0.0f, 80.0f},
        {-80.0f, 0.0f, 80.0f},
        {80.0f, 0.0f, 80.0f},
        {0.0f, 0.0f, -80.0f}
    }};

    for (size_t i = 0; i < kOfficerSpawns.size(); ++i) {
        Vec3 pos = kOfficerSpawns[i];
        pos.x += 9.5f;
        if (overlapsBuilding(staticMeshes_, pos, 0.45f, 0.45f)) {
            pos.x = kOfficerSpawns[i].x - 9.5f;
        }
        PoliceOfficer o{};
        o.unitId = static_cast<int>(i);
        o.state = PoliceAIState::Patrol;
        o.animState = OfficerAnimState::Walk;
        o.position = pos;
        o.homePos = pos;
        o.targetPos = pos + Vec3{0.0f, 0.0f, 18.0f};
        if (!police_.vehicleUnits.empty()) {
            o.assignedVehicleIndex = police_.vehicleUnits[i % police_.vehicleUnits.size()].vehicleIndex;
        }
        o.active = true;
        police_.officers.push_back(o);
    }
}

void DriveVerseGame::broadcastPoliceRadio(int channel, const std::string& code, const std::string& text, int unitId) {
    const int ch = ((channel % 8) + 8) % 8;
    const float lastTime = police_.lastRadioTimeByChannel[static_cast<size_t>(ch)];
    if ((police_.simulationClockSec - lastTime) < police_.config.radioCooldownSec) return;
    police_.lastRadioTimeByChannel[static_cast<size_t>(ch)] = police_.simulationClockSec;

    PoliceRadioMessage msg{code, text, police_.simulationClockSec, police_.wantedStars, unitId};
    if (police_.radioLog.size() >= 32) {
        police_.radioLog.erase(police_.radioLog.begin());
    }
    police_.radioLog.push_back(std::move(msg));
}

bool DriveVerseGame::hasPoliceLineOfSight(const Vec3& from, const Vec3& to) const {
    const bool isNight = (timeOfDayHours_ < 6.0f || timeOfDayHours_ >= 19.0f);
    const float maxRange = police_.config.sightRange * (isNight ? police_.config.nightSightMultiplier : 1.0f);
    const Vec3 delta = to - from;
    const float dist = length(delta);
    if (dist > maxRange) return false;
    for (int s = 1; s <= 9; ++s) {
        const float t = static_cast<float>(s) * 0.1f;
        const Vec3 pt = from + delta * t;
        if (overlapsBuilding(staticMeshes_, pt, 0.35f, 0.35f)) {
            return false;
        }
    }
    return true;
}

Vec3 DriveVerseGame::computeNextRoadWaypoint(const Vec3& from, const Vec3& goal) const {
    if (length(goal - from) < 28.0f && hasPoliceLineOfSight(from, goal)) {
        return goal;
    }
    auto snapGrid = [](float coord) -> float {
        return clampf(std::round(coord / 80.0f) * 80.0f, -160.0f, 160.0f);
    };
    const float fx = snapGrid(from.x);
    const float fz = snapGrid(from.z);
    const float gx = snapGrid(goal.x);
    const float gz = snapGrid(goal.z);

    if (std::abs(fx - gx) < 1.0f && std::abs(fz - gz) < 1.0f) {
        return goal;
    }

    const float dx = gx - fx;
    const float dz = gz - fz;
    const Vec3 stepX{clampf(fx + (dx > 0.0f ? 80.0f : -80.0f), -160.0f, 160.0f), 0.0f, fz};
    const Vec3 stepZ{fx, 0.0f, clampf(fz + (dz > 0.0f ? 80.0f : -80.0f), -160.0f, 160.0f)};

    const bool canX = std::abs(dx) >= 1.0f && !overlapsBuilding(staticMeshes_, stepX, 1.5f, 1.5f);
    const bool canZ = std::abs(dz) >= 1.0f && !overlapsBuilding(staticMeshes_, stepZ, 1.5f, 1.5f);

    if (canX && canZ) {
        return (std::abs(dx) >= std::abs(dz)) ? stepX : stepZ;
    }
    if (canX) return stepX;
    if (canZ) return stepZ;
    return {gx, 0.0f, gz};
}

void DriveVerseGame::reportCrime(CrimeType crime, const Vec3& location, float severityScale) {
    const size_t idx = static_cast<size_t>(crime);
    if (idx >= police_.lastCrimeTimeByType.size()) return;
    if ((police_.simulationClockSec - police_.lastCrimeTimeByType[idx]) < police_.config.crimeEventCooldownSec) {
        return;
    }
    police_.lastCrimeTimeByType[idx] = police_.simulationClockSec;

    float baseHeat = 18.0f;
    const char* radioCode = "10-31";
    const char* radioText = "Crime in progress";
    switch (crime) {
        case CrimeType::Speeding: baseHeat = 18.0f; radioCode = "10-31"; radioText = "High-speed suspect spotted"; break;
        case CrimeType::RecklessCollision: baseHeat = 24.0f; radioCode = "10-32"; radioText = "Reckless collision reported"; break;
        case CrimeType::PropertyDestruction: baseHeat = 32.0f; radioCode = "10-32"; radioText = "Property destruction reported"; break;
        case CrimeType::AssaultNPC: baseHeat = 45.0f; radioCode = "10-71"; radioText = "Pedestrian hit and run"; break;
        case CrimeType::PoliceRamming: baseHeat = 55.0f; radioCode = "10-99"; radioText = "Officer unit rammed - backup requested"; break;
        case CrimeType::EvadingArrest: baseHeat = 30.0f; radioCode = "10-31"; radioText = "Suspect evading arrest"; break;
    }

    const int prevStars = police_.wantedStars;
    const float heat = baseHeat * clampf(severityScale, 0.5f, 2.5f);
    police_.crimeHeat = clampf(police_.crimeHeat + heat, 0.0f, 260.0f);

    if (police_.crimeHeat >= 200.0f) police_.wantedStars = 5;
    else if (police_.crimeHeat >= 140.0f) police_.wantedStars = 4;
    else if (police_.crimeHeat >= 90.0f) police_.wantedStars = 3;
    else if (police_.crimeHeat >= 45.0f) police_.wantedStars = 2;
    else if (police_.crimeHeat >= 15.0f) police_.wantedStars = 1;
    else police_.wantedStars = 0;

    police_.lastKnownPlayerPos = location;
    police_.timeSinceLastSeenSec = 0.0f;
    police_.wantedDecayAccumSec = 0.0f;

    if (police_.wantedStars > prevStars) {
        broadcastPoliceRadio(1, radioCode, radioText, -1);
        for (auto& u : police_.vehicleUnits) {
            if (!u.active) continue;
            if (police_.wantedStars > u.unitId) {
                u.state = PoliceAIState::Pursuit;
                u.lastKnownPlayerPos = location;
                u.stateTimerSec = 0.0f;
            } else if (u.state == PoliceAIState::Patrol) {
                u.state = PoliceAIState::Investigate;
                u.lastKnownPlayerPos = location;
                u.stateTimerSec = 0.0f;
            }
        }
        for (auto& o : police_.officers) {
            if (!o.active || o.inVehicle) continue;
            o.state = (length(location - o.position) < 95.0f) ? PoliceAIState::Pursuit : PoliceAIState::Investigate;
            o.targetPos = location;
            o.stateTimerSec = 0.0f;
        }
    }
}

void DriveVerseGame::repositionInactivePoliceUnit(PoliceVehicleUnit& unit) {
    if (unit.state != PoliceAIState::Patrol && unit.state != PoliceAIState::ReturnToPatrol) return;
    if (unit.vehicleIndex < 0 || static_cast<size_t>(unit.vehicleIndex) >= vehicles_.size()) return;
    VehicleInstance& v = vehicles_[static_cast<size_t>(unit.vehicleIndex)];
    if (v.isPlayerControlled || v.isWrecked) return;
    if (length(player_.position - v.position) <= police_.config.maxSpawnDist) return;

    const Vec3 fwd{std::sin(player_.yawRad), 0.0f, std::cos(player_.yawRad)};
    static const float kGrid[5] = {-160.0f, -80.0f, 0.0f, 80.0f, 160.0f};
    for (float gx : kGrid) {
        for (float gz : kGrid) {
            Vec3 cand{gx, 0.0f, gz};
            Vec3 toCand = cand - player_.position;
            float dist = length(toCand);
            if (dist < police_.config.minSpawnDist || dist > police_.config.maxSpawnDist) continue;
            float dotFwd = (toCand.x * fwd.x + toCand.z * fwd.z) / std::max(dist, 0.001f);
            if (dotFwd > 0.1f) continue;
            if (overlapsBuilding(staticMeshes_, cand, 2.2f, 2.2f)) continue;
            bool clearVeh = true;
            for (size_t j = 0; j < vehicles_.size(); ++j) {
                if (static_cast<int>(j) == unit.vehicleIndex) continue;
                if (length(vehicles_[j].position - cand) < 9.0f) {
                    clearVeh = false;
                    break;
                }
            }
            if (!clearVeh) continue;
            v.position = cand;
            v.speedKmh = 0.0f;
            v.velocity = {0.0f, 0.0f, 0.0f};
            unit.targetPos = cand;
            unit.nextWaypoint = cand;
            unit.lastCheckPos = cand;
            return;
        }
    }
}

void DriveVerseGame::stepPoliceVehicle(PoliceVehicleUnit& unit, float dt, bool isNight) {
    if (!unit.active || unit.vehicleIndex < 0 || static_cast<size_t>(unit.vehicleIndex) >= vehicles_.size()) return;
    VehicleInstance& v = vehicles_[static_cast<size_t>(unit.vehicleIndex)];
    if (v.isPlayerControlled || v.isWrecked) return;

    unit.stateTimerSec += dt;
    const float distToPlayer = length(player_.position - v.position);
    const float aiInterval = (distToPlayer < 60.0f) ? (1.0f / 60.0f) : ((distToPlayer <= 140.0f) ? (1.0f / 20.0f) : (1.0f / 5.0f));
    unit.aiUpdateAccum += dt;
    const bool updateDecision = (unit.aiUpdateAccum >= aiInterval);
    if (updateDecision) {
        unit.aiUpdateAccum = 0.0f;
    }

    if (updateDecision && (unit.state == PoliceAIState::Patrol || unit.state == PoliceAIState::ReturnToPatrol)) {
        repositionInactivePoliceUnit(unit);
    }

    Vec3 goal = unit.homePos;
    float targetSpeedKmh = 46.0f;
    bool siren = false;

    const bool assignedToChase = (police_.wantedStars > unit.unitId);
    if (unit.state == PoliceAIState::Pursuit && assignedToChase) {
        const Vec3 right{std::cos(player_.yawRad), 0.0f, -std::sin(player_.yawRad)};
        const Vec3 offset = right * (unit.flankSign * 4.0f) - Vec3{std::sin(player_.yawRad), 0.0f, std::cos(player_.yawRad)} * unit.followDistance;
        goal = police_.lastKnownPlayerPos + offset;
        targetSpeedKmh = 140.0f + static_cast<float>(police_.wantedStars) * 14.0f;
        siren = true;
        v.headlightsOn = true;
    } else if (unit.state == PoliceAIState::Investigate) {
        goal = unit.lastKnownPlayerPos;
        targetSpeedKmh = 72.0f;
        siren = (police_.wantedStars >= 1);
    } else if (unit.state == PoliceAIState::Search) {
        const float sweepAngle = unit.stateTimerSec * 0.45f + unit.unitId * 2.1f;
        goal = police_.lastKnownPlayerPos + Vec3{std::cos(sweepAngle) * 32.0f, 0.0f, std::sin(sweepAngle) * 32.0f};
        targetSpeedKmh = 65.0f;
        siren = true;
        if (police_.timeSinceLastSeenSec > police_.config.wantedDecayDelaySec) {
            unit.state = PoliceAIState::ReturnToPatrol;
            unit.stateTimerSec = 0.0f;
        }
    } else {
        siren = false;
        v.headlightsOn = isNight;
        targetSpeedKmh = 42.0f + static_cast<float>(unit.unitId % 3) * 5.0f;
        if (length(unit.targetPos - v.position) < 12.0f || unit.stateTimerSec > 18.0f) {
            static const float kGrid[5] = {-160.0f, -80.0f, 0.0f, 80.0f, 160.0f};
            const int idx = static_cast<int>(police_.simulationClockSec * 0.3f + unit.unitId * 7.0f) % 25;
            unit.targetPos = {kGrid[idx % 5], 0.0f, kGrid[(idx / 5) % 5]};
            unit.stateTimerSec = 0.0f;
        }
        goal = unit.targetPos;
    }

    v.sirenActive = siren;
    if (siren) {
        v.sirenPhase += dt * 7.5f;
    }

    if (updateDecision) {
        unit.nextWaypoint = computeNextRoadWaypoint(v.position, goal);
    }

    if (std::abs(v.speedKmh) < 4.5f && targetSpeedKmh > 10.0f) {
        unit.stuckTimerSec += dt;
        if (unit.stuckTimerSec > 1.2f && unit.recoveryTimerSec <= 0.0f) {
            unit.recoveryTimerSec = 1.1f;
            unit.stuckTimerSec = 0.0f;
            unit.flankSign = -unit.flankSign;
        }
    } else {
        unit.stuckTimerSec = std::max(0.0f, unit.stuckTimerSec - dt * 2.0f);
    }

    float throttle = 0.0f;
    if (unit.recoveryTimerSec > 0.0f) {
        unit.recoveryTimerSec -= dt;
        v.steerAngleRad = unit.flankSign * 0.45f;
        throttle = -0.65f;
    } else {
        const Vec3 toWp = unit.nextWaypoint - v.position;
        float desiredYaw = std::atan2(toWp.x, toWp.z);

        // Multi-whisker obstacle avoidance (left/center/right 8m & 14m probes)
        const float fwdX = std::sin(v.yawRad);
        const float fwdZ = std::cos(v.yawRad);
        const float rgtX = std::cos(v.yawRad);
        const float rgtZ = -std::sin(v.yawRad);
        auto blocked = [&](const Vec3& p) -> bool {
            if (overlapsBuilding(staticMeshes_, p, 1.4f, 1.4f)) return true;
            for (size_t j = 0; j < vehicles_.size(); ++j) {
                if (static_cast<int>(j) == unit.vehicleIndex) continue;
                if (length(vehicles_[j].position - p) < 3.6f) return true;
            }
            return false;
        };
        float avoidBias = 0.0f;
        for (float d : {8.0f, 14.0f}) {
            const Vec3 pCenter = v.position + Vec3{fwdX * d, 0.0f, fwdZ * d};
            const Vec3 pLeft = v.position + Vec3{(fwdX - rgtX * 0.45f) * d, 0.0f, (fwdZ - rgtZ * 0.45f) * d};
            const Vec3 pRight = v.position + Vec3{(fwdX + rgtX * 0.45f) * d, 0.0f, (fwdZ + rgtZ * 0.45f) * d};
            if (blocked(pCenter)) {
                avoidBias += blocked(pLeft) ? 0.55f : -0.55f;
            } else {
                if (blocked(pLeft)) avoidBias += 0.30f;
                if (blocked(pRight)) avoidBias -= 0.30f;
            }
        }

        float angleDiff = desiredYaw - v.yawRad;
        while (angleDiff > 3.14159265f) angleDiff -= 6.2831853f;
        while (angleDiff < -3.14159265f) angleDiff += 6.2831853f;
        const float targetSteer = clampf(angleDiff * 0.85f + avoidBias, -0.55f, 0.55f);
        v.steerAngleRad += (targetSteer - v.steerAngleRad) * clampf(dt * 8.0f, 0.0f, 1.0f);

        const float speedErr = targetSpeedKmh - v.speedKmh;
        throttle = (speedErr > 4.0f) ? clampf(speedErr / 40.0f, 0.25f, 1.0f) : ((speedErr < -8.0f) ? -0.45f : 0.05f);
    }

    v.aiTargetSpeedKmh = targetSpeedKmh;
    stepVehicleTransmission(v, throttle, dt);
    const float speedMps = v.speedKmh / 3.6f;
    if (std::abs(speedMps) > 0.05f) {
        const float turnRate = (speedMps / 2.75f) * std::tan(v.steerAngleRad);
        v.yawRad += turnRate * dt;
        const Vec3 fwd{std::sin(v.yawRad), 0.0f, std::cos(v.yawRad)};
        const Vec3 nextPos = v.position + fwd * (speedMps * dt);
        if (!overlapsBuilding(staticMeshes_, nextPos, 1.25f, 1.25f)) {
            v.position = nextPos;
            v.velocity = fwd * speedMps;
        } else {
            v.speedKmh *= -0.15f;
        }
    }
}

void DriveVerseGame::stepPoliceOfficer(PoliceOfficer& officer, float dt, bool isNight) {
    if (!officer.active || officer.inVehicle) return;
    officer.flashlightOn = isNight && !officer.inVehicle;

    if (officer.knockdownTimer > 0.0f) {
        officer.knockdownTimer = std::max(0.0f, officer.knockdownTimer - dt);
        officer.position = officer.position + officer.velocity * dt;
        officer.velocity = officer.velocity * std::max(0.0f, 1.0f - dt * 4.5f);
        officer.animState = OfficerAnimState::Idle;
        return;
    }

    for (const auto& veh : vehicles_) {
        if (std::abs(veh.speedKmh) > 8.0f && length(veh.position - officer.position) < 2.2f) {
            const Vec3 away = officer.position - veh.position;
            const float d = std::max(length(away), 0.001f);
            officer.velocity = away * (std::abs(veh.speedKmh) * 0.14f / d);
            officer.knockdownTimer = 2.2f;
            officer.health = std::max(0.0f, officer.health - std::abs(veh.speedKmh) * 0.4f);
            return;
        }
    }

    officer.stateTimerSec += dt;
    const float distToPlayer = length(player_.position - officer.position);
    const float aiInterval = (distToPlayer < 50.0f) ? (1.0f / 60.0f) : (1.0f / 15.0f);
    officer.aiUpdateAccum += dt;
    if (officer.aiUpdateAccum >= aiInterval) {
        officer.aiUpdateAccum = 0.0f;
        officer.hasLineOfSight = hasPoliceLineOfSight(officer.position + Vec3{0.0f, 1.5f, 0.0f}, player_.position + Vec3{0.0f, 1.2f, 0.0f});
    }

    const Vec3 prevPos = officer.position;
    float moveSpeed = 0.0f;
    Vec3 goal = officer.targetPos;

    if (officer.state == PoliceAIState::Pursuit || officer.state == PoliceAIState::Arrest) {
        goal = (officer.hasLineOfSight) ? player_.position : police_.lastKnownPlayerPos;
        const float distGoal = length(goal - officer.position);
        if (distGoal < 3.2f && player_.activeVehicleIndex < 0) {
            officer.animState = OfficerAnimState::Arrest;
            moveSpeed = 0.0f;
        } else {
            officer.animState = (officer.hasLineOfSight && static_cast<int>(officer.stateTimerSec) % 9 == 0) ? OfficerAnimState::Radio : OfficerAnimState::Run;
            moveSpeed = 4.4f;
        }
    } else if (officer.state == PoliceAIState::Search || officer.state == PoliceAIState::Investigate) {
        const float ang = officer.stateTimerSec * 0.5f + officer.unitId;
        goal = police_.lastKnownPlayerPos + Vec3{std::cos(ang) * 10.0f, 0.0f, std::sin(ang) * 10.0f};
        officer.animState = OfficerAnimState::Investigate;
        moveSpeed = 2.0f;
        if (police_.wantedStars == 0) {
            officer.state = PoliceAIState::ReturnToPatrol;
            officer.stateTimerSec = 0.0f;
        }
    } else {
        if (length(officer.targetPos - officer.position) < 2.0f || officer.stateTimerSec > 12.0f) {
            const float sign = (officer.targetPos.z > officer.homePos.z) ? -1.0f : 1.0f;
            officer.targetPos = officer.homePos + Vec3{0.0f, 0.0f, sign * 18.0f};
            officer.stateTimerSec = 0.0f;
        }
        goal = officer.targetPos;
        const float cycleMod = std::fmod(officer.stateTimerSec, 9.0f);
        if (cycleMod > 7.5f) {
            officer.animState = OfficerAnimState::Investigate;
            moveSpeed = 0.0f;
        } else {
            officer.animState = OfficerAnimState::Walk;
            moveSpeed = 1.65f;
        }
    }

    if (moveSpeed > 0.0f) {
        Vec3 toGoal = goal - officer.position;
        const float d = length(toGoal);
        if (d > 0.25f) {
            Vec3 dir{toGoal.x / d, 0.0f, toGoal.z / d};
            Vec3 cand = officer.position + dir * (moveSpeed * dt);
            if (overlapsBuilding(staticMeshes_, cand, 0.4f, 0.4f)) {
                const Vec3 leftDir{-dir.z, 0.0f, dir.x};
                const Vec3 rightDir{dir.z, 0.0f, -dir.x};
                if (!overlapsBuilding(staticMeshes_, officer.position + leftDir * (moveSpeed * dt), 0.4f, 0.4f)) {
                    dir = leftDir;
                } else {
                    dir = rightDir;
                }
                cand = officer.position + dir * (moveSpeed * dt);
            }
            if (!overlapsBuilding(staticMeshes_, cand, 0.4f, 0.4f)) {
                officer.position = cand;
            }
            officer.yawRad = std::atan2(dir.x, dir.z);
        }
    }

    const Vec3 actualStep = officer.position - prevPos;
    const float stepLen = length(actualStep);
    officer.walkCycle += stepLen * 2.8f;
    const float targetBlend = clampf(stepLen / std::max(dt * 3.8f, 0.001f), 0.0f, 1.0f);
    officer.moveBlend += (targetBlend - officer.moveBlend) * clampf(dt * 10.0f, 0.0f, 1.0f);
}

void DriveVerseGame::stepPolice(float dt) {
    police_.simulationClockSec += dt;
    const bool isNight = (timeOfDayHours_ < 6.0f || timeOfDayHours_ >= 19.0f);

    float playerSpeedKmh = length(player_.velocity) * 3.6f;
    if (player_.activeVehicleIndex >= 0 && static_cast<size_t>(player_.activeVehicleIndex) < vehicles_.size()) {
        playerSpeedKmh = std::abs(vehicles_[static_cast<size_t>(player_.activeVehicleIndex)].speedKmh);
    }

    bool anySeesPlayer = false;
    for (auto& u : police_.vehicleUnits) {
        if (!u.active || u.vehicleIndex < 0 || static_cast<size_t>(u.vehicleIndex) >= vehicles_.size()) continue;
        const VehicleInstance& v = vehicles_[static_cast<size_t>(u.vehicleIndex)];
        if (v.isPlayerControlled || v.isWrecked) continue;
        u.hasLineOfSight = hasPoliceLineOfSight(v.position + Vec3{0.0f, 1.4f, 0.0f}, player_.position + Vec3{0.0f, 1.2f, 0.0f});
        if (u.hasLineOfSight) {
            anySeesPlayer = true;
            if (playerSpeedKmh > police_.config.speedingThresholdKmh) {
                reportCrime(CrimeType::Speeding, player_.position, clampf(playerSpeedKmh / 140.0f, 0.8f, 2.0f));
            }
        }
    }
    for (auto& o : police_.officers) {
        if (!o.active || o.inVehicle) continue;
        if (o.hasLineOfSight) anySeesPlayer = true;
    }

    if (police_.wantedStars > 0) {
        if (anySeesPlayer) {
            police_.timeSinceLastSeenSec = 0.0f;
            police_.wantedDecayAccumSec = 0.0f;
            police_.lastKnownPlayerPos = player_.position;
            police_.lastKnownPlayerVel = player_.velocity;
            for (auto& u : police_.vehicleUnits) {
                if (!u.active) continue;
                if (police_.wantedStars > u.unitId) {
                    u.state = PoliceAIState::Pursuit;
                    u.lastKnownPlayerPos = player_.position;
                }
            }
        } else {
            police_.timeSinceLastSeenSec += dt;
            if (police_.timeSinceLastSeenSec > 5.0f) {
                bool switched = false;
                for (auto& u : police_.vehicleUnits) {
                    if (u.state == PoliceAIState::Pursuit) {
                        u.state = PoliceAIState::Search;
                        u.stateTimerSec = 0.0f;
                        switched = true;
                    }
                }
                if (switched) {
                    broadcastPoliceRadio(2, "10-20", "Lost visual on suspect - searching area", -1);
                }
            }
            if (police_.timeSinceLastSeenSec > police_.config.wantedDecayDelaySec) {
                police_.wantedDecayAccumSec += dt;
                if (police_.wantedDecayAccumSec >= police_.config.wantedDecayStepSec) {
                    police_.wantedDecayAccumSec = 0.0f;
                    police_.wantedStars = std::max(0, police_.wantedStars - 1);
                    police_.crimeHeat = std::max(0.0f, police_.crimeHeat - 45.0f);
                    if (police_.wantedStars == 0) {
                        police_.crimeHeat = 0.0f;
                        for (auto& u : police_.vehicleUnits) {
                            u.state = PoliceAIState::ReturnToPatrol;
                            u.stateTimerSec = 0.0f;
                            if (u.vehicleIndex >= 0 && static_cast<size_t>(u.vehicleIndex) < vehicles_.size()) {
                                vehicles_[static_cast<size_t>(u.vehicleIndex)].sirenActive = false;
                            }
                        }
                        for (auto& o : police_.officers) {
                            o.state = PoliceAIState::ReturnToPatrol;
                            o.stateTimerSec = 0.0f;
                        }
                        broadcastPoliceRadio(3, "10-4", "All clear - resume normal patrol", -1);
                    }
                }
            }
        }
    }

    for (auto& u : police_.vehicleUnits) {
        stepPoliceVehicle(u, dt, isNight);
    }
    for (auto& o : police_.officers) {
        stepPoliceOfficer(o, dt, isNight);
    }

    if (police_.wantedStars > 0) {
        bool cornered = false;
        for (const auto& u : police_.vehicleUnits) {
            if (!u.active || u.vehicleIndex < 0 || static_cast<size_t>(u.vehicleIndex) >= vehicles_.size()) continue;
            const VehicleInstance& v = vehicles_[static_cast<size_t>(u.vehicleIndex)];
            if (!v.isWrecked && length(player_.position - v.position) < 7.5f) {
                cornered = true;
                break;
            }
        }
        if (!cornered) {
            for (const auto& o : police_.officers) {
                if (o.active && !o.inVehicle && o.knockdownTimer <= 0.0f && length(player_.position - o.position) < 3.5f) {
                    cornered = true;
                    break;
                }
            }
        }
        if (cornered && playerSpeedKmh < 12.0f) {
            police_.chaseTimerSec += dt;
            if (police_.chaseTimerSec >= 2.5f) {
                police_.playerArrested = true;
                police_.arrestCount += 1;
                police_.wantedStars = 0;
                police_.crimeHeat = 0.0f;
                police_.chaseTimerSec = 0.0f;
                economy_.cashInr = std::max(0.0, economy_.cashInr - 5000.0);
                for (auto& u : police_.vehicleUnits) {
                    u.state = PoliceAIState::ReturnToPatrol;
                    u.stateTimerSec = 0.0f;
                    if (u.vehicleIndex >= 0 && static_cast<size_t>(u.vehicleIndex) < vehicles_.size()) {
                        vehicles_[static_cast<size_t>(u.vehicleIndex)].sirenActive = false;
                    }
                }
                for (auto& o : police_.officers) {
                    o.state = PoliceAIState::ReturnToPatrol;
                    o.stateTimerSec = 0.0f;
                }
                broadcastPoliceRadio(4, "10-15", "Suspect in custody", -1);
            }
        } else {
            police_.chaseTimerSec = 0.0f;
        }
    } else {
        police_.chaseTimerSec = 0.0f;
    }

    float nearestSirenDist = 10000.0f;
    bool anySirenActive = false;
    for (const auto& v : vehicles_) {
        if (v.sirenActive && !v.isWrecked) {
            anySirenActive = true;
            nearestSirenDist = std::min(nearestSirenDist, length(player_.position - v.position));
        }
    }
    police_.sirenAudioIntensity = anySirenActive ? clampf(1.0f - (nearestSirenDist / 95.0f), 0.0f, 1.0f) : 0.0f;
    police_.sirenAudioWail = (police_.wantedStars >= 3 || police_.timeSinceLastSeenSec > 4.0f);
}

std::string DriveVerseGame::serializePoliceState() const {
    char buf[192];
    std::snprintf(buf, sizeof(buf), "DV_POLICE_V1|%d|%.2f|%d|%.2f|%.2f|%d",
                  police_.wantedStars,
                  police_.crimeHeat,
                  police_.arrestCount,
                  police_.lastKnownPlayerPos.x,
                  police_.lastKnownPlayerPos.z,
                  police_.playerArrested ? 1 : 0);
    return std::string(buf);
}

bool DriveVerseGame::deserializePoliceState(const std::string& data) {
    int stars = 0;
    float heat = 0.0f;
    int arrests = 0;
    float lastX = 0.0f;
    float lastZ = 0.0f;
    int arrested = 0;
    if (std::sscanf(data.c_str(), "DV_POLICE_V1|%d|%f|%d|%f|%f|%d",
                    &stars, &heat, &arrests, &lastX, &lastZ, &arrested) != 6) {
        return false;
    }
    police_.wantedStars = static_cast<int>(clampf(static_cast<float>(stars), 0.0f, 5.0f));
    police_.crimeHeat = clampf(heat, 0.0f, 260.0f);
    police_.arrestCount = std::max(0, arrests);
    police_.lastKnownPlayerPos = {lastX, 0.0f, lastZ};
    police_.playerArrested = (arrested != 0);
    police_.timeSinceLastSeenSec = 0.0f;
    police_.wantedDecayAccumSec = 0.0f;

    for (auto& u : police_.vehicleUnits) {
        u.state = (police_.wantedStars > u.unitId) ? PoliceAIState::Pursuit : PoliceAIState::Patrol;
        u.lastKnownPlayerPos = police_.lastKnownPlayerPos;
        if (u.vehicleIndex >= 0 && static_cast<size_t>(u.vehicleIndex) < vehicles_.size()) {
            vehicles_[static_cast<size_t>(u.vehicleIndex)].sirenActive = (police_.wantedStars > u.unitId);
        }
    }
    for (auto& o : police_.officers) {
        o.state = (police_.wantedStars > 0) ? PoliceAIState::Investigate : PoliceAIState::Patrol;
        o.targetPos = police_.lastKnownPlayerPos;
    }
    return true;
}


void DriveVerseGame::stepPetrolStationAndMorningTanker(float dt) {
    // Morning Petrol Tanker Auto-Refill at 06:00 AM daily
    if (timeOfDayHours_ >= 6.0f && timeOfDayHours_ < 7.0f &&
        !petrolStation_.tankerArrivedToday && petrolStation_.lastRefillDay != currentDay_) {
        petrolStation_.undergroundTankLiters = petrolStation_.maxTankLiters;
        petrolStation_.tankerArrivedToday = true;
        petrolStation_.lastRefillDay = currentDay_;
    }
    if (petrolStation_.attendantFueling) {
        petrolStation_.nozzleAnimProgress += dt * 0.5f;
        if (petrolStation_.nozzleAnimProgress >= 1.0f) {
            petrolStation_.attendantFueling = false;
            petrolStation_.nozzleAnimProgress = 0.0f;
        }
    }
}

void DriveVerseGame::stepStockMarketTick(float dt) {
    stockTickAccum_ += dt;
    if (stockTickAccum_ < 1.0f) return;
    stockTickAccum_ -= 1.0f;
    for (auto& t : stockMarket_) {
        float pct = (nextRand01() - 0.495f) * t.volatility;
        t.currentPrice = std::max(15.0f, t.currentPrice * (1.0f + pct));
    }
}

// ============================================================================
// Render Packet Builder for Vulkan 1.1 Pipeline
// ============================================================================
void DriveVerseGame::setDestructionQuality(GraphicsPreset preset) {
    switch (preset) {
        case GraphicsPreset::Low:
            destructionConfig_.maxPhysicsDebris = 16;
            destructionConfig_.maxDustParticles = 24;
            destructionConfig_.voronoiCellsPerImpact = 6;
            destructionConfig_.physicsLodDistance = 45.0f;
            destructionConfig_.sleepSpeedThreshold = 0.45f;
            destructionConfig_.gpuDustEnabled = true;
            break;
        case GraphicsPreset::Medium:
            destructionConfig_.maxPhysicsDebris = 32;
            destructionConfig_.maxDustParticles = 48;
            destructionConfig_.voronoiCellsPerImpact = 10;
            destructionConfig_.physicsLodDistance = 65.0f;
            destructionConfig_.sleepSpeedThreshold = 0.35f;
            destructionConfig_.gpuDustEnabled = true;
            break;
        case GraphicsPreset::High:
            destructionConfig_.maxPhysicsDebris = 48;
            destructionConfig_.maxDustParticles = 72;
            destructionConfig_.voronoiCellsPerImpact = 14;
            destructionConfig_.physicsLodDistance = 85.0f;
            destructionConfig_.sleepSpeedThreshold = 0.28f;
            destructionConfig_.gpuDustEnabled = true;
            break;
        case GraphicsPreset::Ultra4K:
            destructionConfig_.maxPhysicsDebris = 64;
            destructionConfig_.maxDustParticles = 96;
            destructionConfig_.voronoiCellsPerImpact = 18;
            destructionConfig_.physicsLodDistance = 110.0f;
            destructionConfig_.sleepSpeedThreshold = 0.22f;
            destructionConfig_.gpuDustEnabled = true;
            break;
    }
}

void DriveVerseGame::setGraphicsPreset(GraphicsPreset preset) {
    setDestructionQuality(preset);
    graphics_.preset = preset;
    switch (preset) {
        case GraphicsPreset::Low:
            graphics_.textureResolution = 1024;
            graphics_.shadowMapResolution = 1024;
            graphics_.msaaSamples = 1;
            graphics_.maxAnisotropy = 4.0f;
            graphics_.renderScale = 0.85f;
            graphics_.clearcoatEnabled = false;
            graphics_.proceduralMicroNormals4K = false;
            break;
        case GraphicsPreset::Medium:
            graphics_.textureResolution = 2048;
            graphics_.shadowMapResolution = 2048;
            graphics_.msaaSamples = 2;
            graphics_.maxAnisotropy = 8.0f;
            graphics_.renderScale = 1.0f;
            graphics_.clearcoatEnabled = true;
            graphics_.proceduralMicroNormals4K = true;
            break;
        case GraphicsPreset::High:
            graphics_.textureResolution = 2048;
            graphics_.shadowMapResolution = 4096;
            graphics_.msaaSamples = 4;
            graphics_.maxAnisotropy = 16.0f;
            graphics_.renderScale = 1.25f;
            graphics_.clearcoatEnabled = true;
            graphics_.proceduralMicroNormals4K = true;
            break;
        case GraphicsPreset::Ultra4K:
            graphics_.textureResolution = 4096;
            graphics_.shadowMapResolution = 4096;
            graphics_.msaaSamples = 4;
            graphics_.maxAnisotropy = 16.0f;
            graphics_.renderScale = 1.5f;
            graphics_.clearcoatEnabled = true;
            graphics_.proceduralMicroNormals4K = true;
            break;
    }
}

void DriveVerseGame::buildRenderInstances(std::vector<RenderBoxInstance>& outBoxes) const { buildRenderInstances(outBoxes, player_.position, Mat4{}); }
void DriveVerseGame::buildRenderInstances(std::vector<RenderBoxInstance>& outBoxes, const Vec3& cameraPos, const Mat4& viewProj) const {
    outBoxes.clear();
    outBoxes.reserve(staticMeshes_.size() + vehicles_.size() * 11 + npcs_.size() + 40);
    const FrustumPlanes6 frustum = extractFrustumPlanes6(viewProj); visibleCellsLastFrame_ = 0; culledStaticMeshesLastFrame_ = 0;
    // 1. Static 4K world (352 meshes with per-surface 4K PBR material types)
    auto emitStaticMesh = [&](const StaticMesh& m) { if (m.name.rfind("RoadPuddle_", 0) == 0) return;
        const float maxDim = std::max(m.scale.x, std::max(m.scale.y, m.scale.z));
        if (maxDim < 180.0f) {
            const float dx = m.position.x - cameraPos.x;
            const float dz = m.position.z - cameraPos.z;
            const float distSq = dx * dx + dz * dz;
            const float cullDist = (maxDim >= 18.0f) ? 2200.0f : ((maxDim >= 4.0f) ? 650.0f : 240.0f);
            if (distSq > cullDist * cullDist) { ++culledStaticMeshesLastFrame_; return; } if (frustum.valid) { const Vec3 half{m.scale.x * 0.5f, m.scale.y * 0.5f, m.scale.z * 0.5f}; if (!isAabbInsideFrustum(frustum, {m.position.x - half.x, m.position.y - half.y, m.position.z - half.z}, {m.position.x + half.x, m.position.y + half.y, m.position.z + half.z})) { ++culledStaticMeshesLastFrame_; return; } }
}
        RenderBoxInstance box{m.position, m.scale, m.yawRad, m.albedo,
                              m.roughness, m.metallic, 0.0f, m.windStrength,
                              m.materialType, 0.0f};
        box.assetFile = m.assetFile;
        box.assetModelInstance = m.assetModelInstance;
        box.isGablePrism = m.isGablePrism;
        outBoxes.push_back(std::move(box));
        if (m.crackLevel > 0.15f && !m.collapsing) {
            RenderBoxInstance crackBand{
                {m.position.x, m.position.y * (0.35f + 0.35f * m.crackLevel), m.position.z},
                {m.scale.x + 0.18f, 0.25f + 0.55f * m.crackLevel, m.scale.z + 0.18f},
                m.yawRad, {0.06f, 0.06f, 0.07f},
                0.96f, 0.02f, 0.0f, 0.0f,
                MaterialType4K::VoxelBlock4K, 0.0f};
            outBoxes.push_back(std::move(crackBand));
        }
        if (m.glassState == GlassState::Cracked && !m.collapsing) {
            RenderBoxInstance glassCrack{
                {m.position.x, m.position.y * 0.6f, m.position.z},
                {m.scale.x + 0.22f, std::max(0.6f, m.scale.y * 0.32f), m.scale.z + 0.22f},
                m.yawRad, {0.68f, 0.88f, 0.98f},
                0.06f, 0.85f, 0.0f, 0.0f,
                MaterialType4K::GlassSkyscraper4K, 0.0f};
            outBoxes.push_back(std::move(glassCrack));
        }
    }; for (size_t idx : globalMacroMeshIndices_) { if (idx < staticMeshes_.size()) emitStaticMesh(staticMeshes_[idx]); } for (const auto& cell : spatialCells_) { const float cx = 0.5f * (cell.boundsMin.x + cell.boundsMax.x) - cameraPos.x; const float cz = 0.5f * (cell.boundsMin.z + cell.boundsMax.z) - cameraPos.z; if (cx * cx + cz * cz > 2400.0f * 2400.0f) { culledStaticMeshesLastFrame_ += static_cast<decltype(culledStaticMeshesLastFrame_)>(cell.meshIndices.size()); continue; } if (frustum.valid && !isAabbInsideFrustum(frustum, cell.boundsMin, cell.boundsMax)) { culledStaticMeshesLastFrame_ += static_cast<decltype(culledStaticMeshesLastFrame_)>(cell.meshIndices.size()); continue; } ++visibleCellsLastFrame_; for (size_t idx : cell.meshIndices) { if (idx < staticMeshes_.size()) emitStaticMesh(staticMeshes_[idx]); } }

    // 2. All 33 vehicles with 4K multi-part detail: clearcoat body, tinted glass cabin,
    //    chrome front grille, 4 rubber/alloy wheels, headlights, brake lights & articulated doors
    const float cc = graphics_.clearcoatEnabled ? 0.95f : 0.0f;
    for (const auto& v : vehicles_) {
        if (v.specIndex < 0 || static_cast<size_t>(v.specIndex) >= catalog_.size()) continue;
        const VehicleSpec& spec = catalog_[v.specIndex];
        const bool useTraffic = v.isTrafficAI && !v.isPlayerControlled && v.hasTrafficIdentity;
        const Vec3 dims = useTraffic ? v.trafficDimensions : spec.dimensions;
        const Vec3 bodyColor = useTraffic ? v.trafficPaintColor : spec.color;
        const float bodyRough = useTraffic ? v.trafficPaintRoughness : 0.16f;
        const float bodyMetal = useTraffic ? v.trafficPaintMetallic : 0.72f;
        const float bodyCoat = useTraffic ? (graphics_.clearcoatEnabled ? v.trafficPaintClearcoat : 0.0f) : cc;
        const float wheelR = useTraffic ? v.trafficWheelRadiusM : 0.34f;
        const float groundClear = useTraffic ? v.trafficGroundClearanceM : 0.18f;
        auto pushVehicleBox = [&](RenderBoxInstance box, bool overlay = false) {
            box.assetFile = spec.assetFile;
            box.assetOverlay = overlay;
            box.vehicleProxy = true;
            outBoxes.push_back(std::move(box));
        };
        float cy = std::cos(v.yawRad);
        float sy = std::sin(v.yawRad);
        auto toWorld = [&](Vec3 local) -> Vec3 {
            return {
                v.position.x + local.x * cy + local.z * sy,
                v.position.y + local.y,
                v.position.z - local.x * sy + local.z * cy
            };
        };

        // Lower clearcoat chassis body
        pushVehicleBox({
            toWorld({0.0f, dims.y * 0.36f + groundClear, 0.0f}),
            {dims.x, dims.y * 0.56f, dims.z},
            v.yawRad, bodyColor, bodyRough, bodyMetal, 0.0f, 0.0f,
            MaterialType4K::CarClearcoat4K, bodyCoat
        });
        // Upper tinted glass greenhouse / cabin
    pushVehicleBox({
            toWorld({0.0f, dims.y * 0.78f + (groundClear - 0.18f) * 0.5f, -dims.z * 0.06f}),
            {dims.x * 0.84f, dims.y * 0.36f, dims.z * 0.54f},
            v.yawRad, {0.14f, 0.20f, 0.28f}, 0.06f, 0.80f, 0.0f, 0.0f,
            MaterialType4K::GlassSkyscraper4K, bodyCoat
        });
        // Chrome front grille
        pushVehicleBox({
            toWorld({0.0f, dims.y * 0.32f + (groundClear - 0.18f) * 0.5f, dims.z * 0.505f}),
            {dims.x * 0.58f, dims.y * 0.20f, 0.08f},
            v.yawRad, {0.82f, 0.84f, 0.88f}, 0.14f, 0.95f, 0.0f, 0.0f,
            MaterialType4K::ChromeMetal4K, 0.0f
        });

        // 4 Independent rubber-tread wheels + alloy rims
           float wx = dims.x * 0.48f;
        const float wz = useTraffic ? (v.trafficWheelbaseM * 0.5f) : (dims.z * 0.31f);
        const Vec3 wheelOffsets[4] = {
            { wx, wheelR,  wz}, {-wx, wheelR,  wz},
            { wx, wheelR, -wz}, {-wx, wheelR, -wz}
        };
        for (int w = 0; w < 4; ++w) {
            float steerYaw = v.yawRad + ((w < 2) ? v.steerAngleRad : 0.0f);
            pushVehicleBox({
                toWorld(wheelOffsets[w]),
                {0.26f, wheelR * 2.0f, wheelR * 2.0f}, steerYaw,
                {0.18f, 0.18f, 0.20f}, 0.76f, 0.12f, 0.0f, 0.0f,
                MaterialType4K::RubberTire4K, 0.0f
            });
}

        // Floating procedural door boxes removed on all 33 vehicles (clean GLB meshes only).

        // Emissive LED Headlights & Brake Lights
            if (v.headlightsOn) {
            pushVehicleBox({
                toWorld({0.0f, dims.y * 0.38f + (groundClear - 0.18f) * 0.5f, dims.z * 0.51f}),
                {dims.x * 0.76f, 0.18f, 0.10f},
                v.yawRad, {1.0f, 0.98f, 0.90f}, 0.1f, 0.0f, 8.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
        }
        if (v.brakeLightsOn) {
            pushVehicleBox({
                toWorld({0.0f, dims.y * 0.40f + (groundClear - 0.18f) * 0.5f, -dims.z * 0.51f}),
                {dims.x * 0.78f, 0.16f, 0.10f},
                v.yawRad, {1.0f, 0.08f, 0.06f}, 0.1f, 0.0f, 7.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
}

        // Visual Car Dents
        if (v.dentFront > 0.08f) {
            pushVehicleBox({
                toWorld({0.0f, spec.dimensions.y * 0.42f, spec.dimensions.z * 0.49f}),
                {spec.dimensions.x * (0.45f + 0.35f * v.dentFront), 0.16f + 0.18f * v.dentFront, 0.14f + 0.16f * v.dentFront},
                v.yawRad, {0.14f, 0.14f, 0.16f}, 0.82f, 0.35f, 0.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
        }
        if (v.dentRear > 0.08f) {
            pushVehicleBox({
                toWorld({0.0f, spec.dimensions.y * 0.42f, -spec.dimensions.z * 0.49f}),
                {spec.dimensions.x * (0.45f + 0.35f * v.dentRear), 0.16f + 0.18f * v.dentRear, 0.14f + 0.16f * v.dentRear},
                v.yawRad, {0.14f, 0.14f, 0.16f}, 0.82f, 0.35f, 0.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
        }
        if (v.dentLeft > 0.08f) {
            pushVehicleBox({
                toWorld({-spec.dimensions.x * 0.49f, spec.dimensions.y * 0.42f, 0.0f}),
                {0.14f + 0.16f * v.dentLeft, 0.18f + 0.20f * v.dentLeft, spec.dimensions.z * (0.28f + 0.32f * v.dentLeft)},
                v.yawRad, {0.14f, 0.14f, 0.16f}, 0.82f, 0.35f, 0.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
        }
        if (v.dentRight > 0.08f) {
            pushVehicleBox({
                toWorld({spec.dimensions.x * 0.49f, spec.dimensions.y * 0.42f, 0.0f}),
                {0.14f + 0.16f * v.dentRight, 0.18f + 0.20f * v.dentRight, spec.dimensions.z * (0.28f + 0.32f * v.dentRight)},
                v.yawRad, {0.14f, 0.14f, 0.16f}, 0.82f, 0.35f, 0.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
        }

        // Visual Windshield Cracks
        if (v.windshieldCrack > 0.10f) {
            const float cw = spec.dimensions.x * (0.30f + 0.38f * v.windshieldCrack);
            pushVehicleBox({
                toWorld({-0.12f, spec.dimensions.y * 0.78f, spec.dimensions.z * 0.22f}),
                {cw, 0.04f, 0.04f},
                v.yawRad + 0.35f, {0.88f, 0.94f, 1.0f}, 0.05f, 0.2f, 0.0f, 0.0f,
                MaterialType4K::GlassSkyscraper4K, 0.0f
            }, true);
            pushVehicleBox({
                toWorld({0.14f, spec.dimensions.y * 0.74f, spec.dimensions.z * 0.23f}),
                {cw * 0.85f, 0.035f, 0.04f},
                v.yawRad - 0.42f, {0.88f, 0.94f, 1.0f}, 0.05f, 0.2f, 0.0f, 0.0f,
                MaterialType4K::GlassSkyscraper4K, 0.0f
            }, true);
        }

        // Police Flashing Red/Blue Emergency Lightbar & Surface Glow
        if (spec.isPolice) {
            const float barY = spec.dimensions.y * 1.02f;
            pushVehicleBox({
                toWorld({0.0f, barY, -0.05f}),
                {spec.dimensions.x * 0.56f, 0.08f, 0.22f},
                v.yawRad, {0.10f, 0.11f, 0.13f}, 0.45f, 0.65f, 0.0f, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
            const float pulse = std::sin(v.sirenPhase);
            const float redEmit = v.sirenActive ? ((pulse >= 0.0f) ? 14.0f : 1.2f) : 0.4f;
            const float blueEmit = v.sirenActive ? ((pulse < 0.0f) ? 14.0f : 1.2f) : 0.4f;
            pushVehicleBox({
                toWorld({-spec.dimensions.x * 0.19f, barY + 0.05f, -0.05f}),
                {spec.dimensions.x * 0.22f, 0.10f, 0.18f},
                v.yawRad, {1.0f, 0.08f, 0.08f}, 0.1f, 0.0f, redEmit, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
            pushVehicleBox({
                toWorld({spec.dimensions.x * 0.19f, barY + 0.05f, -0.05f}),
                {spec.dimensions.x * 0.22f, 0.10f, 0.18f},
                v.yawRad, {0.08f, 0.35f, 1.0f}, 0.1f, 0.0f, blueEmit, 0.0f,
                MaterialType4K::ChromeMetal4K, 0.0f
            }, true);
            if (v.sirenActive) {
                const bool redSide = (pulse >= 0.0f);
                pushVehicleBox({
                    toWorld({redSide ? -1.1f : 1.1f, 0.04f, 0.0f}),
                    {2.4f, 0.02f, 3.6f},
                    v.yawRad, redSide ? Vec3{1.0f, 0.10f, 0.10f} : Vec3{0.10f, 0.35f, 1.0f},
                    0.8f, 0.0f, 3.2f, 0.0f,
                    MaterialType4K::ChromeMetal4K, 0.0f
                }, true);
            }
}
    }

    // 3. 24 Walking NPCs
    for (const auto& n : npcs_) {
        RenderBoxInstance box{n.position + Vec3{0.0f, 0.9f, 0.0f}, {0.55f, 1.8f, 0.40f},
                              n.yawRad, n.shirtColor, 0.78f, 0.0f, 0.0f, 0.0f,
                              MaterialType4K::SkinFabric4K, 0.0f};
        box.assetFile = "football_player.glb";
        box.assetModelInstance = true;
        outBoxes.push_back(std::move(box));
    }

    // 3b. Active Police Officers (on-foot patrol, pursuit, radio/arrest poses, night flashlight)
    /* On-foot officers use real GLB models (swat_officer_1.glb / swat_officer_2.glb) rather than shaded boxes.
        if (!o.active || o.inVehicle) continue;
        const float fwdX = std::sin(o.yawRad);
        const float fwdZ = std::cos(o.yawRad);
        const float rgtX = std::cos(o.yawRad);
        const float rgtZ = -std::sin(o.yawRad);
        auto officerPos = [&](float rx, float ry, float rz) -> Vec3 {
            return {o.position.x + rgtX * rx + fwdX * rz, o.position.y + ry, o.position.z + rgtZ * rx + fwdZ * rz};
        };

        const float swing = std::sin(o.walkCycle) * o.moveBlend;
        // Navy uniform torso
        outBoxes.push_back({officerPos(0.0f, 1.15f, 0.0f), {0.48f, 0.62f, 0.28f},
                            o.yawRad, {0.07f, 0.14f, 0.30f}, 0.72f, 0.05f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        // Gold badge chest plate
        outBoxes.push_back({officerPos(0.11f, 1.24f, 0.15f), {0.08f, 0.09f, 0.03f},
                            o.yawRad, {0.95f, 0.78f, 0.22f}, 0.22f, 0.90f, 0.0f, 0.0f,
                            MaterialType4K::ChromeMetal4K, 0.0f});
        // Head & police cap
        outBoxes.push_back({officerPos(0.0f, 1.62f, 0.0f), {0.26f, 0.26f, 0.26f},
                            o.yawRad, {0.82f, 0.66f, 0.52f}, 0.68f, 0.0f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        outBoxes.push_back({officerPos(0.0f, 1.79f, 0.03f), {0.30f, 0.10f, 0.34f},
                            o.yawRad, {0.05f, 0.10f, 0.24f}, 0.55f, 0.0f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        // Animated legs
        outBoxes.push_back({officerPos(-0.12f, 0.44f, swing * 0.24f), {0.16f, 0.78f, 0.18f},
                            o.yawRad, {0.05f, 0.08f, 0.18f}, 0.80f, 0.0f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        outBoxes.push_back({officerPos(0.12f, 0.44f, -swing * 0.24f), {0.16f, 0.78f, 0.18f},
                            o.yawRad, {0.05f, 0.08f, 0.18f}, 0.80f, 0.0f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        // Animated arms (radio/arrest poses override swing)
        const float leftArmZ = (o.animState == OfficerAnimState::Radio) ? 0.18f : ((o.animState == OfficerAnimState::Arrest) ? 0.32f : (-swing * 0.22f));
        const float rightArmZ = (o.animState == OfficerAnimState::Arrest || o.flashlightOn) ? 0.32f : (swing * 0.22f);
        const float armY = (o.animState == OfficerAnimState::Radio || o.animState == OfficerAnimState::Arrest) ? 1.24f : 1.12f;
        outBoxes.push_back({officerPos(-0.32f, armY, leftArmZ), {0.13f, 0.52f, 0.14f},
                            o.yawRad, {0.07f, 0.14f, 0.30f}, 0.72f, 0.0f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        outBoxes.push_back({officerPos(0.32f, armY, rightArmZ), {0.13f, 0.52f, 0.14f},
                            o.yawRad, {0.07f, 0.14f, 0.30f}, 0.72f, 0.0f, 0.0f, 0.0f,
                            MaterialType4K::SkinFabric4K, 0.0f});
        // Night flashlight lens + forward light cone beam
        if (o.flashlightOn) {
            outBoxes.push_back({officerPos(0.32f, 1.22f, 0.58f), {0.08f, 0.08f, 0.10f},
                                o.yawRad, {1.0f, 0.96f, 0.84f}, 0.1f, 0.0f, 10.0f, 0.0f,
                                MaterialType4K::ChromeMetal4K, 0.0f});
            outBoxes.push_back({officerPos(0.32f, 1.18f, 2.2f), {0.65f, 0.45f, 3.0f},
                                o.yawRad, {1.0f, 0.96f, 0.82f}, 0.9f, 0.0f, 1.8f, 0.0f,
                                MaterialType4K::GlassSkyscraper4K, 0.0f});
        } */
    

    // 4. 5v5 Football players + Referee + Ball
    for (const auto& a : football_.actors) {
        Vec3 col = (a.team == 0) ? Vec3{0.10f, 0.35f, 0.92f}
                 : (a.team == 1) ? Vec3{0.90f, 0.14f, 0.14f}
                                 : Vec3{0.95f, 0.90f, 0.15f};
        RenderBoxInstance box{a.position + Vec3{0.0f, 0.9f, 0.0f}, {0.55f, 1.8f, 0.40f},
                              a.yawRad, col, 0.75f, 0.0f, 0.0f, 0.0f,
                              MaterialType4K::SkinFabric4K, 0.0f};
        box.assetFile = "football_player.glb";
        box.assetModelInstance = true;
        outBoxes.push_back(std::move(box));
    }
    outBoxes.push_back({football_.ballPos, {0.48f, 0.48f, 0.48f}, 0.0f,
                        {0.98f, 0.98f, 0.98f}, 0.35f, 0.0f, 0.0f, 0.0f,
                        MaterialType4K::SkinFabric4K, 0.0f});

    // 5. WAP-7 Express Train (Locomotive + 6 coaches)
    for (int c = 0; c <= train_.coachCount; ++c) {
        Vec3 pos = train_.position - Vec3{static_cast<float>(c) * 23.0f, 0.0f, 0.0f};
        Vec3 col = (c == 0) ? Vec3{0.92f, 0.92f, 0.94f} : Vec3{0.14f, 0.36f, 0.78f};
        RenderBoxInstance box{pos, {21.5f, 3.6f, 3.2f}, 0.0f, col, 0.28f, 0.55f, 0.0f, 0.0f,
                              MaterialType4K::CarClearcoat4K, 0.5f};
        if (c == 0) {
            box.assetFile = "wap7_indian_locomotive.glb";
            box.assetModelInstance = true;
        }
        outBoxes.push_back(std::move(box));
    }

    // 6. Main character model slot plus a procedural fallback when no optional model is found.
    // Aegis-style Destructible Building Debris, Shattered Glass & Dust Clouds
    for (const DebrisChunk& d : debris_) {
        const float remain = d.lifetime - d.age;
        const float fadeScale = remain < 2.0f ? clampf(remain * 0.5f, 0.05f, 1.0f) : 1.0f;
        MaterialType4K mat = MaterialType4K::VoxelBlock4K;
        if (d.isDust) {
            mat = MaterialType4K::Sand4K;
        } else if (d.isGlass || d.material == DestructionMaterial::Glass) {
            mat = MaterialType4K::GlassSkyscraper4K;
        } else if (d.material == DestructionMaterial::Stone) {
            mat = MaterialType4K::CathedralStone4K;
        } else if (d.material == DestructionMaterial::Wood) {
            mat = MaterialType4K::FoliageBark4K;
        }
        outBoxes.push_back({d.position, d.scale * fadeScale, d.yawRad, d.albedo,
                            d.roughness, d.metallic,
                            0.0f, 0.0f, mat, 0.0f});
    }

    if (player_.activeVehicleIndex < 0) {
        const float cy = std::cos(player_.yawRad);
        const float sy = std::sin(player_.yawRad);
        auto playerToWorld = [&](Vec3 local) -> Vec3 {
            return {
                player_.position.x + local.x * cy + local.z * sy,
                player_.position.y + local.y,
                player_.position.z - local.x * sy + local.z * cy
            };
        };
        // Full-height 1.80m GLB anchor for an optional character asset.
        const float walkBounce = std::abs(std::sin(player_.walkCycle)) * 0.04f * player_.moveBlend * (1.0f - player_.fallProgress);
        const float fallDrop = player_.fallProgress * 0.72f;
        RenderBoxInstance luciaModelSlot{player_.position + Vec3{0.0f, 0.90f + walkBounce - fallDrop, 0.0f},
                                         {0.86f, 1.80f * (1.0f - player_.fallProgress * 0.75f), 0.42f + player_.fallProgress * 1.15f},
                                         player_.yawRad, {1.0f, 1.0f, 1.0f}, 0.55f, 0.0f, 0.0f, 0.0f,
                                         MaterialType4K::SkinFabric4K, 0.0f};
        luciaModelSlot.assetFile = "lucia.glb";
        luciaModelSlot.assetModelInstance = true;
        luciaModelSlot.mainCharacter = true;
        luciaModelSlot.windStrength = player_.moveBlend * (1.0f - player_.fallProgress);
        outBoxes.push_back(std::move(luciaModelSlot));

        // Articulated fallback parts are hidden when a character GLB is available.
        RenderBoxInstance luciaTorso{playerToWorld({0.0f, 1.16f, 0.0f}), {0.34f, 0.52f, 0.22f},
                                     player_.yawRad, {0.92f, 0.26f, 0.42f}, 0.55f, 0.0f, 0.0f, 0.0f,
                                     MaterialType4K::SkinFabric4K, 0.0f};
        luciaTorso.assetFile = "lucia.glb";
        luciaTorso.mainCharacter = true;
        outBoxes.push_back(std::move(luciaTorso));

        auto pushLuciaPart = [&](Vec3 localPos, Vec3 scale, Vec3 color) {
            RenderBoxInstance part{playerToWorld(localPos), scale, player_.yawRad,
                                   color, 0.62f, 0.0f, 0.0f, 0.0f,
                                   MaterialType4K::SkinFabric4K, 0.0f};
            part.assetFile = "lucia.glb";
            part.mainCharacter = true;
            outBoxes.push_back(std::move(part));
        };
        // Head + dark hair + relaxed arms at sides (NO T-pose) + jeans + shoes
        pushLuciaPart({0.0f, 1.60f, 0.0f},   {0.22f, 0.25f, 0.22f}, {0.86f, 0.68f, 0.55f}); // Head
        pushLuciaPart({0.0f, 1.64f, -0.04f}, {0.26f, 0.28f, 0.24f}, {0.10f, 0.07f, 0.06f}); // Dark hair
        pushLuciaPart({-0.23f, 1.10f, 0.0f}, {0.10f, 0.54f, 0.10f}, {0.86f, 0.68f, 0.55f}); // Left arm (down)
        pushLuciaPart({ 0.23f, 1.10f, 0.0f}, {0.10f, 0.54f, 0.10f}, {0.86f, 0.68f, 0.55f}); // Right arm (down)
        pushLuciaPart({-0.10f, 0.46f, 0.0f}, {0.14f, 0.78f, 0.15f}, {0.14f, 0.24f, 0.44f}); // Left leg (denim)
        pushLuciaPart({ 0.10f, 0.46f, 0.0f}, {0.14f, 0.78f, 0.15f}, {0.14f, 0.24f, 0.44f}); // Right leg (denim)
        pushLuciaPart({-0.10f, 0.06f, 0.04f},{0.14f, 0.10f, 0.24f}, {0.95f, 0.95f, 0.97f}); // Left sneaker
        pushLuciaPart({ 0.10f, 0.06f, 0.04f},{0.14f, 0.10f, 0.24f}, {0.95f, 0.95f, 0.97f}); // Right sneaker
        if (player_.handIK.phase != HandIKPhase::Idle) {
            const auto& pose = player_.handIK.currentPose;
            Vec3 upperMid = lerp3(pose.shoulderPos, pose.elbowPos, 0.5f);
            Vec3 lowerMid = lerp3(pose.elbowPos, pose.handPos, 0.5f);
            outBoxes.push_back({upperMid, {0.10f, 0.10f, player_.handIK.upperArmLen}, 0.0f,
                                {0.88f, 0.70f, 0.56f}, 0.7f, 0.0f, 0.0f, 0.0f,
                                MaterialType4K::SkinFabric4K, 0.0f});
            outBoxes.push_back({lowerMid, {0.09f, 0.09f, player_.handIK.forearmLen}, 0.0f,
                                {0.88f, 0.70f, 0.56f}, 0.7f, 0.0f, 0.0f, 0.0f,
                                MaterialType4K::SkinFabric4K, 0.0f});
      
    // Procedural Multi-Species Trees & Bushes (3-Tier Distance LOD + Individual 3D Leaves + Falling Leaves)
    {
        auto hash01 = [](uint32_t s) -> float {
            s = s * 747796405u + 2891336453u;
            s = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
            s = (s >> 22u) ^ s;
            return static_cast<float>(s & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
        };
        auto speciesColor = [&](uint8_t sp, uint32_t seed) -> Vec3 {
            const float t = hash01(seed + 91u);
            switch (sp) {
                case 0: return {0.06f + 0.04f * t, 0.24f + 0.08f * t, 0.10f + 0.04f * t}; // Deep Pine emerald
                case 1: return {0.12f + 0.08f * t, 0.36f + 0.10f * t, 0.09f + 0.04f * t}; // Rich Oak green
                case 2: return (t < 0.5f) ? Vec3{0.82f + 0.12f * t, 0.38f + 0.22f * t, 0.06f}
                                          : Vec3{0.72f + 0.16f * t, 0.14f + 0.10f * t, 0.06f}; // Autumn Maple
                case 3: return {0.16f + 0.08f * t, 0.44f + 0.10f * t, 0.12f + 0.05f * t}; // Coastal Palm
                case 4: return {0.40f + 0.12f * t, 0.58f + 0.12f * t, 0.14f + 0.06f * t}; // Birch chartreuse
                default: return {0.12f + 0.06f * t, 0.34f + 0.10f * t, 0.10f + 0.04f * t}; // Bush
            }
        };
        const float animTime = static_cast<float>(currentDay_) * 86400.0f + timeOfDayHours_ * 3600.0f;
        struct HeroCand { float distSq; size_t idx; };
        std::vector<HeroCand> heroCands;
        heroCands.reserve(32);
        for (size_t ti = 0; ti < trees_.size(); ++ti) {
            const ProceduralTreeInstance& tr = trees_[ti];
            const float dx = tr.position.x - cameraPos.x;
            const float dz = tr.position.z - cameraPos.z;
            const float distSq = dx * dx + dz * dz;
            if (tr.species == 5) {
                if (distSq > 72.0f * 72.0f) continue;
                const Vec3 bc = speciesColor(5, tr.seed);
                const float r = tr.crownRadius;
                outBoxes.push_back({{tr.position.x, tr.position.y + r * 0.45f, tr.position.z},
                                    {r * 1.9f, r * 1.05f, r * 1.7f}, tr.yawRad, bc,
                                    0.86f, 0.0f, 0.0f, 0.45f, MaterialType4K::FoliageBark4K, 0.0f});
                outBoxes.push_back({{tr.position.x + std::cos(tr.yawRad) * r * 0.42f,
                                     tr.position.y + r * 0.38f,
                                     tr.position.z + std::sin(tr.yawRad) * r * 0.42f},
                                    {r * 1.35f, r * 0.85f, r * 1.25f}, tr.yawRad + 0.9f, bc * 0.88f,
                                    0.88f, 0.0f, 0.0f, 0.45f, MaterialType4K::FoliageBark4K, 0.0f});
                continue;
            }
            if (distSq > 210.0f * 210.0f) continue;
            if (distSq < 32.0f * 32.0f) {
                heroCands.push_back({distSq, ti});
                continue;
            }
            const float d = std::sqrt(distSq);
            const Vec3 barkCol = (tr.species == 4) ? Vec3{0.76f, 0.74f, 0.70f} : Vec3{0.26f, 0.18f, 0.12f};
            const Vec3 leafCol = speciesColor(tr.species, tr.seed);
            const float td = tr.trunkRadius * 2.0f;
            if (d >= 95.0f) {
                // LOD 2: compact 1-trunk + 1-crown distant silhouette
                outBoxes.push_back({{tr.position.x, tr.position.y + tr.trunkHeight * 0.5f, tr.position.z},
                                    {td, tr.trunkHeight, td}, tr.yawRad, barkCol,
                                    0.92f, 0.0f, 0.0f, 0.0f, MaterialType4K::FoliageBark4K, 0.0f});
                outBoxes.push_back({{tr.position.x, tr.position.y + tr.trunkHeight + tr.crownRadius * 0.45f, tr.position.z},
                                    {tr.crownRadius * 1.9f, tr.crownRadius * 1.55f, tr.crownRadius * 1.9f}, tr.yawRad, leafCol,
                                    0.84f, 0.0f, 0.0f, 0.15f, MaterialType4K::FoliageBark4K, 0.0f});
            } else {
                // LOD 1: bark trunk + 3 layered sculpted 3D canopy clusters
                outBoxes.push_back({{tr.position.x, tr.position.y + tr.trunkHeight * 0.5f, tr.position.z},
                                    {td, tr.trunkHeight, td}, tr.yawRad, barkCol,
                                    0.90f, 0.0f, 0.0f, 0.0f, MaterialType4K::FoliageBark4K, 0.0f});
                for (int c = 0; c < 3; ++c) {
                    const float cf = static_cast<float>(c);
                    const float sc = (tr.species == 0) ? (1.95f - cf * 0.42f) : (1.85f - cf * 0.28f);
                    const float hy = tr.trunkHeight + tr.crownRadius * (0.18f + cf * 0.44f);
                    outBoxes.push_back({{tr.position.x, tr.position.y + hy, tr.position.z},
                                        {tr.crownRadius * sc, tr.crownRadius * 0.78f, tr.crownRadius * sc},
                                        tr.yawRad + cf * 1.05f, leafCol * (0.90f + cf * 0.08f),
                                        0.82f, 0.0f, 0.0f, 0.35f, MaterialType4K::FoliageBark4K, 0.0f});
                }
            }
        }
        std::sort(heroCands.begin(), heroCands.end(), [](const HeroCand& a, const HeroCand& b) {
            return a.distSq < b.distSq;
        });
        for (size_t hi = 0; hi < heroCands.size(); ++hi) {
            const ProceduralTreeInstance& tr = trees_[heroCands[hi].idx];
            const Vec3 barkCol = (tr.species == 4) ? Vec3{0.78f, 0.76f, 0.72f} : Vec3{0.26f, 0.18f, 0.12f};
            const float td = tr.trunkRadius * 2.0f;
            outBoxes.push_back({{tr.position.x, tr.position.y + tr.trunkHeight * 0.5f, tr.position.z},
                                {td, tr.trunkHeight, td}, tr.yawRad, barkCol,
                                0.90f, 0.0f, 0.0f, 0.0f, MaterialType4K::FoliageBark4K, 0.0f});
            if (hi >= 14) {
                const Vec3 leafCol = speciesColor(tr.species, tr.seed);
                for (int c = 0; c < 3; ++c) {
                    const float cf = static_cast<float>(c);
                    const float sc = 1.85f - cf * 0.28f;
                    outBoxes.push_back({{tr.position.x, tr.position.y + tr.trunkHeight + tr.crownRadius * (0.18f + cf * 0.44f), tr.position.z},
                                        {tr.crownRadius * sc, tr.crownRadius * 0.78f, tr.crownRadius * sc},
                                        tr.yawRad + cf * 1.05f, leafCol * (0.90f + cf * 0.08f),
                                        0.82f, 0.0f, 0.0f, 0.35f, MaterialType4K::FoliageBark4K, 0.0f});
                }
                continue;
            }
            // LOD 0: 3 angled 3D branches + 24 individual 3D leaves + 2 animated falling leaves
            for (int b = 0; b < 3; ++b) {
                const float bang = tr.yawRad + static_cast<float>(b) * 2.0944f;
                const float brLen = tr.crownRadius * 0.72f;
                outBoxes.push_back({{tr.position.x + std::cos(bang) * brLen * 0.45f,
                                     tr.position.y + tr.trunkHeight * 0.78f + static_cast<float>(b) * 0.28f,
                                     tr.position.z + std::sin(bang) * brLen * 0.45f},
                                    {brLen, tr.trunkRadius * 0.55f, tr.trunkRadius * 0.55f},
                                    bang, barkCol * 0.92f, 0.88f, 0.0f, 0.0f, 0.12f,
                                    MaterialType4K::FoliageBark4K, 0.0f});
            }
            for (int l = 0; l < 24; ++l) {
                const uint32_t ls = tr.seed + static_cast<uint32_t>(l) * 31u + 7u;
                const float u = hash01(ls);
                const float v = hash01(ls + 11u);
                const float w = hash01(ls + 23u);
                const float ang = u * 6.2831853f;
                const float rad = tr.crownRadius * (0.28f + 0.72f * v);
                const float elev = tr.crownRadius * ((tr.species == 0) ? (w * 1.45f) : (w * 0.95f - 0.15f));
                const float lyaw = ang + (w - 0.5f) * 1.8f;
                const float lscale = 0.58f + 0.72f * hash01(ls + 47u);
                const Vec3 lcol = speciesColor(tr.species, ls);
                outBoxes.push_back({{tr.position.x + std::cos(ang) * rad,
                                     tr.position.y + tr.trunkHeight + elev,
                                     tr.position.z + std::sin(ang) * rad},
                                    {lscale * 1.35f, lscale * 0.42f, lscale * 1.05f},
                                    lyaw, lcol, 0.78f, 0.0f, 0.0f, 0.72f,
                                    MaterialType4K::FoliageBark4K, 0.0f});
            }
            for (int fl = 0; fl < 2; ++fl) {
                const uint32_t fs = tr.seed + static_cast<uint32_t>(fl) * 131u + 997u;
                const float leafPhase = hash01(fs);
                const float fallPhase = std::fmod(animTime * 0.22f + leafPhase, 1.0f);
                const float startY = tr.position.y + tr.trunkHeight + tr.crownRadius * 0.4f;
                const float fy = startY - fallPhase * (tr.trunkHeight + tr.crownRadius * 0.4f);
                const float spiralAng = fallPhase * 6.2831853f * 2.0f + leafPhase * 6.2831853f;
                const float driftR = tr.crownRadius * (0.35f + 0.45f * fallPhase);
                const Vec3 fcol = speciesColor(tr.species, fs);
                outBoxes.push_back({{tr.position.x + std::cos(spiralAng) * driftR,
                                     fy,
                                     tr.position.z + std::sin(spiralAng) * driftR},
                                    {0.28f, 0.05f, 0.20f}, spiralAng, fcol,
                                    0.72f, 0.0f, 0.0f, 0.85f,
                                    MaterialType4K::FoliageBark4K, 0.0f});
            }
        }
    }     }
}
        }
    
void DriveVerseGame::computeCameraMatrices(
    float aspect, Mat4& outView, Mat4& outProj, Vec3& outCamPos) const {
    const bool drivingChase = player_.activeVehicleIndex >= 0 &&
                              player_.cameraMode == CameraMode::ThirdPersonChase;
    float yaw = player_.yawRad + (drivingChase ? 0.0f : player_.cameraYawOffset);
    if (player_.cameraMode == CameraMode::FirstPersonCockpit) {
        if (player_.activeVehicleIndex >= 0) { const VehicleInstance& vehicle = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)]; const VehicleSpec& spec = catalog_[static_cast<size_t>(vehicle.specIndex)]; yaw = vehicle.yawRad + player_.cameraYawOffset; outCamPos = vehicle.position + Vec3{std::sin(vehicle.yawRad) * (spec.dimensions.z * 0.14f), spec.dimensions.y * 0.78f, std::cos(vehicle.yawRad) * (spec.dimensions.z * 0.14f)}; } else { outCamPos = player_.position + Vec3{0.0f, 1.58f, 0.0f}; }
        const float cp = std::cos(player_.cameraPitchRad); Vec3 fwd{std::sin(yaw) * cp, -std::sin(player_.cameraPitchRad), std::cos(yaw) * cp}; Vec3 target = outCamPos + fwd;
        outView = Mat4::lookAt(outCamPos, target, {0.0f, 1.0f, 0.0f});
    } else if (player_.cameraMode == CameraMode::BusPassengerSeat && player_.activeVehicleIndex >= 0) { const VehicleInstance& vehicle = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)]; const VehicleSpec& spec = catalog_[static_cast<size_t>(vehicle.specIndex)]; const float cy = std::cos(vehicle.yawRad); const float sy = std::sin(vehicle.yawRad); const Vec3 localOffset{-0.78f, spec.dimensions.y * 0.64f, 0.55f}; outCamPos = vehicle.position + Vec3{localOffset.x * cy + localOffset.z * sy, localOffset.y, -localOffset.x * sy + localOffset.z * cy}; yaw = vehicle.yawRad + player_.cameraYawOffset; const float cp = std::cos(player_.cameraPitchRad); Vec3 fwd{std::sin(yaw) * cp, -std::sin(player_.cameraPitchRad), std::cos(yaw) * cp}; Vec3 target = outCamPos + fwd; outView = Mat4::lookAt(outCamPos, target, {0.0f, 1.0f, 0.0f}); } else if (drivingChase) {
        const VehicleInstance& vehicle =
            vehicles_[static_cast<size_t>(player_.activeVehicleIndex)];
        const VehicleSpec& spec = catalog_[static_cast<size_t>(vehicle.specIndex)]; const float dist = std::max(6.8f, spec.dimensions.z * 1.32f);
        const float height = std::max(2.5f, spec.dimensions.y * 1.42f); const float cyaw = vehicle.yawRad + player_.cameraYawOffset; const float pitchDelta = player_.cameraPitchRad - 0.25f; const float cp = std::cos(pitchDelta);
        const Vec3 desired{
            vehicle.position.x - std::sin(cyaw) * dist * cp,
            std::max(vehicle.position.y + height + std::sin(pitchDelta) * dist * 0.45f, worldGroundHeight({vehicle.position.x - std::sin(cyaw) * dist * cp, 0.0f, vehicle.position.z - std::cos(cyaw) * dist * cp}) + 0.90f),
            vehicle.position.z - std::cos(cyaw) * dist * cp
        };
        outCamPos = chaseCameraInitialized_ ? chaseCameraPosition_ : desired;
        const Vec3 target = vehicle.position + Vec3{0.0f, spec.dimensions.y * 0.62f, 0.0f};
        outView = Mat4::lookAt(outCamPos, target, {0.0f, 1.0f, 0.0f});
    } else {
        const bool activeVehicle = player_.activeVehicleIndex >= 0; const float pitch = clampf(player_.cameraPitchRad, -0.15f, 1.05f); float dist = 4.6f; Vec3 target = player_.position + Vec3{0.0f, 1.35f, 0.0f}; if (activeVehicle) { const VehicleInstance& vehicle = vehicles_[static_cast<size_t>(player_.activeVehicleIndex)]; const VehicleSpec& spec = catalog_[static_cast<size_t>(vehicle.specIndex)]; yaw = vehicle.yawRad + player_.cameraYawOffset; dist = std::max(7.2f, spec.dimensions.z * 1.72f); target = vehicle.position + Vec3{0.0f, spec.dimensions.y * 0.60f, 0.0f}; }
        const float cp = std::cos(pitch);
        outCamPos = target + Vec3{-std::sin(yaw) * cp * dist, std::sin(pitch) * dist + 1.1f, -std::cos(yaw) * cp * dist}; outCamPos.y = std::max(outCamPos.y, worldGroundHeight(outCamPos) + 0.85f);
        
        outView = Mat4::lookAt(outCamPos, target, {0.0f, 1.0f, 0.0f});
    }
    outProj = Mat4::perspective(60.0f * (kPi / 180.0f), aspect, 0.25f, 620.0f);
}

size_t DriveVerseGame::totalDynamicEntities() const {
    // 33 vehicles + 24 NPCs + 11 football actors + 1 ball + 7 train cars + 1 player + 18 traffic/world dynamic slots
    return vehicles_.size() + npcs_.size() + football_.actors.size() + 1 +
           static_cast<size_t>(train_.coachCount + 1) + 1;
}

size_t DriveVerseGame::totalStockHistoryDataPoints() const {
    size_t total = 0;
    for (const auto& t : stockMarket_) {
        total += t.tenYearDailyHistory.size();
    }
    return total;
}

}  // namespace driveverse
