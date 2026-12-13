#include "../app/src/main/cpp/driveverse_game.h"
#include "../app/src/main/cpp/glb_asset_loader.h"

#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

int main() {
    using namespace driveverse;

    DriveVerseGame game;

    // 1. Verify 4K Ultra Graphics Config defaults
    assert(game.graphicsConfig().preset == GraphicsPreset::Ultra4K);
    assert(game.graphicsConfig().textureResolution == 4096);
    assert(game.graphicsConfig().shadowMapResolution == 4096);
    assert(game.graphicsConfig().msaaSamples == 4);
    assert(game.graphicsConfig().maxAnisotropy >= 16.0f);
    assert(game.graphicsConfig().clearcoatEnabled);
    assert(game.graphicsConfig().proceduralMicroNormals4K);

    // 2. Verify all 33 active vehicles & confirm excluded cars are absent
    assert(game.vehicleCatalog().size() == 33);
    assert(game.vehicles().size() == 33);
    for (const auto& spec : game.vehicleCatalog()) {
        assert(spec.id.find("alfa") == std::string::npos);
        assert(spec.id.find("lotus") == std::string::npos);
        assert(spec.id.find("byd") == std::string::npos);
        assert(spec.id.find("fortuner") == std::string::npos);
        assert(spec.id.find("ciaz") == std::string::npos);
        assert(spec.assetFile.size() >= 4);
        assert(spec.assetFile.substr(spec.assetFile.size() - 4) == ".glb");
        std::ifstream modelFile("app/src/main/assets/" + spec.assetFile, std::ios::binary);
        uint8_t header[12]{};
        assert(modelFile.read(reinterpret_cast<char*>(header), sizeof(header)));
        assert(GlbAssetLoader::inspectBuffer(spec.assetFile, header, sizeof(header)).validGlb);
    }

    // 3. Verify world scale: 323+ static meshes, 34+ lights, Minecraft City, Stadium, Forest, Airport
    assert(game.staticMeshes().size() >= 323);
    assert(game.lights().size() >= 34);
    std::set<std::string> zones;
    for (const auto& m : game.staticMeshes()) zones.insert(m.zone);
    assert(zones.count("Downtown") > 0);
    assert(zones.count("MinecraftCity") > 0);
    assert(zones.count("FootballStadium") > 0);
    assert(zones.count("CathedralDistrict") > 0);
    assert(zones.count("WavingForest4K") > 0);
    assert(zones.count("InternationalAirport") > 0);
    assert(zones.count("NorthBridge") > 0);
    assert(zones.count("PetrolStation") > 0);
    bool hasContinuousTerrain = false;
    bool hasWetAvenues = true;
    bool hasRaisedRoadLines = true;
    bool hasRaisedSidewalks = true;
    bool hasBuildingGlb = true;
    bool hasCastleRiver = false;
    bool hasCastleBridgeDeck = false;
    bool hasBridgeRamp = false;
    bool hasGoldenBeach = false;
    bool hasNorthOcean = false;
    bool hasIslandOcean = false;
    bool hasIslandBridge = false;
    bool hasPuddle = false;
    bool hasAllLandmarkPositions = true;
    bool hasMinecraftDestination = false;
    bool hasIslandDestination = false;
    size_t landmarkCount = 0;
    size_t skyscraperCount = 0;
    size_t northBridgeDeckCount = 0;
    size_t islandBridgeDeckCount = 0;
    size_t sidewalkCount = 0;
    for (const StaticMesh& mesh : game.staticMeshes()) {
        if (mesh.name == "City_Continuous_Terrain") {
            hasContinuousTerrain = mesh.kind == MeshKind::Ground &&
                                   mesh.position.y == -0.85f && mesh.scale.y == 1.60f &&
                                   mesh.albedo.x < 0.15f && mesh.albedo.y < 0.16f &&
                                   mesh.scale.x >= 3000.0f && mesh.scale.z >= 3000.0f;
        }
        if (mesh.name == "Vice_Ocean_Golden_Beach") {
            hasGoldenBeach = mesh.kind == MeshKind::Sand &&
                             mesh.materialType == MaterialType4K::Sand4K &&
                             mesh.position.x == 0.0f && mesh.position.y == -0.10f &&
                             mesh.position.z == 320.0f && mesh.albedo.x > mesh.albedo.z;
        }
        if (mesh.name == "NorthBridge_Ocean") {
            hasNorthOcean = mesh.kind == MeshKind::River &&
                            mesh.materialType == MaterialType4K::RiverWater4K &&
                            mesh.scale.y > 0.0f && mesh.scale.z >= 1000.0f;
        }
        if (mesh.name == "Island_Bridge_Ocean") {
            hasIslandOcean = mesh.kind == MeshKind::River &&
                             mesh.materialType == MaterialType4K::RiverWater4K &&
                             mesh.position.x == -375.0f && mesh.scale.x == 360.0f;
        }
        if (mesh.name.find("Avenue_") == 0) {
            hasWetAvenues = hasWetAvenues && mesh.roughness == 0.24f &&
                            mesh.metallic == 0.38f;
        }
        if (mesh.name.find("RoadPuddle_") == 0) {
            hasPuddle = mesh.roughness <= 0.08f && mesh.metallic >= 0.5f;
        }
        if (mesh.name.find("NorthBridge_Deck_") == 0 ||
            mesh.name.find("IslandBridge_Deck_") == 0 ||
            mesh.name == "East_Tunnel_Road" ||
            mesh.name == "New_Street_Boulevard" ||
            mesh.name == "Vice_Beachfront_Promenade" ||
            mesh.name == "NY_Boulevard_Strip" ||
            mesh.name == "SouthTunnel_Road") {
            hasWetAvenues = hasWetAvenues && mesh.roughness == 0.24f &&
                            mesh.metallic == 0.38f;
        }
        if (mesh.name.find("NorthBridge_Deck_") == 0) ++northBridgeDeckCount;
        if (mesh.name.find("IslandBridge_Deck_") == 0) {
            hasIslandBridge = mesh.position.y == 0.04f && mesh.scale.x == 50.0f;
            ++islandBridgeDeckCount;
        }
        if (mesh.name == "Main_Town_Diner") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == -18.0f && mesh.position.z == 35.0f;
        } else if (mesh.name == "PetrolStation_Canopy") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 31.8f && mesh.position.z == -31.2f;
        } else if (mesh.name == "City_Stadium_Landmark") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 70.0f && mesh.position.z == 0.0f;
        } else if (mesh.name == "City_Market_Shops") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == -70.0f && mesh.position.z == 0.0f;
        } else if (mesh.name == "East_Tunnel_Entrance") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 195.0f && mesh.position.z == 0.0f;
        } else if (mesh.name == "New_Street_Boulevard") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 355.0f && mesh.position.z == 0.0f;
        } else if (mesh.name == "Vice_Beachfront_Promenade") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 0.0f && mesh.position.z == 225.0f;
        }
        if (mesh.name.find("YellowLine_") == 0) {
            hasRaisedRoadLines = hasRaisedRoadLines && mesh.position.y == 0.04f;
        }
        if (mesh.name.find("Sidewalk_") == 0) {
            ++sidewalkCount;
            hasRaisedSidewalks = hasRaisedSidewalks && mesh.position.y == 0.02f;
        }
        if (mesh.name.find("Skyscraper_") == 0) {
            hasBuildingGlb = hasBuildingGlb && mesh.assetModelInstance &&
                             mesh.assetFile == "ny_blvd_city.glb";
            if (mesh.name.find("SkyscraperSpire_") != 0) ++skyscraperCount;
        }
        if (mesh.name == "MinecraftCity_Model") {
            hasMinecraftDestination = mesh.position.x == 0.0f &&
                                      mesh.position.z == -1220.0f;
        }
        if (mesh.name == "Island_Beach") {
            hasIslandDestination = mesh.position.x == -525.0f &&
                                   mesh.position.z == 0.0f;
        }
        if (mesh.name == "CastleRiver") {
            hasCastleRiver = mesh.kind == MeshKind::River &&
                             mesh.materialType == MaterialType4K::RiverWater4K;
        }
        if (mesh.name == "DirtBridge_Deck") {
            hasCastleBridgeDeck = mesh.position.x == 125.0f &&
                                  mesh.position.y > 1.0f && mesh.scale.x >= 80.0f;
        }
        if (mesh.name == "DirtBridge_WestRamp_1") {
            hasBridgeRamp = mesh.position.y < 0.2f && mesh.scale.x < 3.0f;
        }
    }
    assert(hasContinuousTerrain);
    assert(hasWetAvenues);
    assert(hasPuddle);
    assert(hasRaisedRoadLines);
    assert(hasRaisedSidewalks);
    assert(hasBuildingGlb);
    assert(hasCastleRiver && hasCastleBridgeDeck && hasBridgeRamp);
    assert(hasGoldenBeach && hasNorthOcean && hasIslandOcean && hasIslandBridge &&
           hasAllLandmarkPositions);
    assert(hasMinecraftDestination && hasIslandDestination && landmarkCount == 7);
    assert(skyscraperCount >= 25);
    assert(northBridgeDeckCount == 20 && islandBridgeDeckCount == 6);
    assert(std::fabs(game.player().position.x) < 0.01f &&
           std::fabs(game.player().position.z) < 0.01f);
    assert(std::fabs(game.vehicles()[0].position.x) < 0.01f &&
           std::fabs(game.vehicles()[0].position.z - 4.0f) < 0.01f);
    assert(sidewalkCount >= 20);

    DriveVerseGame bridgeGame;
    bridgeGame.playerMutable().position = {79.9f, 0.0f, 0.0f};
    bridgeGame.playerMutable().yawRad = 1.5707963f;
    InputState driveAcrossBridge{};
    driveAcrossBridge.moveForward = 1.0f;
    bridgeGame.update(0.05f, driveAcrossBridge);
    assert(bridgeGame.player().position.y > 1.9f);

    DriveVerseGame buildingCollisionGame;
    buildingCollisionGame.playerMutable().position = {38.0f, 0.0f, 24.9f};
    InputState walkIntoBuilding{};
    walkIntoBuilding.moveForward = 1.0f;
    buildingCollisionGame.update(0.05f, walkIntoBuilding);
    assert(buildingCollisionGame.player().position.z <= 24.9f);

    // 4. Verify 130,000+ 10-year stock market data points + buy/sell trading
    assert(game.totalStockHistoryDataPoints() >= 130000);
    double cashBefore = game.economy().cashInr;
    assert(game.buyStock(0, 10));
    assert(game.economy().cashInr < cashBefore);
    assert(game.sellStock(0, 10));

    // 5. Verify 2-Bone Analytical Hand-IK door opening on Tata Tiago
    game.playerMutable().position = {17.3f, 0.0f, 11.8f};
    assert(game.triggerNearestDoorHandIK());
    int tiagoVehIdx = game.player().handIK.targetVehicleIndex;
    int tiagoDoorIdx = game.player().handIK.targetDoorIndex;
    assert(tiagoVehIdx >= 0);

    InputState idleInput{};
    for (int step = 0; step < 180; ++step) {
        game.update(0.016f, idleInput);
    }
    assert(game.vehicles()[static_cast<size_t>(tiagoVehIdx)].doors[static_cast<size_t>(tiagoDoorIdx)].openAmount > 0.95f);

    // 6. Verify real-life top speed limit & automatic gear-shift speed dip
    game.playerMutable().position = game.vehicles()[0].position;
    assert(game.enterOrExitNearestVehicle());
    InputState fullGas{};
    fullGas.moveForward = 1.0f;
    bool sawShiftDip = false;
    float maxSpeedObserved = 0.0f;
    for (int step = 0; step < 2400; ++step) {
        game.update(0.02f, fullGas);
        const auto& v = game.vehicles()[0];
        if (v.inShiftDip && v.lastShiftSpeedDropKmh > 0.1f) {
            sawShiftDip = true;
        }
        if (v.speedKmh > maxSpeedObserved) maxSpeedObserved = v.speedKmh;
    }
    assert(sawShiftDip);
    assert(maxSpeedObserved <= 350.01f);
    assert(maxSpeedObserved > 320.0f);

    // 7. Verify the red brake/reverse input brakes to a stop, then drives backward.
    InputState reverseInput{};
    reverseInput.moveForward = -1.0f;
    for (int step = 0; step < 1200 &&
         !(game.vehicles()[0].isReversing && game.vehicles()[0].speedKmh > 0.1f); ++step) {
        game.update(0.02f, reverseInput);
    }
    assert(game.vehicles()[0].isReversing);
    const VehicleInstance& reversingVehicle = game.vehicles()[0];
    const Vec3 reverseStart = reversingVehicle.position;
    const float reverseYaw = reversingVehicle.yawRad;
    for (int step = 0; step < 100; ++step) game.update(0.02f, reverseInput);
    const Vec3 reverseDisplacement = game.vehicles()[0].position - reverseStart;
    const Vec3 backward{ -std::sin(reverseYaw), 0.0f, -std::cos(reverseYaw) };
    assert(dot(reverseDisplacement, backward) > 0.1f);

    // 8. Verify Morning Petrol Tanker auto-refill at 06:00 AM, RTO registration, Bank Loan
    game.setTimeOfDayHours(6.05f);
    game.update(0.016f, idleInput);
    assert(game.petrolStation().tankerArrivedToday);
    assert(game.registerVehicleAtRTO(0));
    const double cashAfterRegistration = game.economy().cashInr;
    assert(!game.registerVehicleAtRTO(0));
    assert(game.economy().cashInr == cashAfterRegistration);
    assert(game.takeBankLoan(500000.0));

    // 9. Verify garage selection enters any catalog vehicle and hands control over cleanly.
    assert(game.selectVehicleForPlayer(32));
    assert(game.player().activeVehicleIndex == 32);
    assert(game.vehicles()[32].isPlayerControlled);
    assert(!game.vehicles()[0].isPlayerControlled);
    assert(game.selectVehicleForPlayer(0));

    // 10. Verify the driving chase camera starts behind the car and smoothly follows.
    DriveVerseGame chaseGame;
    assert(chaseGame.selectVehicleForPlayer(0));
    VehicleInstance& chaseVehicle = chaseGame.vehiclesMutable()[0];
    chaseVehicle.position = {1000.0f, 0.0f, 1000.0f};
    chaseVehicle.yawRad = 0.6f;
    chaseVehicle.speedKmh = 0.0f;
    chaseGame.playerMutable().position = chaseVehicle.position;
    chaseGame.update(0.016f, idleInput);
    Mat4 chaseView;
    Mat4 chaseProjection;
    Vec3 chasePosition;
    chaseGame.computeCameraMatrices(16.0f / 9.0f, chaseView, chaseProjection, chasePosition);
    const float expectedCameraX = chaseVehicle.position.x - std::sin(chaseVehicle.yawRad) * 6.8f;
    const float expectedCameraZ = chaseVehicle.position.z - std::cos(chaseVehicle.yawRad) * 6.8f;
    assert(std::fabs(chasePosition.x - expectedCameraX) < 0.01f);
    assert(std::fabs(chasePosition.y - 2.45f) < 0.01f);
    assert(std::fabs(chasePosition.z - expectedCameraZ) < 0.01f);
    const float cameraXBeforeFollow = chasePosition.x;
    chaseVehicle.position.x += 10.0f;
    chaseGame.update(0.016f, idleInput);
    chaseGame.computeCameraMatrices(16.0f / 9.0f, chaseView, chaseProjection, chasePosition);
    assert(chasePosition.x > cameraXBeforeFollow);
    assert(chasePosition.x < cameraXBeforeFollow + 10.0f);

    // 11. Verify 4K multi-part render instances (body + cabin + grille + 4 wheels + doors)
    if (game.player().activeVehicleIndex >= 0) {
        assert(game.enterOrExitNearestVehicle());
    }
    std::vector<RenderBoxInstance> boxes;
    game.buildRenderInstances(boxes);
    assert(boxes.size() > 600);
    std::set<std::string> vehicleModelAssets;
    for (const RenderBoxInstance& box : boxes) {
        if (!box.assetFile.empty()) vehicleModelAssets.insert(box.assetFile);
    }
    std::set<std::string> expectedVehicleAssets;
    for (const VehicleSpec& spec : game.vehicleCatalog()) {
        expectedVehicleAssets.insert(spec.assetFile);
    }
    for (const std::string& asset : expectedVehicleAssets) {
        assert(vehicleModelAssets.count(asset) == 1);
    }
    int clearcoatCount = 0;
    for (const auto& b : boxes) {
        if (b.clearcoat > 0.5f) clearcoatCount++;
    }
    assert(clearcoatCount >= 33);

    // 12. Verify mapped world assets use actual GLB instances.
    bool hasCharacterModel = false;
    for (const RenderBoxInstance& box : boxes) {
        if (box.mainCharacter) {
            hasCharacterModel = box.assetFile == "lucia.glb";
        }
    }
    assert(hasCharacterModel);

    const std::set<std::string> expectedWorldAssets = {
        "modern_stadium.glb", "cathedral_mc.glb", "international_airport.glb",
        "boeing_c17b_globemaster.glb", "forest_trees_scene.glb", "cupmarked_stone.glb",
        "football_player.glb", "wap7_indian_locomotive.glb", "ny_blvd_city.glb"
    };
    for (const std::string& asset : expectedWorldAssets) {
        assert(vehicleModelAssets.count(asset) == 1);
        std::ifstream modelFile("app/src/main/assets/" + asset, std::ios::binary);
        uint8_t header[12]{};
        assert(modelFile.read(reinterpret_cast<char*>(header), sizeof(header)));
        assert(GlbAssetLoader::inspectBuffer(asset, header, sizeof(header)).validGlb);
    }
    for (const StaticMesh& mesh : game.staticMeshes()) {
        if (mesh.assetModelInstance) assert(!mesh.assetFile.empty());
    }

    // 13. Verify 4K GLB 2.0 binary container parser
    const std::string jsonStr = "{\"asset\":{\"version\":\"2.0\"},\"images\":[{\"mimeType\":\"image/png\",\"name\":\"4096_albedo\"}]}";
    std::vector<uint8_t> mockGlb;
    auto pushU32 = [&](uint32_t v) {
        mockGlb.push_back(static_cast<uint8_t>(v & 0xFF));
        mockGlb.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        mockGlb.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        mockGlb.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    };
    uint32_t totalLen = 12u + 8u + static_cast<uint32_t>(jsonStr.size());
    pushU32(0x46546C67u);  // glTF
    pushU32(2u);
    pushU32(totalLen);
    pushU32(static_cast<uint32_t>(jsonStr.size()));
    pushU32(0x4E4F534Au);  // JSON
    mockGlb.insert(mockGlb.end(), jsonStr.begin(), jsonStr.end());
    GlbAssetSummary summary = GlbAssetLoader::inspectBuffer("tata_tiago.glb", mockGlb.data(), mockGlb.size());
    assert(summary.validGlb && summary.gltfVersion == 2 && summary.has4KTexturesHint);

    std::cout << "ALL DRIVEVERSE 4K ULTRA C++17 TESTS PASSED!\n"
              << "  Graphics Preset: Ultra4K (" << game.graphicsConfig().textureResolution
              << "x" << game.graphicsConfig().textureResolution << " PBR + "
              << game.graphicsConfig().msaaSamples << "x MSAA + "
              << game.graphicsConfig().maxAnisotropy << "x Aniso)\n"
              << "  Active Vehicles: " << game.vehicles().size() << "\n"
              << "  Static 3D Meshes: " << game.staticMeshes().size() << "\n"
              << "  4K Render Instances/Frame: " << boxes.size() << " (Clearcoat parts: " << clearcoatCount << ")\n"
              << "  10-Year Stock Data Points: " << game.totalStockHistoryDataPoints() << "\n"
              << "  4K GLB 2.0 Parser: Verified\n";
    return 0;
}
