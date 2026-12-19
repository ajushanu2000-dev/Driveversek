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
    vec4 metallicEmissiveWindTime;    // metallic, emissive, windStrength / car damage, elapsedTime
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
    highp vec3 camPos = vec3(pc.camXZSunMat.x, 4.5, pc.camXZSunMat.y);
    vec3 sunDir = safeNormalize(vec3(-0.60, 0.28, -0.75), vec3(0.0, 1.0, 0.0));
    float tTime = pc.metallicEmissiveWindTime.w;

    // GTA 6 Vice City Golden-Hour Sky Dome + Volumetric-Style Moving Clouds
    if (matType == 12) {
        vec3 dir = safeNormalize(fragWorldPos - camPos, vec3(0.0, 1.0, 0.0));
        float h = clamp(dir.y, 0.0, 1.0);
        vec3 horizon = vec3(1.00, 0.56, 0.34);
        vec3 viceBand = vec3(0.72, 0.38, 0.62);
        vec3 zenith = vec3(0.07, 0.16, 0.46);
        vec3 sky = mix(horizon, viceBand, smoothstep(0.0, 0.24, h));
        sky = mix(sky, zenith, smoothstep(0.18, 0.82, h));

        float sunAmt = max(dot(dir, sunDir), 0.0001);
        float sunGlow = pow(sunAmt, 10.0);
        float sunDisk = smoothstep(0.9965, 0.9993, sunAmt);
        sky += vec3(1.0, 0.54, 0.26) * sunGlow * 0.72;
        sky += vec3(1.0, 0.94, 0.78) * sunDisk * 2.6;

        if (dir.y > 0.03) {
            vec2 cuv = (dir.xz / (dir.y + 0.22)) * 1.4 + vec2(tTime * 0.022, tTime * 0.009);
            float w = sin(cuv.x * 1.7 + sin(cuv.y * 1.3)) * 0.5
                    + cos(cuv.y * 2.1 - sin(cuv.x * 1.5)) * 0.5;
            float cloud = smoothstep(0.22, 0.82, w) * smoothstep(0.03, 0.22, dir.y) * 0.76;
            vec3 cloudLit = mix(vec3(0.42, 0.28, 0.48), vec3(1.0, 0.76, 0.56), pow(sunAmt, 2.2) * 0.72 + 0.28);
            sky = mix(sky, cloudLit, cloud);
        }
        vec3 mappedSky = acesFilmicToneMap(sky);
        outColor = vec4(pow(max(mappedSky, vec3(0.0001)), vec3(0.4545)), 1.0);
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
    float emissive = pc.metallicEmissiveWindTime.y;
    float sunIntensity = max(pc.camXZSunMat.z, 1.70);
    vec3 skyColor = vec3(0.98, 0.64, 0.52) * 0.85;
    vec3 materialEmission = albedo * emissive;
    float sourceRoughness = pc.albedoRoughness.a;

    if (matType == 0) {
        // Mirror-wet / icy GTA 6 asphalt with subtle aggregate grain
        float ice = 1.0 - smoothstep(0.06, 0.16, sourceRoughness);
        float asphaltGrain = hash31(floor(fragWorldPos * 28.0));
        albedo *= mix(0.90, 1.08, asphaltGrain);
        albedo = mix(albedo, vec3(0.14, 0.20, 0.29), ice * 0.48);
        roughness = mix(clamp(min(roughness, 0.20) + (asphaltGrain - 0.5) * 0.04, 0.08, 0.24), 0.06, ice);
        metallic = mix(max(metallic, 0.18), 0.55, ice);
    } else if (matType == 1) {
        // GTA 6 glass skyscraper facade with warm sunset interior lights
        vec2 facadePosition = (abs(N.y) < 0.55)
            ? (abs(N.x) > abs(N.z) ? vec2(fragWorldPos.z, fragWorldPos.y) : vec2(fragWorldPos.x, fragWorldPos.y))
            : fragWorldPos.xz;
        vec2 windowGrid = facadePosition * vec2(0.32, 0.28);
        vec2 windowCell = fract(windowGrid);
        bool isMullion = windowCell.x < 0.045 || windowCell.x > 0.955 || windowCell.y < 0.065 || windowCell.y > 0.935;
        float litWindow = step(0.80, hash31(vec3(floor(windowGrid), 0.0)));
        if (isMullion) {
            albedo = mix(albedo, vec3(0.34, 0.38, 0.44), 0.78);
            roughness = 0.20;
            metallic = 0.85;
        } else {
            float skyFacing = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
            vec3 glazing = mix(vec3(0.22, 0.34, 0.54), skyColor, skyFacing * 0.78);
            albedo = mix(albedo, glazing, 0.76);
            roughness = 0.08;
            metallic = 0.60;
            materialEmission += vec3(1.0, 0.60, 0.28) * litWindow * 0.42;
        }
    } else if (matType == 2) {
        // Glossy Car Clearcoat + Crash Cracks/Scrapes
        roughness = clamp(roughness * 0.68, 0.05, 0.32);
        if (fragDamage > 0.05) {
            float crackNoise = abs(sin(fragWorldPos.x * 26.0 + fragWorldPos.y * 19.0) *
                                   cos(fragWorldPos.z * 23.0 - fragWorldPos.y * 14.0));
            float crackLine = smoothstep(0.08, 0.015, crackNoise) * fragDamage;
            float scrape = hash31(floor(fragWorldPos * 30.0)) * fragDamage * 0.35;
            albedo = mix(albedo, vec3(0.07, 0.07, 0.08), clamp(crackLine * 0.9 + scrape, 0.0, 0.85));
            roughness = mix(roughness, 0.88, clamp(crackLine + scrape, 0.0, 0.9));
            metallic = mix(metallic, 0.15, crackLine);
        }
    } else if (matType == 3) {
        albedo *= mix(0.90, 1.08, step(0.5, fract(fragWorldPos.x * 0.12)));
    } else if (matType == 4) {
        vec2 block = fract(vec2(fragWorldPos.x + fragWorldPos.z, fragWorldPos.y) * 0.65);
        albedo *= (block.x < 0.05 || block.y < 0.06) ? 0.75 : 1.0;
    } else if (matType == 5) {
        albedo *= mix(0.88, 1.14, hash31(floor(fragWorldPos * 2.0)));
    } else if (matType == 8) {
        // Rich dark rubber tire + subtle tread contrast (always visible & coloured)
        float tread = sin(fragTexCoord.y * 55.0 + fragTexCoord.x * 18.0) * 0.5 + 0.5;
        vec3 baseRubber = max(albedo, vec3(0.055, 0.058, 0.064));
        albedo = baseRubber * mix(0.76, 1.16, tread);
        roughness = 0.76;
        metallic = 0.08;
    } else if (matType == 10) {
        float ripple = sin(fragWorldPos.x * 1.4 + tTime * 1.5) * cos(fragWorldPos.z * 1.4 - tTime) * 0.5 + 0.5;
        albedo *= mix(0.86, 1.16, ripple);
        roughness = 0.08;
        metallic = 0.48;
    } else if (matType == 11) {
        albedo *= mix(0.92, 1.08, hash31(floor(fragWorldPos * 12.0)));
        roughness = clamp(max(roughness, 0.78), 0.78, 1.0);
        metallic = min(metallic, 0.02);
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);

    // GTA 6 realistic soft contact shadow & grounded AO
    float contactAO = mix(0.46, 1.0, smoothstep(0.02, 1.35, fragWorldPos.y));
    float shadowContrast = smoothstep(0.0, 0.24, NdotL);
    vec3 sunTint = vec3(1.00, 0.76, 0.54);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 direct = (kD * albedo / PI + specular) * sunTint * sunIntensity * NdotL * shadowContrast;

    // Crisp rim lighting for GTA 6 character & car silhouette pop
    float rim = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.0) * smoothstep(0.0, 0.4, 1.0 - NdotL);
    vec3 rimGlow = vec3(1.0, 0.62, 0.44) * rim * (matType == 2 ? 0.28 : 0.14);

    if (clearcoat > 0.01 || matType == 2) {
        float coatWeight = matType == 2 ? max(clearcoat, 0.72) : clearcoat;
        float Dc = distributionGGX(N, H, 0.05);
        float Fc = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);
        direct += vec3(Dc * Fc * coatWeight * 0.44) * sunTint * sunIntensity * NdotL;
    }

    float hemi = N.y * 0.5 + 0.5;
    vec3 groundBounce = vec3(0.28, 0.22, 0.32) * 0.52;
    vec3 ambient = mix(groundBounce, skyColor, hemi) * albedo * contactAO;
    float reflY = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
    vec3 envReflColor = mix(vec3(0.36, 0.24, 0.50), vec3(1.0, 0.68, 0.46), reflY);
    vec3 skyRefl = envReflColor * fresnelSchlick(NdotV, F0) * (1.0 - roughness) * 0.76;

    vec3 hdrColor = ambient + direct + skyRefl + rimGlow + materialEmission;

    float dist = length(camPos - fragWorldPos);
    float fogFactor = clamp((dist - 105.0) / 260.0, 0.0, 0.65) * 0.48;
    vec3 fogColor = vec3(0.90, 0.56, 0.46);
    hdrColor = mix(hdrColor, fogColor, fogFactor);

    vec3 mapped = acesFilmicToneMap(hdrColor);
    outColor = vec4(pow(max(mapped, vec3(0.0001)), vec3(0.4545)), 1.0);
}
