#version 450

layout(location = 0) in vec3 fragWorldNormal;
layout(location = 1) in vec3 fragWorldPos;
layout(location = 2) in vec2 fragTexCoord;
layout(set = 0, binding = 0) uniform sampler2D baseColorSampler;

// Strictly 128 bytes (Vulkan 1.1 Android GPU guaranteed minimum)
layout(push_constant) uniform PushConstants {
    mat4 mvp;
    vec4 worldPosYaw;                 // pos.x, pos.y, pos.z, yawRad
    vec4 albedoRoughness;             // rgb + roughness
    vec4 metallicEmissiveWindTime;    // metallic, emissive, windStrength, elapsedTime
    vec4 camXZSunMat;                 // camX, camZ, sunIntensity, packed(matType + clearcoat*0.5)
} pc;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float noise3D(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash31(i + vec3(0,0,0));
    float n100 = hash31(i + vec3(1,0,0));
    float n010 = hash31(i + vec3(0,1,0));
    float n110 = hash31(i + vec3(1,1,0));
    float n001 = hash31(i + vec3(0,0,1));
    float n101 = hash31(i + vec3(1,0,1));
    float n011 = hash31(i + vec3(0,1,1));
    float n111 = hash31(i + vec3(1,1,1));
    return mix(
        mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
        mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y),
        f.z
    );
}

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 safeNormalize(vec3 value, vec3 fallback) {
    float magnitudeSquared = dot(value, value);
    if (!(magnitudeSquared > 1.0e-12)) return fallback;
    return value * inversesqrt(magnitudeSquared);
}

vec3 acesFilmicToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 N = safeNormalize(fragWorldNormal, vec3(0.0, 1.0, 0.0));
    vec3 camPos = vec3(pc.camXZSunMat.x, 4.5, pc.camXZSunMat.y);
    vec3 V = safeNormalize(camPos - fragWorldPos, vec3(0.0, 0.0, 1.0));
    vec3 L = safeNormalize(vec3(0.45, 0.80, 0.35), vec3(0.0, 1.0, 0.0));
    vec3 H = safeNormalize(L + V, N);

    vec3 texRgb = texture(baseColorSampler, fragTexCoord).rgb;
    vec3 albedo = pc.albedoRoughness.rgb * texRgb;
    float roughness = clamp(pc.albedoRoughness.a, 0.06, 1.0);
    float metallic = clamp(pc.metallicEmissiveWindTime.x, 0.0, 0.85);
    float emissive = pc.metallicEmissiveWindTime.y;
    float sunIntensity = max(pc.camXZSunMat.z, 1.45);
    vec3 skyColor = vec3(0.68, 0.82, 1.00) * 0.82;
    vec3 materialEmission = albedo * emissive;

    float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    float clearcoat = clamp((packed - float(matType)) * 2.0, 0.0, 1.0);
    float sourceRoughness = pc.albedoRoughness.a;

    float micro = noise3D(fragWorldPos * 14.0);
    float fine = noise3D(fragWorldPos * 42.0);
    if (matType == 0) {
        float ice = 1.0 - smoothstep(0.06, 0.16, sourceRoughness);
        float asphaltGrain = noise3D(fragWorldPos * 96.0);
        albedo *= mix(0.90, 1.10, asphaltGrain) * mix(0.97, 1.03, micro);
        albedo = mix(albedo, vec3(0.12, 0.22, 0.29), ice * 0.42);
        roughness = mix(clamp(min(roughness, 0.24) + (fine - 0.5) * 0.045,
                              0.12, 0.28), 0.075, ice);
        metallic = mix(max(metallic, 0.12), 0.46, ice);
        N = safeNormalize(N + vec3(asphaltGrain - 0.5, 0.0, micro - 0.5) * 0.025, N);
    } else if (matType == 1) {
        vec2 facadePosition;
        if (abs(N.y) < 0.55) {
            facadePosition = abs(N.x) > abs(N.z)
                ? vec2(fragWorldPos.z, fragWorldPos.y)
                : vec2(fragWorldPos.x, fragWorldPos.y);
        } else {
            facadePosition = fragWorldPos.xz;
        }
        vec2 windowGrid = facadePosition * vec2(0.32, 0.28);
        vec2 windowCell = fract(windowGrid);
        bool isMullion = windowCell.x < 0.045 || windowCell.x > 0.955 ||
                         windowCell.y < 0.065 || windowCell.y > 0.935;
        float windowSeed = hash31(vec3(floor(windowGrid), 0.0));
        float litWindow = step(0.84, windowSeed);
        if (isMullion) {
            albedo = mix(albedo, vec3(0.42, 0.48, 0.54), 0.78);
            roughness = 0.24;
            metallic = 0.82;
        } else {
            float skyFacing = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
            vec3 skySheen = mix(vec3(0.25, 0.39, 0.56), skyColor, skyFacing);
            vec3 glazing = mix(vec3(0.28, 0.48, 0.66), skySheen, 0.62);
            albedo = mix(albedo, glazing, 0.72);
            roughness = 0.11;
            metallic = 0.48;
            materialEmission += vec3(1.0, 0.56, 0.27) * litWindow * 0.28;
        }
    } else if (matType == 2) {
        albedo *= mix(0.96, 1.05, fine);
        roughness = clamp(roughness * 0.78, 0.08, 0.38);
    } else if (matType == 3) {
        float stripe = step(0.5, fract(fragWorldPos.x * 0.12));
        albedo *= mix(0.90, 1.08, stripe) * mix(0.88, 1.14, fine);
        N = safeNormalize(N + vec3(fine - 0.5, 0.0, micro - 0.5) * 0.14, N);
    } else if (matType == 4) {
        vec2 block = fract(vec2(fragWorldPos.x + fragWorldPos.z, fragWorldPos.y) * 0.65);
        float mortar = (block.x < 0.05 || block.y < 0.06) ? 0.75 : 1.0;
        albedo *= mortar * mix(0.90, 1.08, micro);
        N = safeNormalize(N + vec3(micro - 0.5, fine - 0.5, 0.0) * 0.12, N);
    } else if (matType == 5) {
        vec3 vox = floor(fragWorldPos * 2.0);
        albedo *= mix(0.88, 1.14, hash31(vox));
    } else if (matType == 8) {
        float tread = sin(fragWorldPos.y * 45.0 + fragWorldPos.z * 45.0) * 0.5 + 0.5;
        albedo *= mix(0.78, 1.10, tread);
        roughness = 0.72;
    } else if (matType == 10) {
        float ripple = noise3D(vec3(fragWorldPos.x * 0.35,
                                    pc.metallicEmissiveWindTime.w * 0.05,
                                    fragWorldPos.z * 0.35));
        albedo *= mix(0.82, 1.18, ripple);
        roughness = 0.11;
        metallic = 0.42;
    } else if (matType == 11) {
        float sandGrain = noise3D(fragWorldPos * 18.0);
        float fineGrain = noise3D(fragWorldPos * 72.0);
        albedo *= mix(0.88, 1.08, sandGrain) * mix(0.96, 1.04, fineGrain);
        roughness = clamp(max(roughness, 0.78), 0.78, 1.0);
        metallic = min(metallic, 0.02);
        N = safeNormalize(N + vec3(sandGrain - 0.5, fineGrain - 0.5,
                                   sandGrain - 0.5) * 0.045, N);
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 direct = (kD * albedo / PI + specular) * vec3(1.0, 0.97, 0.92) * sunIntensity * NdotL;

    if (clearcoat > 0.01) {
        float Dc = distributionGGX(N, H, 0.06);
        float Fc = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);
        direct += vec3(Dc * Fc * clearcoat * 0.35) * sunIntensity * NdotL;
    }

    // Bright daytime hemisphere ambient + sky reflection so shaded building/car faces never turn black
    float hemi = N.y * 0.5 + 0.5;
    vec3 groundColor = vec3(0.42, 0.40, 0.36) * 0.62;
    vec3 ambient = mix(groundColor, skyColor, hemi) * albedo;
    if (matType == 4) {
        float daytimeFill = clamp((sunIntensity - 1.45) / 0.95, 0.0, 1.0);
        ambient *= mix(1.05, 1.45, daytimeFill);
    }
    vec3 skyRefl = skyColor * fresnelSchlick(NdotV, F0) * (1.0 - roughness) * 0.55;

    vec3 hdrColor = ambient + direct + skyRefl + materialEmission;

    float dist = length(camPos - fragWorldPos);
    float fogFactor = clamp((dist - 220.0) / 1050.0, 0.0, 0.55) * 0.30;
    vec3 fogColor = vec3(0.56, 0.74, 0.94);
    hdrColor = mix(hdrColor, fogColor, fogFactor);

    vec3 mapped = acesFilmicToneMap(hdrColor);
    vec3 srgb = pow(mapped, vec3(1.0 / 2.2));
    outColor = vec4(srgb, 1.0);
}
