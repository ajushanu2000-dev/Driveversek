#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexCoord;

// Strictly 128 bytes (Vulkan 1.1 Android GPU guaranteed minimum)
layout(push_constant) uniform PushConstants {
    mat4 mvp;
    vec4 worldPosYaw;                 // pos.x, pos.y, pos.z, yawRad
    vec4 albedoRoughness;             // rgb + roughness
    vec4 metallicEmissiveWindTime;    // metallic, emissive, windStrength (or car damage 0..1), elapsedTime
    vec4 camXZSunMat;                 // camX, camZ, sunIntensity, packed(matType + clearcoat*0.5)
} pc;

layout(location = 0) out mediump vec3 fragWorldNormal;
layout(location = 1) out vec3 fragWorldPos;
layout(location = 2) out mediump vec2 fragTexCoord;
layout(location = 3) out mediump float fragDamage;

void main() {
    vec3 localPos = inPos;
    mediump float packed = pc.camXZSunMat.w;
    int matType = int(floor(packed + 0.001));
    mediump float extra = pc.metallicEmissiveWindTime.z;
    float elapsedTime = pc.metallicEmissiveWindTime.w;
    fragDamage = 0.0;

    // 4K Waving Forest grass & foliage wind displacement
    if (matType != 2 && matType != 8 && extra > 0.001 && localPos.y > 0.0) {
        float sway = sin(elapsedTime * 2.6 + pc.worldPosYaw.x * 0.16 + pc.worldPosYaw.z * 0.16);
        localPos.x += sway * extra * 0.20;
        localPos.z += cos(elapsedTime * 2.1 + pc.worldPosYaw.z * 0.14) * extra * 0.14;
    }

    // Real-time Car Crash Deformation (bent/crumpled bumper, hood & fenders)
    if (matType == 2 && extra > 0.01) {
        fragDamage = clamp(extra, 0.0, 1.0);
        float frontMask = smoothstep(0.55, 2.1, abs(localPos.z));
        float upperMask = smoothstep(0.15, 1.15, localPos.y);
        float ripple = sin(localPos.x * 7.5 + localPos.y * 5.2 + localPos.z * 3.1);
        float dent = fragDamage * frontMask * upperMask;
        localPos.z *= (1.0 - dent * 0.14);
        localPos.y -= dent * abs(ripple) * 0.10;
        localPos.x += dent * ripple * 0.06;
    }

    float cy = cos(pc.worldPosYaw.w);
    float sy = sin(pc.worldPosYaw.w);
    vec3 rotNormal = vec3(
        inNormal.x * cy + inNormal.z * sy,
        inNormal.y,
        -inNormal.x * sy + inNormal.z * cy
    );
    vec3 rotOffset = vec3(
        localPos.x * cy + localPos.z * sy,
        localPos.y,
        -localPos.x * sy + localPos.z * cy
    );

    fragWorldNormal = normalize(rotNormal);
    fragWorldPos = pc.worldPosYaw.xyz + rotOffset;
    fragTexCoord = inTexCoord;
    gl_Position = pc.mvp * vec4(localPos, 1.0);
}
