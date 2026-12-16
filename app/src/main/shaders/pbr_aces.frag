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
    float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    float clearcoat = clamp((packed - float(matType)) * 2.0, 0.0, 1.0);
    vec3 camPos = vec3(pc.camXZSunMat.x, 4.5, pc.camXZSunMat.y);
    vec3 sunDir = safeNormalize(vec3(-0.62, 0.24, -0.74), vec3(0.0, 1.0, 0.0));
    float tTime = pc.metallicEmissiveWindTime.w;

    // GTA 6 Vice City Sunset Sky Dome + Volumetric Moving Clouds
    if (matType == 12) {
        vec3 dir = safeNormalize(fragWorldPos - camPos, vec3(0.0, 1.0, 0.0));
        float h = clamp(dir.y, 0.0, 1.0);
        vec3 zenith = vec3(0.08, 0.16, 0.44);
        vec3 midSky = vec3(0.56, 0.34, 0.58);
        vec3 horizon = vec3(1.00, 0.56, 0.32);
        vec3 sky = mix(horizon, midSky, smoothstep(0.0, 0.28, h));
        sky = mix(sky, zenith, smoothstep(0.22, 0.85, h));

        float sunAmt = max(dot(dir, sunDir), 0.0);
        sky += vec3(1.0, 0.52, 0.24) * pow(sunAmt, 12.0) * 0.65;
        sky += vec3(1.0, 0.92, 0.72) * smoothstep(0.996, 0.9994, sunAmt) * 2.4;

        if (dir.y > 0.02) {
            vec2 cuv = (dir.xz / max(dir.y + 0.18, 0.18)) * 0.55 + vec2(tTime * 0.012, tTime * 0.005);
            float c1 = noise3D(vec3(cuv * 2.0, 1.3));
            float c2 = noise3D(vec3(cuv * 4.5, 2.7)) * 0.5;
            float cloud = smoothstep(0.72, 1.18, c1 + c2);
            vec3 cloudLit = mix(vec3(0.42, 0.28, 0.44), vec3(1.0, 0.74, 0.54), pow(sunAmt, 2.5) * 0.7 + 0.3);
            sky = mix(sky, cloudLit, cloud * smoothstep(0.02, 0.22, dir.y) * 0.82);
        }
        vec3 mappedSky = acesFilmicToneMap(sky);
        outColor = vec4(pow(mappedSky, vec3(1.0 / 2.2)), 1.0);
        return;
    }

    vec3 N = safeNormalize(fragWorldNormal, vec3(0.0, 1.0, 0.0));
    vec3 V = safeNormalize(camPos - fragWorldPos, vec3(0.0, 0.0, 1.0));
    vec3 L = sunDir;
    vec3 H = safeNormalize(L + V, N);

    vec3 texRgb = texture(baseColorSampler, fragTexCoord).rgb;
    vec3 albedo = pc.albedoRoughness.rgb * texRgb;
    float roughness = clamp(pc.albedoRoughness.a, 0.06, 1.0);
    float metallic = clamp(pc.metallicEmissiveWindTime.x, 0.0, 0.88);
    float emissive = pc.metallicEmissiveWindTime.y;
    float sunIntensity = max(pc.camXZSunMat.z, 1.65);
    vec3 skyColor = vec3(0.96, 0.62, 0.48) * 0.82;
    vec3 materialEmission = albedo * emissive;
    float sourceRoughness = pc.albedoRoughness.a;

    float micro = noise3D(fragWorldPos * 14.0);
    float fine = noise3D(fragWorldPos * 42.0);
    if (matType == 0) {
        float ice = 1.0 - smoothstep(0.06, 0.16, sourceRoughness);
        float asphaltGrain = noise3D(fragWorldPos * 96.0);
        albedo *= mix(0.88, 1.10, asphaltGrain) * mix(0.96, 1.04, micro);
        albedo = mix(albedo, vec3(0.14, 0.20, 0.28), ice * 0.45);
        roughness = mix(clamp(min(roughness, 0.22) + (fine - 0.5) * 0.04, 0.10, 0.26), 0.065, ice);
        metallic = mix(max(metallic, 0.16), 0.52, ice);
        N = safeNormalize(N + vec3(asphaltGrain - 0.5, 0.0, micro - 0.5) * 0.025, N);
    } else if (matType == 1) {
        vec2 facadePosition = (abs(N.y) < 0.55)
            ? (abs(N.x) > abs(N.z) ? vec2(fragWorldPos.z, fragWorldPos.y) : vec2(fragWorldPos.x, fragWorldPos.y))
            : fragWorldPos.xz;
        vec2 windowGrid = facadePosition * vec2(0.32, 0.28);
        vec2 windowCell = fract(windowGrid);
        bool isMullion = windowCell.x < 0.045 || windowCell.x > 0.955 || windowCell.y < 0.065 || windowCell.y > 0.935;
        float litWindow = step(0.82, hash31(vec3(floor(windowGrid), 0.0)));
        if (isMullion) {
            albedo = mix(albedo, vec3(0.36, 0.40, 0.46), 0.78);
            roughness = 0.22;
            metallic = 0.84;
        } else {
            float skyFacing = clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0);
            vec3 glazing = mix(vec3(0.24, 0.36, 0.54), skyColor, skyFacing * 0.75);
            albedo = mix(albedo, glazing, 0.74);
            roughness = 0.09;
            metallic = 0.55;
            materialEmission += vec3(1.0, 0.58, 0.28) * litWindow * 0.36;
        }
    } else if (matType == 2) {
        albedo *= mix(0.96, 1.05, fine);
        roughness = clamp(roughness * 0.72, 0.06, 0.34);
    } else if (matType == 3) {
        albedo *= mix(0.90, 1.08, step(0.5, fract(fragWorldPos.x * 0.12))) * mix(0.88, 1.14, fine);
        N = safeNormalize(N + vec3(fine - 0.5, 0.0, micro - 0.5) * 0.14, N);
    } else if (matType == 4) {
        vec2 block = fract(vec2(fragWorldPos.x + fragWorldPos.z, fragWorldPos.y) * 0.65);
        albedo *= ((block.x < 0.05 || block.y < 0.06) ? 0.75 : 1.0) * mix(0.90, 1.08, micro);
        N = safeNormalize(N + vec3(micro - 0.5, fine - 0.5, 0.0) * 0.12, N);
    } else if (matType == 5) {
        albedo *= mix(0.88, 1.14, hash31(floor(fragWorldPos * 2.0)));
    } else if (matType == 8) {
        albedo *= mix(0.78, 1.10, sin(fragWorldPos.y * 45.0 + fragWorldPos.z * 45.0) * 0.5 + 0.5);
        roughness = 0.72;
    } else if (matType == 10) {
        albedo *= mix(0.82, 1.18, noise3D(vec3(fragWorldPos.x * 0.35, tTime * 0.05, fragWorldPos.z * 0.35)));
        roughness = 0.10;
        metallic = 0.45;
    } else if (matType == 11) {
        float sandGrain = noise3D(fragWorldPos * 18.0);
        albedo *= mix(0.88, 1.08, sandGrain);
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

    // Realistic contact shadow & grounded AO near road/sidewalk level
    float contactAO = mix(0.58, 1.0, smoothstep(0.02, 1.15, fragWorldPos.y));
    float shadowContrast = smoothstep(0.02, 0.22, NdotL);
    vec3 sunTint = vec3(1.00, 0.78, 0.58);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 direct = (kD * albedo / PI + specular) * sunTint * sunIntensity * NdotL * shadowContrast;

    if (clearcoat > 0.01) {
        float Dc = distributionGGX(N, H, 0.05);
        float Fc = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);
        direct += vec3(Dc * Fc * clearcoat * 0.42) * sunTint * sunIntensity * NdotL;
    }

    float hemi = N.y * 0.5 + 0.5;
    vec3 groundBounce = vec3(0.32, 0.26, 0.34) * 0.55;
    vec3 ambient = mix(groundBounce, skyColor, hemi) * albedo * contactAO;
    vec3 skyRefl = mix(vec3(0.38, 0.26, 0.52), vec3(1.0, 0.66, 0.44), clamp(reflect(-V, N).y * 0.5 + 0.5, 0.0, 1.0))
                   * fresnelSchlick(NdotV, F0) * (1.0 - roughness) * 0.68;

    vec3 hdrColor = ambient + direct + skyRefl + materialEmission;

    float dist = length(camPos - fragWorldPos);
    float fogFactor = clamp((dist - 120.0) / 360.0, 0.0, 0.62) * 0.45;
    vec3 fogColor = vec3(0.88, 0.56, 0.46);
    hdrColor = mix(hdrColor, fogColor, fogFactor);

    vec3 mapped = acesFilmicToneMap(hdrColor);
    outColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
