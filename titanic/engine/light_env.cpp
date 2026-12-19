#include "engine/light_env.hpp"

void LightEnv::bind(Shader& shader) const {
    glm::vec4 posRadius[kMaxLights];
    glm::vec4 dirTan[kMaxLights];
    glm::vec4 right[kMaxLights];
    glm::vec4 up[kMaxLights];
    glm::vec4 color[kMaxLights];
    glm::vec4 cone[kMaxLights];
    glm::mat4 viewProj[kMaxLights];
    float shadow[kMaxLights];
    for (int i = 0; i < kMaxLights; ++i) {
        const SpotLight& light = lights[i];
        posRadius[i] = glm::vec4(light.position, light.sourceRadius);
        dirTan[i] = glm::vec4(light.direction, light.tanHalfFov);
        right[i] = glm::vec4(light.right, 0.0f);
        up[i] = glm::vec4(light.up, 0.0f);
        color[i] = glm::vec4(light.intensity, light.enabled ? 1.0f : 0.0f);
        cone[i] = glm::vec4(light.cosInner, light.cosOuter, light.nearZ, light.farZ);
        viewProj[i] = light.viewProj;
        shadow[i] = light.shadowStrength > 0.f ? float(layer(i) + 1) : 0.f;
    }
    shader.setVec4Array("uLightPosRadius[0]", posRadius, kMaxLights);
    shader.setVec4Array("uLightDirTan[0]", dirTan, kMaxLights);
    shader.setVec4Array("uLightRight[0]", right, kMaxLights);
    shader.setVec4Array("uLightUp[0]", up, kMaxLights);
    shader.setVec4Array("uLightColor[0]", color, kMaxLights);
    shader.setVec4Array("uLightCone[0]", cone, kMaxLights);
    shader.setMat4Array("uLightViewProj[0]", viewProj, kMaxLights);
    shader.setFloatArray("uLightShadow[0]", shadow, kMaxLights);
    shader.setInt("uShadowsOn", shadowsOn ? 1 : 0);

    glBindTextureUnit(kUnitShadowCompare, shadowArray);
    glBindSampler(kUnitShadowCompare, compareSampler);
    glBindTextureUnit(kUnitShadowRaw, shadowArray);
    glBindSampler(kUnitShadowRaw, rawSampler);
    glBindTextureUnit(kUnitWaterLut, waterLut);
    glBindSampler(kUnitWaterLut, 0);
    shader.setInt("uShadowCmp", kUnitShadowCompare);
    shader.setInt("uShadowTex", kUnitShadowRaw);
    shader.setInt("uWaterLut", kUnitWaterLut);
}
