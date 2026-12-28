#version 450

precision highp float;

layout(location = 0) in highp vec3 fragWorldNormal;
layout(location = 1) in highp vec3 fragWorldPos;
layout(location = 2) in highp vec2 fragTexCoord;
layout(location = 3) in highp float fragDamage;
layout(set = 0, binding = 0) uniform sampler2D baseColorSampler;

// Strictly 128 bytes (Vulkan 1.1 Android GPU guaranteed minimum)
layout(push_constant) uniform PushConstants {
    mat4 mvp;
    vec4 worldPosYaw;                 // pos.x, pos.y, pos.z, yawRad (sky dome: timeOfDay hours)
    vec4 albedoRoughness;             // rgb + roughness
    vec4 metallicEmissiveWindTime;    // metallic, emissive, windStrength / carDamage / walkSpeed, elapsedTime
    vec4 camXZSunMat;                 // camX, camZ, sunIntensity, packed(matType + clearcoat*0.5)
} pc;

layout(location = 0) out vec4 outColor;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

// Unique lightweight 2D noise helpers for Stylized Skybox (Mali-G57 safe)
float skyHash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float skyNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = skyHash(i);
    float b = skyHash(i + vec2(1.0, 0.0));
    float c = skyHash(i + vec2(0.0, 1.0));
    float d = skyHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float skyFbm(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 3; ++i) {
        v += amp * skyNoise(p);
        p = p * 2.03 + vec2(13.7, 7.3);
        amp *= 0.5;
    }
    return v;
}

vec3 safeNormalize(vec3 value, vec3 fallback) {
    float m2 = dot(value, value);
    if (!(m2 > 1.0e-8)) return fallback;
    return value * inversesqrt(m2);
}

// Fast mobile ACES filmic curve (Payback 3 punchy contrast on Mali-G57)
vec3 acesFast(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// Mobile 4K Super-Resolution: Single-Pass AMD FSR/CAS-Style Contrast-Adaptive Texture Sharpening
vec3 sampleSuperRes4K(vec2 uv, float sharpness) {
    vec3 c = texture(baseColorSampler, uv, -0.30).rgb;
    vec2 dx = dFdx(uv) * 0.75;
    vec2 dy = dFdy(uv) * 0.75;
    vec3 n = texture(baseColorSampler, uv + dy, -0.30).rgb;
    vec3 s = texture(baseColorSampler, uv - dy, -0.30).rgb;
    vec3 e = texture(baseColorSampler, uv + dx, -0.30).rgb;
    vec3 w = texture(baseColorSampler, uv - dx, -0.30).rgb;
    vec3 mn = min(c, min(min(n, s), min(e, w)));
    vec3 mx = max(c, max(max(n, s), max(e, w)));
    vec3 avg = (n + s + e + w) * 0.25;
    vec3 sharp = c + (c - avg) * sharpness;
    return clamp(sharp, mn * 0.92, mx * 1.08);
}

void main() {
    float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    float clearcoat = clamp((packed - float(matType)) * 2.0, 0.0, 1.0);
    highp vec3 camPos = vec3(pc.camXZSunMat.x, 3.2, pc.camXZSunMat.y);
    vec3 sunDir  = vec3( 0.54, 0.72, -0.44);
    vec3 fillDir = vec3(-0.62, 0.37,  0.68);
    float tTime = pc.metallicEmissiveWindTime.w;

    // Mali-G57-safe GLSL 450 Stylized Skybox (Josephy5/Stylized-Skybox / MinionsArt port)
    if (matType == 12) {
        float timeOfDay = pc.worldPosYaw.w;
        if (timeOfDay <= 0.001) {
            timeOfDay = 14.0;
        }
        float t = pc.metallicEmissiveWindTime.w;
        vec3 dir = safeNormalize(fragWorldPos - pc.worldPosYaw.xyz, vec3(0.0, 1.0, 0.0));

        float sunPhase = (timeOfDay - 6.0) * (6.2831853 / 24.0);
        vec3 skySunDir = safeNormalize(vec3(cos(sunPhase), sin(sunPhase), 0.28), vec3(0.0, 1.0, 0.0));
        vec3 moonDir = -skySunDir;

        float dayAmount = smoothstep(-0.12, 0.28, skySunDir.y);
        float sunsetAmount = clamp(1.0 - abs(skySunDir.y) * 4.0, 0.0, 1.0) * smoothstep(-0.22, 0.04, skySunDir.y);
        float nightAmount = 1.0 - smoothstep(-0.18, 0.14, skySunDir.y);

        // Multi-band stylized sky gradients (zenith -> mid -> horizon)
        vec3 dayZenith   = vec3(0.09, 0.38, 0.88);
        vec3 dayMid      = vec3(0.24, 0.62, 0.96);
        vec3 dayHorizon  = vec3(0.68, 0.86, 0.99);

        vec3 setZenith   = vec3(0.24, 0.14, 0.42);
        vec3 setMid      = vec3(0.92, 0.38, 0.32);
        vec3 setHorizon  = vec3(1.00, 0.68, 0.24);

        vec3 ngtZenith   = vec3(0.015, 0.028, 0.085);
        vec3 ngtMid      = vec3(0.032, 0.055, 0.145);
        vec3 ngtHorizon  = vec3(0.075, 0.110, 0.240);

        float weightSum = max(dayAmount + sunsetAmount + nightAmount, 0.0001);
        vec3 zenithCol  = (dayZenith * dayAmount + setZenith * sunsetAmount + ngtZenith * nightAmount) / weightSum;
        vec3 midCol     = (dayMid * dayAmount + setMid * sunsetAmount + ngtMid * nightAmount) / weightSum;
        vec3 horizonCol = (dayHorizon * dayAmount + setHorizon * sunsetAmount + ngtHorizon * nightAmount) / weightSum;

        float h = clamp(dir.y, 0.0, 1.0);
        vec3 sky = mix(horizonCol, midCol, smoothstep(0.0, 0.28, h));
        sky = mix(sky, zenithCol, smoothstep(0.22, 0.82, h));

        // Crisp stylized horizon glow band
        float horizonGlow = pow(max(1.0 - abs(dir.y), 0.0001), 6.0);
        vec3 glowTint = mix(horizonCol * 1.15, vec3(1.0, 0.54, 0.22), sunsetAmount);
        sky += glowTint * horizonGlow * (0.28 * dayAmount + 0.52 * sunsetAmount + 0.18 * nightAmount);

        // Crisp stylized Sun disc + warm sun halo
        float sunDot = max(dot(dir, skySunDir), 0.0);
        float sunDisc = smoothstep(0.9978, 0.9990, sunDot);
        float sunHalo = pow(max(sunDot, 0.0001), 14.0);
        float sunVisible = smoothstep(-0.10, 0.05, skySunDir.y) * smoothstep(-0.04, 0.02, dir.y);
        vec3 sunCoreColor = mix(vec3(1.0, 0.96, 0.82), vec3(1.0, 0.72, 0.34), sunsetAmount);
        vec3 sunHaloColor = mix(vec3(1.0, 0.86, 0.58), vec3(1.0, 0.44, 0.18), sunsetAmount);
        sky += sunHaloColor * sunHalo * (0.55 + 0.45 * sunsetAmount) * sunVisible;
        sky += sunCoreColor * sunDisc * 3.2 * sunVisible;

        // Crisp stylized Crescent Moon + cool moonlight halo
        float moonDot = max(dot(dir, moonDir), 0.0);
        vec3 moonCutDir = safeNormalize(moonDir + vec3(0.022, 0.014, 0.0), moonDir);
        float moonCutDot = max(dot(dir, moonCutDir), 0.0);
        float moonDisc = smoothstep(0.9974, 0.9986, moonDot);
        float crescentCutout = smoothstep(0.9970, 0.9982, moonCutDot);
        float crescentMoon = clamp(moonDisc - crescentCutout, 0.0, 1.0);
        float moonHalo = pow(max(moonDot, 0.0001), 18.0);
        float moonVisible = max(nightAmount, sunsetAmount * 0.45) * smoothstep(-0.02, 0.05, moonDir.y) * smoothstep(-0.04, 0.02, dir.y);
        sky += vec3(0.32, 0.48, 0.88) * moonHalo * 0.42 * moonVisible;
        sky += vec3(0.92, 0.96, 1.00) * crescentMoon * 2.4 * moonVisible;

        // Stylized 2-layer procedural scrolling clouds on upper hemisphere
        float cloudMask = 0.0;
        if (dir.y > 0.015) {
            vec2 baseUv = dir.xz / (dir.y + 0.24);
            float layer1 = skyFbm(baseUv * 1.15 + vec2(t * 0.016, t * 0.006));
            float layer2 = skyFbm(baseUv * 2.10 + vec2(-t * 0.024, t * 0.011) + vec2(4.2, 9.1));
            float cloudDensity = layer1 * 0.65 + layer2 * 0.35;
            float horizonFade = smoothstep(0.015, 0.18, dir.y);
            cloudMask = smoothstep(0.46, 0.62, cloudDensity) * horizonFade;

            vec3 dayCloudBase = vec3(0.76, 0.86, 0.97);
            vec3 dayCloudRim  = vec3(1.00, 0.99, 0.95);
            vec3 setCloudBase = vec3(0.98, 0.44, 0.34);
            vec3 setCloudRim  = vec3(1.00, 0.82, 0.42);
            vec3 ngtCloudBase = vec3(0.06, 0.09, 0.19);
            vec3 ngtCloudRim  = vec3(0.22, 0.32, 0.56);

            vec3 cloudBase = (dayCloudBase * dayAmount + setCloudBase * sunsetAmount + ngtCloudBase * nightAmount) / weightSum;
            vec3 cloudRim  = (dayCloudRim * dayAmount + setCloudRim * sunsetAmount + ngtCloudRim * nightAmount) / weightSum;

            float sunRim = pow(max(sunDot, 0.0001), 4.0) * sunVisible;
            float edgeHighlight = clamp((1.0 - smoothstep(0.48, 0.72, cloudDensity)) * 0.7 + sunRim * 0.55 + layer2 * 0.25, 0.0, 1.0);
            vec3 cloudColor = mix(cloudBase, cloudRim, edgeHighlight);
            sky = mix(sky, cloudColor, cloudMask * mix(0.82, 0.68, nightAmount));
        }

        // Twinkling procedural night stars (masked above horizon, behind clouds, scaled by nightAmount)
        float starMask = smoothstep(0.06, 0.24, dir.y) * (1.0 - cloudMask) * nightAmount;
        if (starMask > 0.001) {
            vec2 starUv = (dir.xz / (dir.y + 0.35)) * 42.0;
            vec2 starCell = floor(starUv);
            vec2 starLocal = fract(starUv) - 0.5;
            float hStar = skyHash(starCell);
            if (hStar > 0.90) {
                vec2 offset = vec2(skyHash(starCell + 1.7), skyHash(starCell + 5.3)) - 0.5;
                float d = length(starLocal - offset * 0.55);
                float core = smoothstep(0.16, 0.02, d);
                float twinkle = 0.55 + 0.45 * sin(t * 2.5 + hStar * 6.28);
                vec3 starTint = mix(vec3(0.78, 0.88, 1.0), vec3(1.0, 0.93, 0.78), fract(hStar * 17.3));
                sky += starTint * core * twinkle * starMask * 1.45;
            }
        }

        outColor = vec4(sqrt(max(acesFast(sky), vec3(0.0001))), 1.0);
        return;
    }

    // Grounded 3D Contact Shadow Pad under cars & Lucia
    if (pc.metallicEmissiveWindTime.y < -0.5) {
        outColor = vec4(0.018, 0.020, 0.028, 1.0);
        return;
    }

    vec3 N = safeNormalize(fragWorldNormal, vec3(0.0, 1.0, 0.0));
    vec3 toCam = camPos - fragWorldPos;
    float dist = length(toCam);
    vec3 V = toCam / max(dist, 0.001);
    vec3 H = safeNormalize(sunDir + V, N);

    // Apply Mobile 4K FSR/CAS Super-Resolution sharpening across all surface materials
    float packedSun = pc.camXZSunMat.z; float motionBlur = clamp(floor(packedSun * 0.1) * 0.01, 0.0, 1.0); float rawSun = mod(packedSun, 10.0); float sunIntensity = clamp(rawSun, 0.14, 2.25); float fragCamDist = length(fragWorldPos.xz - pc.camXZSunMat.xy); vec3 texRgb = (matType != 10 && matType != 12 && fragCamDist < 34.0)
        ? sampleSuperRes4K(fragTexCoord, matType == 9 ? 0.65 : (matType == 2 ? 0.58 : (matType == 0 ? 0.52 : 0.48)))
        : texture(baseColorSampler, fragTexCoord, (fragCamDist >= 34.0) ? -0.35 : -0.15).rgb;
    if (motionBlur > 0.02 && matType != 10 && matType != 12) { vec2 uvStep = (dFdx(fragTexCoord) * 1.65 + dFdy(fragTexCoord) * 2.45) * motionBlur * 2.8; float stepLen = length(uvStep); if (stepLen > 0.06) { uvStep *= (0.06 / stepLen); } texRgb = texture(baseColorSampler, fragTexCoord - uvStep * 2.0).rgb * 0.12 + texture(baseColorSampler, fragTexCoord - uvStep).rgb * 0.22 + texRgb * 0.32 + texture(baseColorSampler, fragTexCoord + uvStep).rgb * 0.22 + texture(baseColorSampler, fragTexCoord + uvStep * 2.0).rgb * 0.12; } vec3 albedo = pc.albedoRoughness.rgb * texRgb;
    float roughness = clamp(pc.albedoRoughness.a, 0.06, 1.0);
    float metallic = clamp(pc.metallicEmissiveWindTime.x, 0.0, 0.90);
    float emissive = max(pc.metallicEmissiveWindTime.y, 0.0);
      float dayFactor = clamp((sunIntensity - 0.16) / 1.55, 0.0, 1.0); float sunsetFactor = smoothstep(0.05, 0.42, dayFactor) * (1.0 - smoothstep(0.42, 0.88, dayFactor)); float nightFactor = 1.0 - smoothstep(0.02, 0.28, dayFactor); float arcPhase = (dayFactor * 0.82 + 0.08 + sin(tTime * 0.008) * 0.03) * 3.14159265; float elevY = mix(0.18, 0.84, dayFactor); vec3 sunArcDir = safeNormalize(vec3(cos(arcPhase), elevY, 0.28), vec3(0.54, 0.72, -0.44)); vec3 moonArcDir = safeNormalize(vec3(-cos(arcPhase), 0.56, -0.28), vec3(-0.45, 0.56, 0.28)); vec3 L = safeNormalize(mix(sunArcDir, moonArcDir, nightFactor), sunDir); sunDir = L; H = safeNormalize(L + V, N);
    vec3 materialEmission = albedo * emissive;
    float sourceRoughness = pc.albedoRoughness.a;

    // Payback 3 Warm Streetlamp Pools along Downtown 80m avenues (zero extra draw calls)
    vec2 roadMod = abs(fract((fragWorldPos.xz + 40.0) / 80.0) - 0.5) * 80.0;
    float onAvenue = smoothstep(14.0, 3.0, min(roadMod.x, roadMod.y));
    vec2 lampCell = abs(fract(fragWorldPos.xz / 32.0) - 0.5) * 32.0;
    float lampDist2 = dot(lampCell, lampCell);
    float lampPool = onAvenue * clamp(1.0 - lampDist2 * 0.0055, 0.0, 1.0) * smoothstep(22.0, 0.0, fragWorldPos.y);

    if (matType == 0) {
        // Payback 3 Glossy-Satin Asphalt with crisp painted white/yellow markings & wet streetlamp sheen
        float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
        if (luma < 0.42) {
                float coarseAgg = hash31(floor(fragWorldPos * 26.0)); float fineAgg = hash31(floor(fragWorldPos * 72.0)); float agg = mix(coarseAgg, fineAgg, 0.48); float roadX = abs(mod(fragWorldPos.x, 80.0) - 40.0); float roadZ = abs(mod(fragWorldPos.z, 80.0) - 40.0); float trackX = smoothstep(1.2, 0.25, abs(roadX - 2.6)) + smoothstep(1.2, 0.25, abs(roadX - 6.2)); float trackZ = smoothstep(1.2, 0.25, abs(roadZ - 2.6)) + smoothstep(1.2, 0.25, abs(roadZ - 6.2)); float tireTrack = clamp(max(trackX, trackZ), 0.0, 1.0); float crackMask = smoothstep(0.985, 0.998, hash31(floor(fragWorldPos * 0.65) + vec3(0.0, 3.0, 0.0))); float tarCrack = crackMask * smoothstep(0.08, 0.01, abs(fract(fragWorldPos.x * 0.19 + fragWorldPos.z * 0.13) - 0.5)); vec3 asphaltBase = vec3(0.095, 0.100, 0.108) * mix(0.88, 1.14, agg); asphaltBase *= mix(1.0, 0.78, tireTrack); asphaltBase = mix(asphaltBase, vec3(0.045, 0.048, 0.052), tarCrack * 0.65); albedo = mix(albedo, asphaltBase, 0.85); roughness = mix(mix(0.68, 0.82, agg), 0.48, tireTrack * 0.85); metallic = 0.02; } else { bool isYellow = (albedo.r > 0.45 && albedo.g > 0.35 && albedo.b < 0.28); if (luma > 0.72 || isYellow) { roughness = 0.45; metallic = 0.02; } else { float cGrain = hash31(floor(fragWorldPos * 22.0)); vec2 slab = abs(fract(fragWorldPos.xz * 0.35) - 0.5); float joint = smoothstep(0.46, 0.50, max(slab.x, slab.y)); vec3 concrete = vec3(0.46, 0.45, 0.43) * mix(0.93, 1.07, cGrain); albedo = mix(albedo, concrete, 0.75) * mix(1.0, 0.76, joint); roughness = 0.82; metallic = 0.01; }
        }
    } else if (matType == 1) {
        // World-space 4K Architectural Curtain-Wall Glass Skyscrapers (consistent floor scale)
        if (abs(N.y) > 0.65) {
            albedo = vec3(0.13, 0.15, 0.19);
            roughness = 0.78;
            metallic = 0.12;
        } else {
            float horiz = (abs(N.x) > 0.5) ? fragWorldPos.z : fragWorldPos.x;
            vec2 grid = vec2(horiz * 0.34, fragWorldPos.y * 0.28);
            vec2 cell = fract(grid);
            vec2 cid  = floor(grid);
            bool floorSlab = cell.y < 0.16;
            bool mullion   = cell.x < 0.08 || cell.x > 0.92 || cell.y > 0.92;
            float seed = hash31(vec3(cid, floor(pc.worldPosYaw.x * 0.05 + pc.worldPosYaw.z * 0.05)));
            if (floorSlab) {
                albedo = vec3(0.04, 0.075, 0.13);
                roughness = 0.52;
                metallic = 0.42;
            } else if (mullion) {
                albedo = vec3(0.24, 0.29, 0.36);
                roughness = 0.32;
                metallic = 0.72;
            } else {
                float skyFacing = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
                if (seed < 0.28) {
                    albedo = (cell.y > 0.72) ? vec3(1.00, 0.90, 0.52) : vec3(0.70, 0.86, 0.98);
                    materialEmission += albedo * 0.48;
                    roughness = 0.14;
                    metallic = 0.28;
                } else if (seed < 0.60) {
                    albedo = mix(vec3(0.025, 0.32, 0.54), vec3(0.16, 0.58, 0.86), skyFacing * 0.65);
                    roughness = 0.08;
                    metallic = 0.76;
                } else {
                    albedo = mix(vec3(0.06, 0.14, 0.24), vec3(0.14, 0.28, 0.45), skyFacing * 0.5);
                    roughness = 0.11;
                    metallic = 0.65;
                }
            }
        }
        // Spiderweb impact glass cracks on damaged car windshield & windows
        if (fragDamage > 0.02) {
            float gDmg = clamp(fragDamage, 0.0, 1.0);
            vec3 gp = fragWorldPos - pc.worldPosYaw.xyz;
            vec2 gUV = vec2(gp.x * 1.35 + gp.z * 0.35, gp.y * 1.85 - 0.95);
            vec2 imp1 = gUV - vec2(0.18, 0.12);
            vec2 imp2 = gUV - vec2(-0.34, -0.05);
            float r1 = length(imp1);
            float r2 = length(imp2);
            float a1 = atan(imp1.y, imp1.x);
            float a2 = atan(imp2.y, imp2.x);
            float ray1 = smoothstep(0.92 - gDmg * 0.08, 0.99, abs(sin(a1 * 9.0 + sin(r1 * 18.0) * 0.45))) * smoothstep(0.75 + gDmg * 0.55, 0.02, r1);
            float ring1 = smoothstep(0.86, 0.98, sin(r1 * 28.0 + sin(a1 * 5.0) * 0.9)) * smoothstep(0.62 + gDmg * 0.45, 0.03, r1);
            float ray2 = smoothstep(0.93 - gDmg * 0.07, 0.99, abs(sin(a2 * 7.0 + cos(r2 * 16.0) * 0.5))) * smoothstep(0.55 + gDmg * 0.40, 0.02, r2);
            float ring2 = smoothstep(0.88, 0.98, sin(r2 * 26.0 + cos(a2 * 4.0) * 0.8)) * smoothstep(0.45 + gDmg * 0.35, 0.03, r2);
            float crack = clamp((ray1 + ring1 * 0.8 + (ray2 + ring2 * 0.7) * step(0.32, gDmg)) * gDmg * 1.35, 0.0, 1.0);
            albedo = mix(albedo, vec3(0.86, 0.92, 0.98), crack * 0.88);
            materialEmission += vec3(0.18, 0.22, 0.26) * crack * 0.45;
            roughness = mix(roughness, 0.82, crack * 0.9);
            metallic = mix(metallic, 0.15, crack * 0.75);
            N = safeNormalize(N + vec3(imp1.x, imp1.y, r1 - r2) * crack * 0.42, N);
        }
    } else if (matType == 2) {
        // Ultra-Glossy 4K Automotive Clearcoat (clean body, no dark procedural grid lines)
        roughness = clamp(roughness * 0.42, 0.04, 0.18);
        metallic = clamp(max(metallic, 0.35), 0.35, 0.88);
        if (fragDamage > 0.02) {
            float dmg = clamp(fragDamage, 0.0, 1.0);
            vec3 dp = fragWorldPos - pc.worldPosYaw.xyz;
            // High-frequency directional paint scratches
            float scratchNoise = skyNoise(vec2(dp.z * 18.0 + dp.y * 9.0, dp.x * 14.0 - dp.y * 6.0));
            float scratchLines = smoothstep(0.72 - dmg * 0.24, 0.94 - dmg * 0.12, scratchNoise);
            float scratchStreak = smoothstep(0.68 - dmg * 0.20, 0.96, abs(sin(dp.z * 26.0 + dp.y * 19.0 + scratchNoise * 4.5)));
            float scratches = clamp(scratchLines * 0.7 + scratchStreak * 0.55, 0.0, 1.0) * dmg;
            // Bent-panel crease darkening
            float creaseWave = 0.5 + 0.5 * sin(dp.x * 11.0 + dp.y * 7.5 + dp.z * 5.2);
            float creaseDark = smoothstep(0.35, 0.85, creaseWave) * dmg * 0.55;
            // Deep bare-metal silver/grey exposed along scratches
            vec3 bareMetal = vec3(0.58, 0.60, 0.63) * mix(0.72, 1.08, scratchNoise);
            albedo = mix(albedo, bareMetal, scratches * 0.85);
            albedo *= (1.0 - creaseDark * 0.48);
            // Rougher dulled clearcoat along scratched/crumpled zones
            roughness = mix(roughness, 0.72, clamp(scratches * 0.9 + dmg * 0.38, 0.0, 1.0));
            metallic = mix(metallic, 0.82, scratches * 0.65);
        }
    } else if (matType == 3) {
        // Mountain Grass & Natural Meadows (4-Species Color Variation + Permanent Mountain Dew)
        float moisture = skyFbm(fragWorldPos.xz * 0.08);
        float patchId = skyFbm(fragWorldPos.xz * 0.022 + vec2(3.1, 7.4));
        float micro = skyNoise(fragWorldPos.xz * 1.6);
        vec3 lushGrass = albedo * vec3(0.76, 1.14, 0.70);
        vec3 goldenGrass = albedo * vec3(1.22, 1.10, 0.62);
        vec3 deepTurf = albedo * vec3(0.56, 0.88, 0.52);
        vec3 sageSedge = albedo * vec3(0.96, 1.02, 0.72);
        vec3 speciesCol = (patchId > 0.62) ? goldenGrass : ((patchId > 0.42) ? lushGrass : ((patchId > 0.26) ? sageSedge : deepTurf));
        albedo = mix(speciesCol, lushGrass, moisture * 0.35) * mix(0.86, 1.14, micro);
        float mtnDew = smoothstep(3.0, 14.0, fragWorldPos.y) * 0.82;
        albedo *= (1.0 - mtnDew * 0.22);
        float translucency = pow(max(dot(-V, sunDir), 0.0001), 4.0) * 0.20;
        albedo += vec3(0.92, 1.00, 0.56) * translucency;
        roughness = clamp(mix(mix(0.68, 0.88, micro), 0.22, mtnDew), 0.18, 0.92);
        metallic = 0.03;
    } else if (matType == 4) {
        // Weathered Concrete, Plaster & Building Walls
        float wNoise = skyFbm(fragWorldPos.xz * 0.18 + vec2(0.0, fragWorldPos.y * 0.22));
        float groundEdge = smoothstep(2.2, 0.0, fragWorldPos.y);
        albedo *= mix(0.86, 1.08, wNoise);
        albedo = mix(albedo, albedo * vec3(0.64, 0.68, 0.58), groundEdge * 0.48);
        roughness = clamp(mix(0.64, 0.94, wNoise), 0.60, 0.96);
        metallic = min(metallic, 0.06);
    } else if (matType == 5) {
        // Always-Wet Triplanar Stratified Mountain Rock, Cliffs & Brick (Wet without rain!)
        vec3 triW = pow(max(abs(N), vec3(0.001)), vec3(4.0));
        triW /= max(triW.x + triW.y + triW.z, 0.001);
        float nXY = skyFbm(fragWorldPos.xy * 0.24);
        float nXZ = skyFbm(fragWorldPos.xz * 0.24);
        float nYZ = skyFbm(fragWorldPos.yz * 0.24);
        float base = nYZ * triW.x + nXZ * triW.y + nXY * triW.z;
        float strata = 0.5 + 0.5 * sin(fragWorldPos.y * 0.65 + base * 5.0);
        float crack = smoothstep(0.26, 0.42, base);
        float moss = smoothstep(0.50, 0.82, N.y) * smoothstep(0.35, 0.72, nXZ);
        float mtnWet = smoothstep(2.0, 12.0, fragWorldPos.y) * 0.92 + smoothstep(0.18, 0.42, 1.0 - clamp(N.y, 0.0, 1.0)) * 0.25;
        mtnWet = clamp(mtnWet, 0.0, 1.0);
        albedo *= mix(0.74, 1.14, strata) * mix(0.68, 1.0, crack);
        albedo = mix(albedo, vec3(0.15, 0.27, 0.11), moss * 0.62);
        albedo *= (1.0 - mtnWet * 0.34);
        roughness = clamp(mix(mix(0.66, 0.92, base), 0.16, mtnWet), 0.15, 0.94);
        metallic = mix(0.04, 0.14, mtnWet);
    } else if (matType == 6) {
        // Natural Wood Grain, Bark & Forest Foliage (FoliageBark4K = 6)
        float grain = 0.5 + 0.5 * sin(fragWorldPos.y * 4.5 + skyFbm(fragWorldPos.xz * 0.9) * 6.0);
        float micro = skyNoise(fragWorldPos.xz * 2.2 + vec2(fragWorldPos.y * 1.4));
        float isLeaf = smoothstep(0.04, 0.14, albedo.g - max(albedo.r, albedo.b));
        albedo *= mix(0.78, 1.14, grain) * mix(0.88, 1.12, micro);
       /*  float leafSSS = isLeaf * pow(max(dot(-V, sunDir), 0.0001), 3.0) * 0.28;
        albedo += vec3(0.45, 0.85, 0.22) * leafSSS;
        roughness = clamp(mix(mix(0.68, 0.90, grain), 0.48, isLeaf * 0.5), 0.44, 0.94);
        metallic = 0.02; */
        // Enhanced seasonal leaf detection, leaf-vein / bark-ridge micro-detail & backlit sun SSS
        float barkRidges = 0.5 + 0.5 * sin(fragWorldPos.x * 18.0 + fragWorldPos.z * 18.0 + skyFbm(fragWorldPos.xz * 3.5 + vec2(0.0, fragWorldPos.y * 0.8)) * 5.0);
        float autumnLeaf = smoothstep(0.08, 0.22, albedo.r - albedo.b) * smoothstep(0.04, 0.18, albedo.g - albedo.b);
        float leafMask = clamp(max(isLeaf, autumnLeaf * 0.85), 0.0, 1.0);
        float leafVein = 0.5 + 0.5 * sin(fragTexCoord.x * 28.0 + abs(fragTexCoord.y - 0.5) * 34.0 + micro * 2.4);
        albedo *= mix(mix(0.76, 1.12, barkRidges), mix(0.84, 1.16, leafVein), leafMask);
        float sssFactor = pow(max(dot(V, -L), 0.0), 3.0) * sunIntensity * 0.45 * leafMask;
        vec3 sssTint = mix(vec3(0.42, 0.90, 0.24), vec3(0.98, 0.72, 0.20), autumnLeaf);
        albedo += sssTint * sssFactor;
        roughness = clamp(mix(mix(0.66, 0.92, grain * barkRidges), 0.44, leafMask * 0.6), 0.38, 0.94);
        metallic = 0.02;
    } else if (matType == 7) {
        // Brushed Metal & Architectural Chrome (ChromeMetal4K = 7)
        float grain = skyNoise(vec2(fragWorldPos.x * 12.0, fragWorldPos.y * 2.5));
        albedo *= mix(0.92, 1.08, grain);
        roughness = clamp(mix(0.14, 0.34, grain), 0.10, 0.40);
        metallic = clamp(max(metallic, 0.78), 0.75, 0.94);
    } else if (matType == 8) {
        vec3 baseRubber = max(albedo, vec3(0.04, 0.044, 0.050));
        albedo = baseRubber * mix(0.82, 1.12, sin(fragTexCoord.y * 50.0) * 0.5 + 0.5);
        roughness = 0.80;
        metallic = 0.06;
    } else if (matType == 9) {
        // 4K 3D Lucia: crisp sculpted directional shading depth
        roughness = clamp(max(roughness, 0.48), 0.48, 0.78);
        metallic = min(metallic, 0.04);
    } else if (matType == 10) {
      // Nereus-inspired 4-wave Gerstner Ocean with animated wave normals & seafoam
vec2 p = fragWorldPos.xz;
float w1 = sin(dot(p, vec2(0.18, 0.11)) + tTime * 1.9);
float w2 = sin(dot(p, vec2(-0.14, 0.22)) + tTime * 2.4);
float w3 = sin(dot(p, vec2(0.31, -0.25)) + tTime * 3.1);
float w4 = sin(dot(p, vec2(-0.42, -0.34)) + tTime * 3.8);
float dHx = 0.18 * cos(dot(p, vec2(0.18, 0.11)) + tTime * 1.9) * 0.14
          - 0.14 * cos(dot(p, vec2(-0.14, 0.22)) + tTime * 2.4) * 0.10
          + 0.31 * cos(dot(p, vec2(0.31, -0.25)) + tTime * 3.1) * 0.06;
float dHz = 0.11 * cos(dot(p, vec2(0.18, 0.11)) + tTime * 1.9) * 0.14
          + 0.22 * cos(dot(p, vec2(-0.14, 0.22)) + tTime * 2.4) * 0.10
          - 0.25 * cos(dot(p, vec2(0.31, -0.25)) + tTime * 3.1) * 0.06;
N = safeNormalize(vec3(-dHx, 1.0, -dHz), vec3(0.0, 1.0, 0.0));
float crest = clamp((w1 + w2 * 0.7 + w3 * 0.4 + w4 * 0.25) * 0.28 + 0.5, 0.0, 1.0);
float foam = smoothstep(0.74, 0.94, crest);
vec3 deepWater = vec3(0.015, 0.085, 0.18);
vec3 shallowWater = vec3(0.04, 0.28, 0.38);
albedo = mix(deepWater, shallowWater, crest);
        float sss = pow(max(dot(-V, sunDir), 0.0001), 3.5) * smoothstep(0.45, 0.92, crest) * 0.42;
        albedo += vec3(0.06, 0.48, 0.45) * sss;
albedo = mix(albedo, vec3(0.88, 0.94, 0.98), foam * 0.75);
roughness = mix(0.05, 0.38, foam);
metallic = mix(0.62, 0.08, foam);
    } else if (matType == 11) {
        // Soil, Wet Mud, Tyre Tracks & Sand Dunes
        float gran = skyFbm(fragWorldPos.xz * 0.45);
        float ripple = 0.5 + 0.5 * sin(fragWorldPos.x * 2.2 + fragWorldPos.z * 1.4 + gran * 4.0);
        if (sourceRoughness < 0.45) {
            albedo *= mix(0.46, 0.68, gran);
            roughness = 0.24;
            metallic = min(metallic, 0.04);
        } else {
            albedo *= mix(0.84, 1.12, gran * 0.72 + ripple * 0.28);
            roughness = clamp(mix(0.78, 0.96, gran), 0.78, 0.96);
            metallic = min(metallic, 0.02);
        }
    }

    // Fast Mobile PBR (Blinn-GGX + Schlick Fresnel — 60 FPS on Mali-G57 MC2)
    float NdotL = max(dot(N, sunDir), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float NdotFill = max(dot(N, fillDir), 0.0);

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float oneMinusV = clamp(1.0 - NdotV, 0.0, 1.0);
    float fres = oneMinusV * oneMinusV * oneMinusV * oneMinusV;
    vec3 F = F0 + (1.0 - F0) * fres;

    float gloss = 1.0 - roughness;
    float specExp = mix(10.0, 128.0, gloss * gloss);
    float specAmt = pow(max(NdotH, 0.0001), specExp) * (specExp * 0.028 + 0.15);

    float directShadow = smoothstep(-0.08, 0.28, dot(N, L)); float castShadow = 1.0; if (matType == 0 || matType == 3 || matType == 4 || matType == 5 || matType == 11) { vec2 projOffset = -L.xz / max(L.y, 0.22); vec2 shadowCoord = fragWorldPos.xz + projOffset * 2.2; float buildingGrid = smoothstep(0.62, 0.82, max(abs(fract(shadowCoord.x / 24.0) - 0.5), abs(fract(shadowCoord.y / 24.0) - 0.5)) * 2.0); float treeDapple = smoothstep(0.46, 0.64, skyNoise(shadowCoord * 0.42)); float shadowMask = clamp(buildingGrid * 0.45 + treeDapple * 0.22, 0.0, 0.58); castShadow = 1.0 - shadowMask * (0.45 + 0.55 * dayFactor) * smoothstep(14.0, 0.5, max(0.0, fragWorldPos.y)); } float shadowContrast = directShadow * castShadow;
    vec3 sunTint = mix(mix(vec3(1.0, 0.96, 0.88), vec3(1.0, 0.56, 0.24), sunsetFactor), vec3(0.42, 0.54, 0.78), nightFactor);
    vec3 kD = (1.0 - F) * (1.0 - metallic);
    vec3 direct = (kD * albedo * 0.3183 + F * specAmt) * sunTint * (sunIntensity * 1.18) * NdotL * shadowContrast;
    vec3 coolFill = (kD * albedo * 0.3183) * vec3(0.28, 0.56, 0.88) * 0.18 * NdotFill;

    // Warm Golden Streetlamp & Wet-Road Glow + Dynamic Camera-Ahead Headlight Pool
    vec3 lampColor = vec3(1.00, 0.72, 0.38);
    float lampSpec = (matType == 0 || matType == 2) ? (gloss * gloss * (0.35 + 0.65 * fres)) : 0.06;
    vec3 streetGlow = (albedo * 0.42 + lampSpec) * lampColor * lampPool * 0.55;
    float headPool = (matType == 0) ? (smoothstep(34.0, 6.0, dist) * 0.16) : 0.0;
    streetGlow += vec3(1.0, 0.92, 0.76) * (albedo * 0.4 + gloss * 0.3) * headPool;

    // Dual-lobe 3D clearcoat highlight for cars & rim pop for character
    vec3 R = reflect(-V, N);
    if (clearcoat > 0.01 || matType == 2) {
       float coatSpec = pow(max(NdotH, 0.0001), 160.0) * 1.85 + pow(max(NdotH, 0.0001), 32.0) * 0.35;
        direct += vec3(coatSpec) * sunTint * sunIntensity * smoothstep(0.0, 0.15, NdotL);
    }
    float rim = fres * smoothstep(0.0, 0.50, 1.0 - NdotL);
    vec3 rimGlow = vec3(1.0, 0.80, 0.58) * rim * (matType == 2 ? 0.42 : (matType == 9 ? 0.18 : 0.05));

    float hemi = N.y * 0.5 + 0.5;
    vec3 ambTop = mix(mix(vec3(0.32, 0.48, 0.72), vec3(0.42, 0.28, 0.24), sunsetFactor), vec3(0.05, 0.08, 0.16), nightFactor); vec3 ambBot = mix(mix(vec3(0.10, 0.11, 0.13), vec3(0.12, 0.08, 0.06), sunsetFactor), vec3(0.02, 0.025, 0.045), nightFactor); vec3 ambient = mix(ambBot, ambTop, hemi) * albedo * (matType == 9 ? 0.78 : 0.94);
// Light-Field GI Probe Bounce (sky, warm avenue bounce & NY Blvd neon indirect irradiance)
float nyBlvdZone = smoothstep(45.0, 12.0, abs(fragWorldPos.x)) * smoothstep(-150.0, -210.0, fragWorldPos.z);
vec3 neonBounce = mix(vec3(0.06, 0.45, 0.55), vec3(0.55, 0.10, 0.40), 0.5 + 0.5 * sin(fragWorldPos.z * 0.08));
vec3 giBounce = (vec3(0.24, 0.16, 0.10) * lampPool * 0.45 + neonBounce * nyBlvdZone * 0.35) * (0.45 + 0.55 * (1.0 - abs(N.y)));
ambient += giBounce * albedo * (1.0 - metallic * 0.6);

    float reflStrength = (matType == 2) ? 1.05 : ((matType == 1 || matType == 10) ? 0.75 : (matType == 0 ? 0.62 : ((matType == 5 && fragWorldPos.y > 3.0) ? 0.52 : (matType == 9 ? 0.08 : 0.16))));
    vec3 groundRefl  = vec3(0.06, 0.08, 0.12);
    vec3 horizonRefl = vec3(0.98, 0.62, 0.34);
    vec3 zenithRefl  = vec3(0.14, 0.26, 0.56);
    vec3 envReflColor = (R.y < 0.0)
        ? mix(horizonRefl * 0.55, groundRefl, smoothstep(0.0, -0.35, R.y))
        : mix(horizonRefl, zenithRefl, smoothstep(0.0, 0.55, R.y));
    float sunRefl = pow(max(dot(R, sunDir), 0.0001), 72.0) * (matType == 2 ? 1.6 : 0.45    );
    envReflColor += vec3(1.0, 0.92, 0.75) * sunRefl;
    vec3 skyRefl = envReflColor * mix(F, vec3(0.22 + 0.78 * fres), matType == 2 ? 0.55 : 0.0) * gloss * reflStrength;
    // Real-world grounded contact ambient occlusion near road/ground level
    float contactAO = mix(0.42, 1.0, smoothstep(0.0, 0.85, max(0.0, fragWorldPos.y))); float groundAO = (matType == 0 || matType == 10) ? 1.0 : contactAO;
    ambient *= groundAO;
    
    vec3 hdrColor = ambient + direct + coolFill + streetGlow + skyRefl + rimGlow + materialEmission;

  // Real-world atmospheric aerial perspective with Mie volumetric sun-scatter haze
  float sunScatter = pow(max(dot(-V, sunDir), 0.0001), 5.0);
  vec3 hazeBase = mix(mix(vec3(0.56, 0.72, 0.92), vec3(0.98, 0.62, 0.36), sunsetFactor), vec3(0.04, 0.06, 0.14), nightFactor); vec3 hazeColor = mix(hazeBase, sunTint * mix(0.85, 1.05, sunsetFactor), sunScatter * 0.65 * (1.0 - nightFactor * 0.65));
  float fogFactor = clamp((dist - 170.0) / 420.0, 0.0, 0.48) * 0.42;
  hdrColor = mix(hdrColor, hazeColor, fogFactor);

    if (motionBlur > 0.02 && matType != 10 && matType != 12) { float edgeMask = smoothstep(10.0, 48.0, fragCamDist) * (1.0 - smoothstep(0.0, 12.0, abs(fragWorldPos.y - 1.5)) * 0.35); float speedBloom = motionBlur * clamp(edgeMask, 0.0, 1.0) * 0.18; vec3 streakTint = mix(vec3(0.95, 0.96, 1.0), vec3(1.0, 0.85, 0.65), sunsetFactor); hdrColor += (hdrColor * 0.65 + streakTint * 0.35) * speedBloom; } outColor = vec4(sqrt(max(acesFast(hdrColor), vec3(0.0001))), 1.0);
}
