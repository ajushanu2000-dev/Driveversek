# DriveVerse 3D — Complete C++17 + Vulkan 1.1 Android NDK Project

## Included Features
- **33 Active Vehicles** (Supercars, SUVs, MPVs, Pickups, City Cars, Taxis, Laksana SR2 Coach Bus, Kawasaki Ninja ZX-10R, Police Patrols, Ambulance 108 — with Alfa Romeo 33 Stradale & Lotus Elise excluded).
- **Real-Life Speed Limits & Automatic Gearbox Shift Dip** (`stepVehicleTransmission`): 4 to 9 gears per vehicle with realistic upshift torque cut (`0.16s–0.48s`) and natural speed dip.
- **2-Bone Analytical Hand-IK Door Opening** (`solveTwoBoneHandIK` / `stepHandIKDoor`): Articulated shoulder → elbow → hand reach locking onto standard hinged, scissor (Aventador), sliding (Alphard), and coach doors.
- **Full 3D Open World (323+ Static Meshes & 34+ Lights)**: 5×5 City Avenues, 15 Skyscrapers, 24/7 Petrol Station (with 06:00 AM Morning Tanker Auto-Refill), Cafe, RTO Office, Rentals, Taxi/Auto stands, NY Blvd, 1 km North Bridge, **Minecraft Voxel City (16 towers)**, Dirt Bridge + Grand Cathedral, Solid Football Stadium (live 5v5 match), South Tunnel + 4K Waving Forest + 6 Cupmarked Stones, Railway + WAP-7 Express Train, International Airport + Boeing C-17B.
- **Mobile Stock Market & Economy**: 131,400+ 10-year daily price points across 36 tickers, buy/sell trading, RTO registration, Bank Loans, Hitchhiking, and GT-R Police Patrol chase/arrest.
- **World GLB Models**: Stadium, cathedral, airport, C-17, forest trees, cupmarked stones, football characters, and the WAP-7 locomotive load their matching GLB assets and scale to their world bounds.
- **Mobile Driving HUD**: Live speed, gear, INR balance and vehicle name, with a steering joystick, separate gas/reverse pedals, and touch actions for vehicle entry, doors, camera, lights, lift, and stocks.
- **Interactive Phone Apps**: HUD phone opens stock trading, bank loans, RTO registration, and a 33-vehicle garage backed by the game state.
- **Procedural Sound**: Android AAudio generates engine, horn, and door-latch sounds without bundled audio files.
- **Vulkan 1.1 Pipeline**: `D32_SFLOAT` depth buffer, 3D VBO, GLSL 450 PBR + ACES Filmic tone mapping + wind-waving grass shaders.

## Adding Your 3D Assets
The Android renderer loads binary glTF 2.0 (`.glb`) files. Place ready-to-load `.glb` assets in:
`app/src/main/assets/`

`.zip` and `.dat` files in this repository are source packages, not runtime models: the current archives contain FBX/textures and the compressed `.dat` files are not GLB containers. They must be converted/exported to GLB before they can be mapped to scene objects. The unpacked citizen, grass, Minecraft city, petrol station, diner, bus shelter, and lab GLB outputs are not present in this checkout yet.

On Android, individual GLB files larger than 40 MiB are skipped to avoid excessive startup/runtime memory use. Loaded model buffers are released after conversion, and models are cached by asset path to avoid duplicate mesh uploads.

## One-Step Cloud APK Build (GitHub Actions)
1. Upload the extracted files to a GitHub repository (use `git lfs track "*.glb" "*.zip"` for large models).
2. Open the **Actions** tab and run **Build DriveVerse C++ Vulkan APK**.
3. Download **DriveVerse-Vulkan-CPP-APK** from the workflow Artifacts and install on Android.
