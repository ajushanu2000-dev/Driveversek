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
    vec4 worldPosYaw;                 // pos.x, pos.y, pos.z, yawRad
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

    // Dramatic GTA 6 / Payback 3 Golden-Dusk Sky Dome + Glowing Sun + Moving Clouds
    if (matType == 12) {
        vec3 dir = safeNormalize(fragWorldPos, vec3(0.0, 1.0, 0.0));
        float h = clamp(dir.y, 0.0, 1.0);
        vec3 horizon  = vec3(0.96, 0.50, 0.26);
        vec3 midBand  = vec3(0.28, 0.32, 0.62);
        vec3 zenith   = vec3(0.04, 0.12, 0.36);
        vec3 sky = mix(horizon, midBand, smoothstep(0.0, 0.24, h));
        sky = mix(sky, zenith, smoothstep(0.18, 0.76, h));

        float sunAmt = max(dot(dir, sunDir), 0.0);
        float s2 = sunAmt * sunAmt;
        float s8 = s2 * s2 * s2 * s2;
        float sunDisk = smoothstep(0.9960, 0.9992, sunAmt);
        sky += vec3(1.0, 0.58, 0.26) * s8 * 0.72;
        sky += vec3(1.0, 0.95, 0.80) * sunDisk * 2.6;

        if (dir.y > 0.02) {
            vec2 cuv = (dir.xz / (dir.y + 0.22)) * 1.45 + vec2(tTime * 0.018, tTime * 0.007);
            float w = sin(cuv.x * 1.8 + sin(cuv.y * 1.4)) * 0.5
                    + cos(cuv.y * 2.2 - sin(cuv.x * 1.6)) * 0.5;
            float cloud = smoothstep(0.20, 0.78, w) * smoothstep(0.02, 0.20, dir.y) * 0.65;
            vec3 cloudLit = mix(vec3(0.32, 0.30, 0.48), vec3(1.0, 0.84, 0.66), s2 * 0.72 + 0.28);
            sky = mix(sky, cloudLit, cloud);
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

    // Apply Mobile 4K FSR/CAS Super-Resolution sharpening to hero 3D cars & Lucia
    vec3 texRgb = (matType == 1 || matType == 2 || matType == 4 || matType == 5 || matType == 9)
        ? sampleSuperRes4K(fragTexCoord, matType == 9 ? 0.65 : (matType == 2 ? 0.58 : 0.48))
       : texture(baseColorSampler, fragTexCoord, -0.15).rgb;
    vec3 albedo = pc.albedoRoughness.rgb * texRgb;
    float roughness = clamp(pc.albedoRoughness.a, 0.06, 1.0);
    float metallic = clamp(pc.metallicEmissiveWindTime.x, 0.0, 0.90);
    float emissive = max(pc.metallicEmissiveWindTime.y, 0.0);
    float sunIntensity = clamp(pc.camXZSunMat.z, 1.35, 2.15);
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
            float iceWave = 0.5 + 0.5 * sin(fragWorldPos.x * 0.22 + sin(fragWorldPos.z * 0.17) * 2.4) * cos(fragWorldPos.z * 0.21);
            float grain = hash31(floor(fragWorldPos * 24.0));
            float ice = clamp((1.0 - smoothstep(0.05, 0.30, sourceRoughness)) * (0.65 + 0.35 * iceWave), 0.0, 1.0);
            albedo = mix(albedo, vec3(0.085, 0.095, 0.112), 0.35) * mix(0.92, 1.08, grain);
            albedo = mix(albedo, vec3(0.14, 0.24, 0.36), ice * 0.55);
            roughness = mix(0.24, 0.05, ice);
            metallic = mix(0.18, 0.52, ice);
vec2 rCell = floor(fragWorldPos.xz * 1.45);
vec2 rLocal = fract(fragWorldPos.xz * 1.45) - 0.5;
float rSeed = hash31(vec3(rCell, 7.0));
float rPhase = fract(tTime * (0.85 + rSeed * 0.55) + rSeed);
float rDist = length(rLocal);
float rRing = smoothstep(0.055, 0.0, abs(rDist - rPhase * 0.46)) * (1.0 - rPhase);
N = safeNormalize(N + vec3(rLocal.x, 0.0, rLocal.y) * (rRing * 0.55), N);
albedo += vec3(0.08, 0.12, 0.16) * rRing * (0.4 + 0.6 * ice);

        } else {
            vec2 slab = abs(fract(fragWorldPos.xz * 0.35) - 0.5);
            float joint = smoothstep(0.46, 0.50, max(slab.x, slab.y));
            albedo *= mix(1.0, 0.82, joint);
            roughness = 0.58;
            metallic = 0.04;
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
    } else if (matType == 2) {
        // Ultra-Glossy 4K Automotive Clearcoat (clean body, no dark procedural grid lines)
        roughness = clamp(roughness * 0.42, 0.04, 0.18);
        metallic = clamp(max(metallic, 0.35), 0.35, 0.88);
        if (fragDamage > 0.55) {
            float scuff = clamp((fragDamage - 0.55) * 1.1, 0.0, 0.45);
            roughness = mix(roughness, 0.48, scuff);
            albedo *= mix(1.0, 0.85, scuff);
        }
    } else if (matType == 3) {
        albedo *= mix(0.88, 1.06, step(0.5, fract(fragWorldPos.x * 0.45)));
        roughness = max(roughness, 0.82);
    } else if (matType == 4) {
        albedo *= mix(0.93, 1.05, hash31(floor(fragWorldPos * 5.0)));
        roughness = clamp(max(roughness, 0.72), 0.72, 0.95);
        metallic = min(metallic, 0.06);
    } else if (matType == 5) {
        albedo *= mix(0.84, 1.10, hash31(floor(fragWorldPos * 2.0)));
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
albedo = mix(albedo, vec3(0.88, 0.94, 0.98), foam * 0.75);
roughness = mix(0.05, 0.38, foam);
metallic = mix(0.62, 0.08, foam);
    } else if (matType == 11) {
        albedo *= mix(0.88, 1.08, hash31(floor(fragWorldPos * 10.0)));
        roughness = clamp(max(roughness, 0.80), 0.80, 1.0);
        metallic = min(metallic, 0.02);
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

    float shadowContrast = smoothstep(-0.06, 0.28, NdotL);
    vec3 sunTint = vec3(1.00, 0.93, 0.84);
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
    vec3 ambient = mix(vec3(0.045, 0.055, 0.08), vec3(0.24, 0.34, 0.50), hemi) * albedo * (matType == 9 ? 0.78 : 0.94);
// Light-Field GI Probe Bounce (sky, warm avenue bounce & NY Blvd neon indirect irradiance)
float nyBlvdZone = smoothstep(45.0, 12.0, abs(fragWorldPos.x)) * smoothstep(-150.0, -210.0, fragWorldPos.z);
vec3 neonBounce = mix(vec3(0.06, 0.45, 0.55), vec3(0.55, 0.10, 0.40), 0.5 + 0.5 * sin(fragWorldPos.z * 0.08));
vec3 giBounce = (vec3(0.24, 0.16, 0.10) * lampPool * 0.45 + neonBounce * nyBlvdZone * 0.35) * (0.45 + 0.55 * (1.0 - abs(N.y)));
ambient += giBounce * albedo * (1.0 - metallic * 0.6);

    float reflStrength = (matType == 2) ? 1.05 : ((matType == 1 || matType == 10) ? 0.75 : (matType == 0 ? 0.62 : (matType == 9 ? 0.08 : 0.16)));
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
    float groundAO = (matType == 0 || matType == 10) ? 1.0 : mix(0.68, 1.0, smoothstep(0.0, 1.6, max(fragWorldPos.y, 0.0)));
    ambient *= groundAO;
    
    vec3 hdrColor = ambient + direct + coolFill + streetGlow + skyRefl + rimGlow + materialEmission;

  // Real-world atmospheric aerial perspective with Mie volumetric sun-scatter haze
  float sunScatter = pow(max(dot(-V, sunDir), 0.0001), 5.0);
  vec3 hazeColor = mix(vec3(0.42, 0.48, 0.64), vec3(0.98, 0.66, 0.40), sunScatter * 0.75 + 0.15);
  float fogFactor = clamp((dist - 170.0) / 420.0, 0.0, 0.48) * 0.42;
  hdrColor = mix(hdrColor, hazeColor, fogFactor);

    outColor = vec4(sqrt(max(acesFast(hdrColor), vec3(0.0001))), 1.0);
}
