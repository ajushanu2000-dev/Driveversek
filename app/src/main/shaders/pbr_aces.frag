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
    vec3 sunDir = safeNormalize(vec3(-0.58, 0.34, -0.74), vec3(0.0, 1.0, 0.0));
    float tTime = pc.metallicEmissiveWindTime.w;

    // GTA 6 Vice City Golden-Hour Sky Dome + Glowing Sun + Volumetric-Style Moving Clouds
    if (matType == 12) {
        vec3 dir = safeNormalize(fragWorldPos, vec3(0.0, 1.0, 0.0));
        float h = clamp(dir.y, 0.0, 1.0);
        vec3 horizon = vec3(1.00, 0.50, 0.28);
        vec3 viceBand = vec3(0.62, 0.30, 0.58);
        vec3 zenith = vec3(0.05, 0.13, 0.42);
        vec3 sky = mix(horizon, viceBand, smoothstep(0.0, 0.22, h));
        sky = mix(sky, zenith, smoothstep(0.16, 0.78, h));

        float sunAmt = max(dot(dir, sunDir), 0.0001);
        float sunGlow = pow(sunAmt, 9.0);
        float sunDisk = smoothstep(0.9960, 0.9992, sunAmt);
        sky += vec3(1.0, 0.52, 0.22) * sunGlow * 0.80;
        sky += vec3(1.0, 0.95, 0.80) * sunDisk * 3.0;

        if (dir.y > 0.02) {
            vec2 cuv = (dir.xz / (dir.y + 0.20)) * 1.45 + vec2(tTime * 0.020, tTime * 0.008);
            float w = sin(cuv.x * 1.8 + sin(cuv.y * 1.4)) * 0.5
                    + cos(cuv.y * 2.2 - sin(cuv.x * 1.6)) * 0.5;
            float cloud = smoothstep(0.18, 0.78, w) * smoothstep(0.02, 0.20, dir.y) * 0.78;
            vec3 cloudLit = mix(vec3(0.36, 0.22, 0.44), vec3(1.0, 0.72, 0.50), pow(sunAmt, 2.0) * 0.75 + 0.25);
            sky = mix(sky, cloudLit, cloud);
        }
        vec3 mappedSky = acesFilmicToneMap(sky);
        outColor = vec4(pow(max(mappedSky, vec3(0.0001)), vec3(0.4545)), 1.0);
        return;
    }

    // Grounded 3D Contact Shadow Pad under cars & Lucia
    if (pc.metallicEmissiveWindTime.y < -0.5) {
        outColor = vec4(0.03, 0.032, 0.042, 1.0);
        return;
    }

    vec3 N = safeNormalize(fragWorldNormal, vec3(0.0, 1.0, 0.0));
    vec3 V = safeNormalize(camPos - fragWorldPos, vec3(0.0, 0.0, 1.0));
    vec3 L = sunDir;
    vec3 H = safeNormalize(L + V, N);

    vec3 texRgb = texture(baseColorSampler, fragTexCoord).rgb;
    vec3 albedo = pc.albedoRoughness.rgb * texRgb;
    float roughness = clamp(pc.albedoRoughness.a, 0.06, 1.0);
    float metallic = clamp(pc.metallicEmissiveWindTime.x, 0.0, 0.90);
    float emissive = max(pc.metallicEmissiveWindTime.y, 0.0);
    float sunIntensity = max(pc.camXZSunMat.z, 1.95);
    vec3 skyColor = vec3(0.76, 0.52, 0.56) * 0.65;
    vec3 materialEmission = albedo * emissive;
    float sourceRoughness = pc.albedoRoughness.a;

    if (matType == 0) {
        // Deep dark wet GTA 6 asphalt with crisp golden-hour sheen
        float ice = 1.0 - smoothstep(0.06, 0.16, sourceRoughness);
        float asphaltGrain = hash31(floor(fragWorldPos * 24.0 + vec3(fragTexCoord * 40.0, 0.0)));
        albedo *= mix(0.42, 0.56, asphaltGrain);
        albedo = mix(albedo, vec3(0.08, 0.12, 0.18), ice * 0.45);
        roughness = mix(clamp(min(roughness, 0.22) + (asphaltGrain - 0.5) * 0.04, 0.08, 0.26), 0.06, ice);
        metallic = mix(max(metallic, 0.20), 0.52, ice);
    } else if (matType == 1) {
        // Rich 3D glass skyscraper facade preserving real 4K GLB texture + crisp mullions & sunset glow
        vec2 uvGrid = fragTexCoord * vec2(12.0, 18.0);
        vec2 windowCell = fract(uvGrid);
        bool isMullion = windowCell.x < 0.05 || windowCell.x > 0.95 || windowCell.y < 0.06 || windowCell.y > 0.94;
        float litWindow = step(0.82, hash31(vec3(floor(uvGrid), floor(fragWorldPos.x * 0.05))));
        if (isMullion) {
            albedo *= 0.42;
            roughness = 0.30;
            metallic = 0.72;
        } else {
            float skyFacing = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
            vec3 glazing = mix(vec3(0.14, 0.22, 0.36), vec3(0.95, 0.58, 0.40), skyFacing * 0.55);
            albedo = mix(albedo * 0.78, glazing, 0.32);
            roughness = 0.12;
            metallic = 0.52;
            materialEmission += vec3(1.0, 0.62, 0.26) * litWindow * 0.36;
        }
    } else if (matType == 2) {
        // Glossy Car Clearcoat + Crash Cracks/Scrapes
        roughness = clamp(roughness * 0.65, 0.05, 0.30);
        if (fragDamage > 0.05) {
            float crackNoise = abs(sin(fragWorldPos.x * 26.0 + fragWorldPos.y * 19.0) *
                                   cos(fragWorldPos.z * 23.0 - fragWorldPos.y * 14.0));
            float crackLine = smoothstep(0.08, 0.015, crackNoise) * fragDamage;
            float scrape = hash31(floor(fragWorldPos * 30.0)) * fragDamage * 0.35;
            albedo = mix(albedo, vec3(0.06, 0.06, 0.07), clamp(crackLine * 0.9 + scrape, 0.0, 0.85));
            roughness = mix(roughness, 0.88, clamp(crackLine + scrape, 0.0, 0.9));
            metallic = mix(metallic, 0.15, crackLine);
        }
    } else if (matType == 3) {
        albedo *= mix(0.86, 1.06, step(0.5, fract(fragTexCoord.x * 8.0)));
    } else if (matType == 4) {
        vec2 block = fract(fragTexCoord * 8.0);
        albedo *= (block.x < 0.05 || block.y < 0.06) ? 0.68 : 0.92;
    } else if (matType == 5) {
        albedo *= mix(0.82, 1.12, hash31(floor(fragWorldPos * 2.0)));
    } else if (matType == 8) {
        // Rich dark rubber tire + tread contrast
        float tread = sin(fragTexCoord.y * 55.0 + fragTexCoord.x * 18.0) * 0.5 + 0.5;
        vec3 baseRubber = max(albedo, vec3(0.05, 0.054, 0.060));
        albedo = baseRubber * mix(0.74, 1.16, tread);
        roughness = 0.78;
        metallic = 0.08;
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

    // Strong 3D GTA 6 sunlight vs. deep cool shadow contrast (no flat 2D washout!)
    float shadowContrast = smoothstep(0.0, 0.28, NdotL);
    vec3 sunTint = vec3(1.00, 0.78, 0.54);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 direct = (kD * albedo / PI + specular) * sunTint * (sunIntensity * 1.35) * NdotL * shadowContrast;

    // Crisp rim lighting for GTA 6 character & car silhouette pop
    float rim = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.0) * smoothstep(0.0, 0.45, 1.0 - NdotL);
    vec3 rimGlow = vec3(1.0, 0.60, 0.40) * rim * (matType == 2 ? 0.30 : (matType == 9 ? 0.22 : 0.12));

    if (clearcoat > 0.01 || matType == 2) {
        float coatWeight = matType == 2 ? max(clearcoat, 0.75) : clearcoat;
        float Dc = distributionGGX(N, H, 0.05);
        float Fc = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);
        direct += vec3(Dc * Fc * coatWeight * 0.48) * sunTint * sunIntensity * NdotL;
    }

    float hemi = N.y * 0.5 + 0.5;
    vec3 groundBounce = vec3(0.11, 0.14, 0.24) * 0.44;
    vec3 ambient = mix(groundBounce, skyColor, hemi) * albedo;
    float reflY = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
    vec3 envReflColor = mix(vec3(0.22, 0.18, 0.36), vec3(1.0, 0.64, 0.42), reflY);
    vec3 skyRefl = envReflColor * fresnelSchlick(NdotV, F0) * (1.0 - roughness) * 0.72;

    vec3 hdrColor = ambient + direct + skyRefl + rimGlow + materialEmission;

    // Subtle distant aerial perspective (only far away, never washes out Downtown!)
    float dist = length(camPos - fragWorldPos);
    float fogFactor = clamp((dist - 180.0) / 380.0, 0.0, 0.40) * 0.32;
    vec3 fogColor = vec3(0.84, 0.48, 0.44);
    hdrColor = mix(hdrColor, fogColor, fogFactor);

    vec3 mapped = acesFilmicToneMap(hdrColor);
    outColor = vec4(pow(max(mapped, vec3(0.0001)), vec3(0.4545)), 1.0);
}
