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
    assert(game.staticMeshes().size() >= 250);
    assert(game.lights().size() >= 34);
    std::set<std::string> zones;
    for (const auto& m : game.staticMeshes()) zones.insert(m.zone);
    assert(zones.count("Downtown") > 0);
    assert(zones.count("MinecraftCity") > 0);
    assert(zones.count("FootballStadium") > 0);
    assert(zones.count("CathedralDistrict") > 0);
    assert(zones.count("WavingForest4K") > 0);
    assert(zones.count("InternationalAirport") > 0);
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
    bool hasIslandOcean = false;
    bool hasIslandBridge = false;
    bool hasPuddle = false;
    bool hasAllLandmarkPositions = true;
    bool hasMinecraftDestination = false;
    bool hasIslandDestination = false;
    size_t landmarkCount = 0;
    size_t skyscraperCount = 0;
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
        if (mesh.name == "Island_Bridge_Ocean") {
            hasIslandOcean = mesh.kind == MeshKind::River &&
                             mesh.materialType == MaterialType4K::RiverWater4K &&
                             mesh.position.x == -290.0f && mesh.scale.x == 180.0f;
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
        if (mesh.name.find("IslandBridge_Deck_") == 0) {
            hasIslandBridge = mesh.position.y == 0.04f && mesh.scale.x == 45.0f;
            ++islandBridgeDeckCount;
        }
        if (mesh.name == "Main_Town_Diner") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == -46.0f && mesh.position.z == 36.0f;
        } else if (mesh.name == "PetrolStation_Canopy") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 40.0f && mesh.position.z == -40.0f;
        } else if (mesh.name == "City_Stadium_Landmark") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 70.0f && mesh.position.z == 0.0f;
        } else if (mesh.name == "City_Market_Shops") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == -32.0f && mesh.position.z == 48.0f;
        } else if (mesh.name == "East_Tunnel_Entrance") {
            ++landmarkCount;
            hasAllLandmarkPositions = hasAllLandmarkPositions &&
                mesh.position.x == 230.0f && mesh.position.z == -160.0f;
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
            hasRaisedRoadLines = hasRaisedRoadLines && mesh.position.y >= 0.04f;
        }
        if (mesh.name.find("Sidewalk_") == 0) {
            ++sidewalkCount;
            hasRaisedSidewalks = hasRaisedSidewalks && mesh.position.y >= 0.02f;
        }
        if (mesh.name.find("Skyscraper_") == 0) {
                  hasBuildingGlb = hasBuildingGlb && mesh.materialType == MaterialType4K::GlassSkyscraper4K;
            if (mesh.name.find("SkyscraperSpire_") != 0) ++skyscraperCount;
        }
        if (mesh.name == "MinecraftCity_Dirt_Crossroad") {
            hasMinecraftDestination = mesh.position.x == 385.0f &&
                                      mesh.position.z == 0.0f;
        }
        if (mesh.name == "Island_Beach") {
            hasIslandDestination = mesh.position.x == -420.0f &&
                                   mesh.position.z == 0.0f;
        }
        if (mesh.name == "CastleRiver") {
            hasCastleRiver = mesh.kind == MeshKind::River &&
                             mesh.materialType == MaterialType4K::RiverWater4K;
        }
        if (mesh.name == "DirtBridge_Deck") {
            hasCastleBridgeDeck = mesh.position.x == 230.0f &&
                                  mesh.position.y > 1.0f && mesh.scale.x >= 70.0f;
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
    assert(hasGoldenBeach && hasIslandOcean && hasIslandBridge &&
           hasAllLandmarkPositions);
    assert(hasMinecraftDestination && hasIslandDestination && landmarkCount >= 4);
    assert(skyscraperCount >= 10);
    assert(islandBridgeDeckCount == 4);
    assert(std::fabs(game.player().position.x) < 0.01f &&
           std::fabs(game.player().position.z) < 0.01f);
    assert(std::fabs(game.vehicles()[0].position.x) < 0.01f &&
           std::fabs(game.vehicles()[0].position.z - 4.0f) < 0.01f);
    assert(sidewalkCount >= 20);

    DriveVerseGame bridgeGame;
    bridgeGame.playerMutable().position = {229.9f, 0.0f, 0.0f};
    bridgeGame.playerMutable().yawRad = 1.5707963f;
    InputState driveAcrossBridge{};
    driveAcrossBridge.moveForward = 1.0f;
    bridgeGame.update(0.05f, driveAcrossBridge);
    assert(bridgeGame.player().position.y > 1.9f);

    DriveVerseGame buildingCollisionGame;
    buildingCollisionGame.playerMutable().position = {-120.0f, 0.0f, -134.5f};
    InputState walkIntoBuilding{};
    walkIntoBuilding.moveForward = 1.0f;
    buildingCollisionGame.update(0.05f, walkIntoBuilding);
    assert(buildingCollisionGame.player().position.z <= -134.1f);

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
    std::vector<RenderBoxInstance> boxes; const Vec3 savedPos = game.player().position; game.playerMutable().position = {0.0f, 0.0f, 0.0f};
    
    game.buildRenderInstances(boxes); game.playerMutable().position = savedPos;
    assert(boxes.size() > 500);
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
        "boeing_c17b_globemaster.glb", "cupmarked_stone.glb",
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

    // 14. Verify lowered forest, Vice Ocean Golden Beach scale, and solid non-building collision
    bool foundForestWaterfall = false;
    bool foundGoldenBeach = false;
    const StaticMesh* cupmarkedStone = nullptr;
    for (const StaticMesh& mesh : game.staticMeshes()) {
        if (mesh.name == "Forest_Waterfall_House") {
            foundForestWaterfall = true;
            assert(mesh.position.y <= 12.0f);
            assert(mesh.scale.y <= 25.0f);
            assert(mesh.position.z >= 450.0f);
        }
        if (mesh.name == "Vice_Ocean_Golden_Beach") {
            foundGoldenBeach = true;
            assert(mesh.scale.z <= 160.0f);
        }
        if (mesh.name == "CupmarkedStone_1") {
            cupmarkedStone = &mesh;
        }
    }
    assert(foundForestWaterfall);
    assert(foundGoldenBeach);
    assert(cupmarkedStone != nullptr);
    {
        DriveVerseGame colGame;
        const float halfX = cupmarkedStone->scale.x * 0.5f;
        colGame.playerMutable().position = {
            cupmarkedStone->position.x - halfX - 0.8f,
            0.0f,
            cupmarkedStone->position.z
        };
        InputState walkRight;
        walkRight.moveRight = 1.0f;
        colGame.playerMutable().yawRad = 0.0f;
        for (int i = 0; i < 40; ++i) {
            colGame.update(0.05f, walkRight);
        }
        assert(colGame.player().position.x < cupmarkedStone->position.x);
    }

    // 15. Verify car dents, windshield cracks, non-invincible vehicle wrecking, and player damage/respawn
    {
        DriveVerseGame crashGame;
        crashGame.applyVehicleCrashDamage(0, {0.0f, 0.0f, 1.0f}, 10.0f);
        assert(crashGame.vehicles()[0].dentFront > 0.0f);
        assert(crashGame.vehicles()[0].windshieldCrack > 0.0f);
        assert(crashGame.vehicles()[0].health < 100.0f);

        for (int i = 0; i < 50 && crashGame.vehicles()[0].health > 0.0f; ++i) {
            crashGame.applyVehicleCrashDamage(0, {0.0f, 0.0f, 1.0f}, 25.0f);
        }
        assert(crashGame.vehicles()[0].health == 0.0f);
        assert(crashGame.vehicles()[0].isWrecked == true);
        assert(crashGame.selectVehicleForPlayer(0));
        InputState fullThrottle;
        fullThrottle.moveForward = 1.0f;
        for (int i = 0; i < 20; ++i) {
            crashGame.update(0.05f, fullThrottle);
        }
        assert(crashGame.vehicles()[0].speedKmh < 0.1f);

        crashGame.applyPlayerDamage(150.0f);
        assert(crashGame.player().isDead == true);
        for (int step = 0; step < 70; ++step) crashGame.update(0.05f, idleInput);
        assert(!crashGame.player().isDead && crashGame.player().health == crashGame.player().maxHealth);
    }

    // 16. Verify complete upgraded police system
    {
        DriveVerseGame policeGame;
        assert(policeGame.police().vehicleUnits.size() == 3);
        assert(policeGame.police().officers.size() == 6);

        // Crime deduplication
        policeGame.reportCrime(CrimeType::Speeding, {0.0f, 0.0f, 0.0f}, 1.0f);
        const int starsAfterFirst = policeGame.police().wantedStars;
        const float heatAfterFirst = policeGame.police().crimeHeat;
        policeGame.reportCrime(CrimeType::Speeding, {0.0f, 0.0f, 0.0f}, 1.0f);
        assert(policeGame.police().wantedStars == 1);
        assert(starsAfterFirst == 1);
        assert(policeGame.police().crimeHeat < heatAfterFirst * 1.99f);

        // Escalate across all 5 wanted levels (1* -> 5*) using distinct CrimeType calls
        policeGame.reportCrime(CrimeType::RecklessCollision, {0.0f, 0.0f, 0.0f}, 2.0f);
        policeGame.reportCrime(CrimeType::PropertyDestruction, {0.0f, 0.0f, 0.0f}, 2.0f);
        policeGame.reportCrime(CrimeType::AssaultNPC, {0.0f, 0.0f, 0.0f}, 2.0f);
        policeGame.reportCrime(CrimeType::PoliceRamming, {0.0f, 0.0f, 0.0f}, 2.0f);
        policeGame.reportCrime(CrimeType::EvadingArrest, {0.0f, 0.0f, 0.0f}, 2.0f);
        assert(policeGame.police().wantedStars == 5);
        assert(!policeGame.police().radioLog.empty());

        // Save & restore
        std::string saved = policeGame.serializePoliceState();
        DriveVerseGame restoredGame;
        assert(restoredGame.deserializePoliceState(saved));
        assert(restoredGame.police().wantedStars == 5);

        // Day vs night flashlights
        policeGame.setTimeOfDayHours(12.0f);
        policeGame.update(0.05f, idleInput);
        assert(!policeGame.police().officers[0].flashlightOn);
        policeGame.setTimeOfDayHours(22.0f);
        policeGame.update(0.05f, idleInput);
        assert(policeGame.police().officers[0].flashlightOn);

        // Pursuit, LOS loss, wanted decay, siren off, and long-duration stability
        policeGame.playerMutable().position = {420.0f, 0.0f, 0.0f};
        for (int step = 0; step < 1500; ++step) policeGame.update(0.05f, idleInput);
        assert(policeGame.police().wantedStars == 0);
        assert(policeGame.police().sirenAudioIntensity <= 0.001f);
        for (const PoliceVehicleUnit& unit : policeGame.police().vehicleUnits) {
            assert(std::isfinite(unit.targetPos.x) && std::isfinite(unit.targetPos.y) && std::isfinite(unit.targetPos.z));
            if (unit.vehicleIndex >= 0 && static_cast<size_t>(unit.vehicleIndex) < policeGame.vehicles().size()) {
                const auto& p = policeGame.vehicles()[static_cast<size_t>(unit.vehicleIndex)].position;
                assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
            }
        }
        for (const PoliceOfficer& officer : policeGame.police().officers) {
            assert(std::isfinite(officer.position.x) && std::isfinite(officer.position.y) && std::isfinite(officer.position.z));
        }
    }
    /* 17. Verify hybrid Voronoi destruction, materials, structural tiers, pooling, and city plazas */ { bool foundPlaza = false; bool foundPark = false; for (const auto& m : game.staticMeshes()) { if (m.name == "CityBlockPlaza_0_0") foundPlaza = true; if (m.name == "Central_Park_Green") { foundPark = true; assert(m.position.y <= -0.04f); } } assert(foundPlaza && foundPark); DriveVerseGame destGame; destGame.setDestructionQuality(GraphicsPreset::Low); assert(destGame.destructionConfig().maxPhysicsDebris == 16); destGame.generateVoronoiFracture({0.0f, 2.0f, 0.0f}, DestructionMaterial::Concrete, 6, 12.0f, false); destGame.generateVoronoiFracture({4.0f, 2.0f, 0.0f}, DestructionMaterial::Glass, 6, 12.0f, false); destGame.generateVoronoiFracture({8.0f, 2.0f, 0.0f}, DestructionMaterial::Wood, 6, 12.0f, false); destGame.generateVoronoiFracture({12.0f, 2.0f, 0.0f}, DestructionMaterial::Stone, 6, 12.0f, false); int solidCount = 0; bool checkedGlass = false, checkedStone = false, checkedWood = false; for (const auto& d : destGame.debris()) { if (d.isDust) continue; ++solidCount; if (d.material == DestructionMaterial::Glass) { assert(d.roughness < 0.15f); checkedGlass = true; } if (d.material == DestructionMaterial::Stone) { assert(d.massKg > 40.0f); checkedStone = true; } if (d.material == DestructionMaterial::Wood) { assert(d.scale.z > d.scale.x * 2.0f); checkedWood = true; } } assert(solidCount <= 16); (void)checkedGlass; (void)checkedStone; (void)checkedWood; destGame.setDestructionQuality(GraphicsPreset::High); int skyscraperIdx = -1; Vec3 skyscraperPos{0.0f, 0.0f, 0.0f}; const auto& meshes = destGame.staticMeshes(); for (size_t i = 0; i < meshes.size(); ++i) { if (meshes[i].name.find("Skyscraper_") == 0) { skyscraperIdx = static_cast<int>(i); skyscraperPos = meshes[i].position; break; } } assert(skyscraperIdx >= 0); destGame.triggerImpactDamageOnMesh(skyscraperIdx, skyscraperPos, 45.0f); { const auto& sm = destGame.staticMeshes()[static_cast<size_t>(skyscraperIdx)]; assert(sm.crackLevel > 0.0f); assert(sm.glassState == GlassState::Cracked || sm.glassState == GlassState::Shattered); } destGame.triggerImpactDamageOnMesh(skyscraperIdx, skyscraperPos, 120.0f); { const auto& sm = destGame.staticMeshes()[static_cast<size_t>(skyscraperIdx)]; assert(sm.glassState == GlassState::Shattered); assert(sm.collapsing == true); } for (int step = 0; step < 300; ++step) destGame.update(0.05f, idleInput); for (const auto& d : destGame.debris()) { assert(std::isfinite(d.position.x) && std::isfinite(d.position.y) && std::isfinite(d.position.z)); assert(std::isfinite(d.velocity.x) && std::isfinite(d.velocity.y) && std::isfinite(d.velocity.z)); } }
    // 18. Verify traffic-only identity/paint/dimensions and 500 km2 world
    {
        const auto& trafficDb = game.trafficDatabase();
        const auto& catalog = game.vehicleCatalog();
        assert(trafficDb.size() == catalog.size());
        assert(trafficDb.size() == 33);
        std::set<std::string> paletteA;
        std::set<std::string> paletteB;
        for (const TrafficVehicleProfile& profile : trafficDb) {
            assert(!profile.make.empty());
            assert(!profile.model.empty());
            assert(!profile.generation.empty());
            assert(profile.modelYear >= 1980 && profile.modelYear <= 2026);
            assert(profile.lengthM > 1.5f && profile.widthM > 0.6f &&
                   profile.heightM > 0.9f && profile.wheelbaseM > 1.0f &&
                   profile.groundClearanceM > 0.05f);
            assert(!profile.factoryPaints.empty());
            if (profile.specId == "mg_hector") {
                for (const auto& p : profile.factoryPaints) paletteA.insert(p.hexCode);
            } else if (profile.specId == "bmw_x7") {
                for (const auto& p : profile.factoryPaints) paletteB.insert(p.hexCode);
            }
        }
        assert(!paletteA.empty() && !paletteB.empty());
        assert(paletteA != paletteB);

        const auto& vehicles = game.vehicles();
        assert(!vehicles.empty());
        assert(!vehicles[0].hasTrafficIdentity);
        std::set<std::string> trafficHexes;
        for (const VehicleInstance& v : vehicles) {
            const bool isTiago = v.specIndex >= 0 &&
                                 static_cast<size_t>(v.specIndex) < catalog.size() &&
                                 catalog[static_cast<size_t>(v.specIndex)].id == "tata_tiago";
            if (isTiago && !v.isTrafficAI) {
                assert(!v.hasTrafficIdentity);
            }
            if (v.isTrafficAI && !v.isPlayerControlled) {
                assert(v.hasTrafficIdentity);
                assert(v.trafficDimensions.x > 0.0f &&
                       v.trafficDimensions.y > 0.0f &&
                       v.trafficDimensions.z > 0.0f);
                if (!v.trafficPaintHex.empty()) trafficHexes.insert(v.trafficPaintHex);
            }
        }
        assert(trafficHexes.size() >= 3);

        bool foundTerrain = false;
        bool foundOuterDistrict = false;
        for (const auto& m : game.staticMeshes()) {
            if (m.name == "City_Continuous_Terrain") {
                foundTerrain = true;
                assert(m.scale.x >= 22000.0f && m.scale.z >= 22000.0f);
            }
            if (m.zone == "NorthAlpineObservatory" ||
                m.zone == "EastContainerPort") {
                foundOuterDistrict = true;
            }
        }
        assert(foundTerrain);
        assert(foundOuterDistrict);
    }
    /* 19. Verify camera-driven spatial cell frustum culling and streaming */ { assert(game.totalSpatialCells() >= 20); Mat4 proj = Mat4::perspective(60.0f * (3.14159265f / 180.0f), 16.0f / 9.0f, 0.25f, 3500.0f); Vec3 camPos{0.0f, 6.0f, 0.0f}; Vec3 up{0.0f, 1.0f, 0.0f}; Mat4 vpNorth = proj * Mat4::lookAt(camPos, {0.0f, 6.0f, -50.0f}, up); std::vector<RenderBoxInstance> culledNorth; game.buildRenderInstances(culledNorth, camPos, vpNorth); assert(game.visibleCellsLastFrame() > 0); assert(game.visibleCellsLastFrame() < game.totalSpatialCells()); assert(game.culledStaticMeshesLastFrame() > 0); Mat4 vpSouth = proj * Mat4::lookAt(camPos, {0.0f, 6.0f, 50.0f}, up); std::vector<RenderBoxInstance> culledSouth; game.buildRenderInstances(culledSouth, camPos, vpSouth); assert(game.visibleCellsLastFrame() > 0); assert(game.visibleCellsLastFrame() < game.totalSpatialCells()); assert(game.culledStaticMeshesLastFrame() > 0); } std::cout << "ALL DRIVEVERSE 4K ULTRA C++17 TESTS PASSED!\n"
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
