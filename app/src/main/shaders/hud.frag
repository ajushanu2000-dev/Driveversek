#version 450

layout(push_constant) uniform PushConstants {
    mat4 mvp;
    vec4 worldPosYaw;
    vec4 albedoRoughness;
    vec4 metallicEmissiveWindTime;
    vec4 camXZSunMat;
} pc;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(pc.albedoRoughness.rgb, pc.albedoRoughness.a);
}
