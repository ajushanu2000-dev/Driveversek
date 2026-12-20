#version 450

precision mediump float;

layout(location = 0) in mediump vec3 fragWorldNormal;
layout(location = 1) in highp vec3 fragWorldPos;
layout(location = 2) in mediump vec2 fragTexCoord;
layout(location = 3) in mediump float fragDamage;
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

const float PI = 3.14159265;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0005);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0005);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    float t = clamp(1.0 - cosTheta, 0.0, 1.0);
    float t2 = t * t;
    return F0 + (1.0 - F0) * (t2 * t2 * t);
}

vec3 safeNormalize(vec3 value, vec3 fallback) {
    float m2 = dot(value, value);
    if (!(m2 > 1.0e-8)) return fallback;
    return value * inversesqrt(m2);
}

vec3 acesFilmicToneMap(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    float clearcoat = clamp((packed - float(matType)) * 2.0, 0.0, 1.0);
    highp vec3 camPos = vec3(pc.camXZSunMat.x, 3.2, pc.camXZSunMat.y);
    // Realistic Dual-Light Setup: warm key sun + soft cool sky fill
    vec3 sunDir  = safeNormalize(vec3( 0.54, 0.72, -0.44), vec3(0.0, 1.0, 0.0));
    vec3 fillDir = safeNormalize(vec3(-0.62, 0.37,  0.68), vec3(0.0, 1.0, 0.0));
    float tTime = pc.metallicEmissiveWindTime.w;

    // GTA 6 Vice City Golden-Hour Sky Dome + Glowing Sun + Moving Clouds
    if (matType == 12) {
        vec3 dir = safeNormalize(fragWorldPos, vec3(0.0, 1.0, 0.0));
        float h = clamp(dir.y, 0.0, 1.0);
        vec3 horizon = vec3(0.96, 0.56, 0.34);
        vec3 viceBand = vec3(0.36, 0.44, 0.74);
        vec3 zenith = vec3(0.06, 0.22, 0.56);
        vec3 sky = mix(horizon, viceBand, smoothstep(0.0, 0.26, h));
        sky = mix(sky, zenith, smoothstep(0.20, 0.78, h));

        float sunAmt = max(dot(dir, sunDir), 0.0001);
        float sunGlow = pow(sunAmt, 10.0);
        float sunDisk = smoothstep(0.9960, 0.9992, sunAmt);
        sky += vec3(1.0, 0.64, 0.32) * sunGlow * 0.65;
        sky += vec3(1.0, 0.96, 0.84) * sunDisk * 2.4;

        if (dir.y > 0.02) {
            vec2 cuv = (dir.xz / (dir.y + 0.22)) * 1.45 + vec2(tTime * 0.018, tTime * 0.007);
            float w = sin(cuv.x * 1.8 + sin(cuv.y * 1.4)) * 0.5
                    + cos(cuv.y * 2.2 - sin(cuv.x * 1.6)) * 0.5;
            float cloud = smoothstep(0.20, 0.78, w) * smoothstep(0.02, 0.20, dir.y) * 0.68;
            vec3 cloudLit = mix(vec3(0.46, 0.42, 0.58), vec3(1.0, 0.88, 0.74), pow(sunAmt, 2.0) * 0.72 + 0.28);
            sky = mix(sky, cloudLit, cloud);
        }
        vec3 mappedSky = acesFilmicToneMap(sky);
        outColor = vec4(pow(max(mappedSky, vec3(0.0001)), vec3(0.4545)), 1.0);
        return;
    }

    // Grounded 3D Contact Shadow Pad under cars & Lucia
    if (pc.metallicEmissiveWindTime.y < -0.5) {
        outColor = vec4(0.02, 0.024, 0.032, 1.0);
        return;
    }

    vec3 N = safeNormalize(fragWorldNormal, vec3(0.0, 1.0, 0.0));
    vec3 V = safeNormalize(camPos - fragWorldPos, vec3(0.0, 0.0, 1.0));
    vec3 L = sunDir;
    vec3 H = safeNormalize(L + V, N);

    vec4 texSample = texture(baseColorSampler, fragTexCoord);
    vec3 albedo = pc.albedoRoughness.rgb * texSample.rgb;
    float roughness = clamp(pc.albedoRoughness.a, 0.06, 1.0);
    float metallic = clamp(pc.metallicEmissiveWindTime.x, 0.0, 0.90);
    float emissive = max(pc.metallicEmissiveWindTime.y, 0.0);
    float sunIntensity = clamp(pc.camXZSunMat.z, 1.45, 2.25);
    vec3 skyColor = vec3(0.54, 0.68, 0.88) * 0.42;
    vec3 materialEmission = albedo * emissive;
    float sourceRoughness = pc.albedoRoughness.a;

    if (matType == 0) {
        // Crisp Dark Asphalt (#1c2028) while preserving bright painted road/crosswalk lines!
        float luma = dot(albedo, vec3(0.299, 0.587, 0.114));
        if (luma < 0.42) {
            float ice = 1.0 - smoothstep(0.06, 0.16, sourceRoughness);
            float asphaltGrain = hash31(floor(fragWorldPos * 14.0));
            albedo = mix(albedo, vec3(0.11, 0.125, 0.145), 0.35) * mix(0.88, 1.12, asphaltGrain);
            albedo = mix(albedo, vec3(0.09, 0.13, 0.19), ice * 0.40);
            roughness = mix(0.62 + (asphaltGrain - 0.5) * 0.08, 0.10, ice);
            metallic = mix(0.04, 0.35, ice);
        } else {
            // Crisp white/yellow painted lane markings & crosswalk bars
            roughness = 0.55;
            metallic = 0.02;
        }
    } else if (matType == 1) {
        // World-space 4K Architectural Curtain-Wall Glass Skyscrapers (consistent floor scale!)
        if (abs(N.y) > 0.65) {
            albedo = vec3(0.15, 0.17, 0.21) * mix(0.90, 1.10, hash31(floor(fragWorldPos * 2.5)));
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
                albedo = vec3(0.05, 0.09, 0.15);
                roughness = 0.52;
                metallic = 0.42;
            } else if (mullion) {
                albedo = vec3(0.28, 0.33, 0.40);
                roughness = 0.32;
                metallic = 0.72;
            } else {
                float skyFacing = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
                if (seed < 0.24) {
                    albedo = (cell.y > 0.72) ? vec3(0.98, 0.92, 0.60) : vec3(0.68, 0.86, 0.96);
                    materialEmission += albedo * 0.34;
                    roughness = 0.14;
                    metallic = 0.28;
                } else if (seed < 0.58) {
                    albedo = mix(vec3(0.03, 0.36, 0.58), vec3(0.18, 0.62, 0.88), skyFacing * 0.65);
                    roughness = 0.09;
                    metallic = 0.72;
                } else {
                    albedo = mix(vec3(0.07, 0.16, 0.27), vec3(0.15, 0.30, 0.48), skyFacing * 0.5);
                    roughness = 0.12;
                    metallic = 0.62;
                }
            }
        }
    } else if (matType == 2) {
        // Glossy 4K Car Clearcoat + Crash Cracks/Scrapes
        roughness = clamp(roughness * 0.58, 0.06, 0.26);
        if (fragDamage > 0.05) {
            float crackNoise = abs(sin(fragWorldPos.x * 26.0 + fragWorldPos.y * 19.0) *
                                   cos(fragWorldPos.z * 23.0 - fragWorldPos.y * 14.0));
            float crackLine = smoothstep(0.08, 0.015, crackNoise) * fragDamage;
            float scrape = hash31(floor(fragWorldPos * 30.0)) * fragDamage * 0.35;
            albedo = mix(albedo, vec3(0.05, 0.05, 0.06), clamp(crackLine * 0.9 + scrape, 0.0, 0.85));
            roughness = mix(roughness, 0.88, clamp(crackLine + scrape, 0.0, 0.9));
            metallic = mix(metallic, 0.15, crackLine);
        }
    } else if (matType == 3) {
        albedo *= mix(0.88, 1.06, step(0.5, fract(fragWorldPos.x * 0.45)));
        roughness = max(roughness, 0.82);
    } else if (matType == 4) {
        // Clean Architectural Limestone / Concrete / Sidewalks (NO fake glowing windows!)
        float stoneGrain = hash31(floor(fragWorldPos * 6.0));
        albedo *= mix(0.92, 1.06, stoneGrain);
        roughness = clamp(max(roughness, 0.72), 0.72, 0.95);
        metallic = min(metallic, 0.06);
    } else if (matType == 5) {
        albedo *= mix(0.84, 1.10, hash31(floor(fragWorldPos * 2.0)));
    } else if (matType == 8) {
        // Rich dark rubber tire + tread contrast
        float tread = sin(fragTexCoord.y * 55.0 + fragTexCoord.x * 18.0) * 0.5 + 0.5;
        vec3 baseRubber = max(albedo, vec3(0.045, 0.048, 0.054));
        albedo = baseRubber * mix(0.76, 1.14, tread);
        roughness = 0.80;
        metallic = 0.06;
    } else if (matType == 9) {
        // 4K 3D Character Skin & Fabric: rich 3D normal-based shading depth (NO flat PNG washout!)
        roughness = clamp(max(roughness, 0.52), 0.52, 0.82);
        metallic = min(metallic, 0.04);
    } else if (matType == 10) {
        float ripple = sin(fragWorldPos.x * 1.4 + tTime * 1.5) * cos(fragWorldPos.z * 1.4 - tTime) * 0.5 + 0.5;
        albedo *= mix(0.82, 1.18, ripple);
        roughness = 0.08;
        metallic = 0.52;
    } else if (matType == 11) {
        albedo *= mix(0.88, 1.08, hash31(floor(fragWorldPos * 12.0)));
        roughness = clamp(max(roughness, 0.80), 0.80, 1.0);
        metallic = min(metallic, 0.02);
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotFill = max(dot(N, fillDir), 0.0);

    // Balanced Realistic 3D Sunlight + Rich Shadow Depth + Subtle Cool Sky Fill
    float shadowContrast = smoothstep(0.0, 0.22, NdotL);
    vec3 sunTint = vec3(1.00, 0.95, 0.88);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 direct = (kD * albedo / PI + specular) * sunTint * (sunIntensity * 1.15) * NdotL * shadowContrast;
    vec3 coolFill = (kD * albedo / PI) * vec3(0.32, 0.62, 0.92) * 0.20 * NdotFill;

    // Subtle 3D rim accent for character & car silhouette separation
    float rim = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.5) * smoothstep(0.0, 0.45, 1.0 - NdotL);
    vec3 rimGlow = vec3(1.0, 0.80, 0.60) * rim * (matType == 2 ? 0.22 : (matType == 9 ? 0.16 : 0.06));

    if (clearcoat > 0.01 || matType == 2) {
        float coatWeight = matType == 2 ? max(clearcoat, 0.72) : clearcoat;
        float Dc = distributionGGX(N, H, 0.05);
        float Fc = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);
        direct += vec3(Dc * Fc * coatWeight * 0.42) * sunTint * sunIntensity * NdotL;
    }

    float hemi = N.y * 0.5 + 0.5;
    vec3 groundBounce = vec3(0.09, 0.10, 0.14) * 0.36;
    vec3 ambient = mix(groundBounce, skyColor, hemi) * albedo * (matType == 9 ? 0.72 : 0.85);

    float reflStrength = (matType == 1 || matType == 2 || matType == 10) ? 0.58 : (matType == 9 ? 0.10 : 0.18);
    float reflY = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
    vec3 envReflColor = mix(vec3(0.14, 0.20, 0.32), vec3(0.86, 0.72, 0.58), reflY);
    vec3 skyRefl = envReflColor * fresnelSchlick(NdotV, F0) * (1.0 - roughness) * reflStrength;

    vec3 hdrColor = ambient + direct + coolFill + skyRefl + rimGlow + materialEmission;

    // Clean subtle distant haze (never washes out Downtown or Lucia!)
    float dist = length(camPos - fragWorldPos);
    float fogFactor = clamp((dist - 220.0) / 460.0, 0.0, 0.30) * 0.24;
    vec3 fogColor = vec3(0.70, 0.64, 0.72);
    hdrColor = mix(hdrColor, fogColor, fogFactor);

    vec3 mapped = acesFilmicToneMap(hdrColor);
    outColor = vec4(pow(max(mapped, vec3(0.0001)), vec3(0.4545)), 1.0);
}
