#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexCoord;

// Strictly 128 bytes (Vulkan 1.1 Android GPU guaranteed minimum)
layout(push_constant) uniform PushConstants {
    mat4 mvp;
    vec4 worldPosYaw;                 // pos.x, pos.y, pos.z, yawRad
    vec4 albedoRoughness;             // rgb + roughness
    vec4 metallicEmissiveWindTime;    // metallic, emissive, windStrength, elapsedTime
    vec4 camXZSunMat;                 // camX, camZ, sunIntensity, packed(matType + clearcoat*0.5)
} pc;

layout(location = 0) out vec3 fragWorldNormal;
layout(location = 1) out vec3 fragWorldPos;
layout(location = 2) out vec2 fragTexCoord;

void main() {
    vec3 localPos = inPos;
    float windStrength = pc.metallicEmissiveWindTime.z;
    float elapsedTime = pc.metallicEmissiveWindTime.w;

    // 4K Waving Forest grass & foliage wind displacement
    if (windStrength > 0.001 && localPos.y > 0.0) {
        float sway = sin(elapsedTime * 2.6 + pc.worldPosYaw.x * 0.16 + pc.worldPosYaw.z * 0.16);
        localPos.x += sway * windStrength * 0.20;
        localPos.z += cos(elapsedTime * 2.1 + pc.worldPosYaw.z * 0.14) * windStrength * 0.14;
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
    fragWorldPos = pc.worldPosYaw.xyz + rotOffset * 2.0;
    fragTexCoord = inTexCoord;
    gl_Position = pc.mvp * vec4(localPos, 1.0);
}
