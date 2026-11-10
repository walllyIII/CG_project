#include "engine/renderer.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

#include <cstring>
#include <algorithm>

namespace {

constexpr int kShadowSize = 2048;

glm::vec3 kelvinToLinearRGB(float kelvin) {
    float t = std::max(10.0f, kelvin) / 100.0f;
    float r, g, b;
    if (t <= 66.0f) {
        r = 255.0f;
        g = 99.4708025861f * std::log(t) - 161.1195681661f;
    } else {
        r = 329.698727446f * std::pow(t - 60.0f, -0.1332047592f);
        g = 288.1221695283f * std::pow(t - 60.0f, -0.0755148492f);
    }
    if (t >= 66.0f) b = 255.0f;
    else if (t <= 19.0f) b = 0.0f;
    else b = 138.5177312231f * std::log(t - 10.0f) - 305.0447927307f;
    glm::vec3 srgb(clampf(r, 0.0f, 255.0f) / 255.0f,
                   clampf(g, 0.0f, 255.0f) / 255.0f,
                   clampf(b, 0.0f, 255.0f) / 255.0f);
    return glm::pow(srgb, glm::vec3(2.2f));
}

glm::mat4 lightViewProjection(const SpotLight& light) {
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (std::abs(glm::dot(light.direction, up)) > 0.98f) up = glm::vec3(0.0f, 0.0f, 1.0f);
    glm::mat4 view = glm::lookAt(light.position, light.position + light.direction, up);
    float outerAngle = std::acos(clampf(light.cosOuter, -1.0f, 1.0f));
    float fov = std::min(outerAngle * 2.0f * 1.02f, 170.0f * kDegToRad);
    glm::mat4 proj = glm::perspective(fov, 1.0f, 0.05f, light.range);
    return proj * view;
}

}

bool Renderer::init(int width, int height) {
    m_width = width;
    m_height = height;
    m_fullscreen.create();

    if (!m_shadowShader.load("shadow.vert", "shadow.frag")) return false;
    if (!m_surfaceShader.load("surface.vert", "surface.frag")) return false;
    if (!m_copyShader.load("fullscreen.vert", "copy.frag")) return false;
    if (!m_tonemapFallback.load("fullscreen.vert", "fallback_tonemap.frag")) return false;

    for (int i = 0; i < 2; ++i) {
        m_shadowDepth[i] = tex::createDepth2D(kShadowSize, kShadowSize, true);
        m_shadowFbo[i].create();
        m_shadowFbo[i].attachDepth(m_shadowDepth[i]);
        m_shadowFbo[i].width = kShadowSize;
        m_shadowFbo[i].height = kShadowSize;
        if (!m_shadowFbo[i].complete("shadow map")) return false;
        m_lights[i].shadowTex = m_shadowDepth[i];
    }

    // Neutral fallback textures so a missing material texture never samples a deleted unit 0.
    const uint8_t white[4] = {255, 255, 255, 255};
    const uint8_t flatNormal[4] = {128, 128, 255, 255};
    m_whiteTexture = tex::create2D(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, white, false, false);
    m_flatNormalTexture = tex::create2D(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, flatNormal, false, false);

    if (!createTargets(width, height)) return false;

    m_atmosphere.init(width, height);
    m_post.init(width, height);

    logger::info("renderer ready: scene targets %dx%d RGBA16F, %d shadow maps (%dx%d)",
              width, height, 2, kShadowSize, kShadowSize);
    return true;
}

bool Renderer::createTargets(int width, int height) {
    destroyTargets();
    if (width <= 0 || height <= 0) return true;
    m_width = width;
    m_height = height;

    m_hdrAColor = tex::create2D(width, height, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    m_hdrBColor = tex::create2D(width, height, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    m_sceneDepth = tex::createDepth2D(width, height, false);

    m_hdrAFbo.create();
    m_hdrAFbo.attachColor(m_hdrAColor);
    m_hdrAFbo.attachDepth(m_sceneDepth);
    m_hdrAFbo.width = width;
    m_hdrAFbo.height = height;
    if (!m_hdrAFbo.complete("hdr scene A")) return false;

    m_hdrBFbo.create();
    m_hdrBFbo.attachColor(m_hdrBColor);
    m_hdrBFbo.attachDepth(m_sceneDepth);
    m_hdrBFbo.width = width;
    m_hdrBFbo.height = height;
    if (!m_hdrBFbo.complete("hdr scene B")) return false;

    m_finalColor = tex::create2D(width, height, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false, false);
    m_finalFbo.create();
    m_finalFbo.attachColor(m_finalColor);
    m_finalFbo.width = width;
    m_finalFbo.height = height;
    if (!m_finalFbo.complete("final LDR")) return false;
    return true;
}

void Renderer::destroyTargets() {
    tex::destroy(m_hdrAColor);
    tex::destroy(m_hdrBColor);
    tex::destroy(m_sceneDepth);
    tex::destroy(m_finalColor);
    m_hdrAFbo.destroy();
    m_hdrBFbo.destroy();
    m_finalFbo.destroy();
}

void Renderer::shutdown() {
    m_atmosphere.shutdown();
    m_post.shutdown();
    destroyTargets();
    for (int i = 0; i < 2; ++i) {
        m_shadowFbo[i].destroy();
        tex::destroy(m_shadowDepth[i]);
    }
    tex::destroy(m_whiteTexture);
    tex::destroy(m_flatNormalTexture);
    m_shadowShader.destroy();
    m_surfaceShader.destroy();
    m_copyShader.destroy();
    m_tonemapFallback.destroy();
    m_fullscreen.destroy();
}

void Renderer::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    logger::info("renderer resize: %dx%d -> %dx%d", m_width, m_height, width, height);
    if (!createTargets(width, height)) return;
    m_atmosphere.resize(width, height);
    m_post.resize(width, height);
}

void Renderer::reloadShaders() {
    logger::info("hot reload: recompiling all shaders");
    m_shadowShader.reload();
    m_surfaceShader.reload();
    m_copyShader.reload();
    m_tonemapFallback.reload();
    m_atmosphere.reloadShaders();
    m_post.reloadShaders();
}

void Renderer::updateLights(const FrameInput& frame, const RenderParams& params) {
    glm::vec3 forward = glm::normalize(frame.rovForward);
    glm::vec3 right = glm::normalize(frame.rovRight);
    glm::vec3 up = glm::normalize(glm::cross(right, forward));
    glm::vec3 base = frame.rovPosition - forward * 0.15f + up * 0.02f;

    float separation = params.lightSeparation;
    glm::vec3 tint = kelvinToLinearRGB(params.lightColorTemperature);
    float intensity = params.lightsOn ? params.lightIntensity : 0.0f;

    const float cosInner = std::cos(40.0f * kDegToRad);
    const float cosOuter = std::cos(60.0f * kDegToRad);

    glm::vec3 positions[2] = {
        base - right * separation,
        base + right * separation,
    };
    for (int i = 0; i < 2; ++i) {
        SpotLight& light = m_lights[i];
        light.position = positions[i];
        light.direction = forward;
        light.linearColor = tint;
        light.color = tint * intensity;
        light.intensity = intensity;
        light.cosInner = cosInner;
        light.cosOuter = cosOuter;
        light.range = 90.0f;
        light.castShadow = true;
        light.viewProj = lightViewProjection(light);
    }
}

void Renderer::shadowPass(const Scene& scene, const RenderParams& params) {
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);      // single-sided procedural shells: raster both faces
    m_shadowShader.use();
    for (int i = 0; i < 2; ++i) {
        if (!m_lights[i].castShadow) continue;
        Framebuffer& fbo = m_shadowFbo[i];
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo.fbo);
        glViewport(0, 0, fbo.width, fbo.height);
        glClearDepth(1.0);
        glClear(GL_DEPTH_BUFFER_BIT);
        m_shadowShader.setMat4("uLightViewProj", m_lights[i].viewProj);
        for (const DrawItem& item : scene.opaqueItems()) {
            if (!item.castShadow) continue;
            m_shadowShader.setMat4("uModel", item.model);
            item.mesh->draw();
        }
    }
}

void Renderer::bindSurfaceCommon(const Scene& scene, const RenderParams& params) {
    (void)scene;
    Shader& s = m_surfaceShader;
    glm::mat4 viewProj = m_camera.viewProj(aspect());
    s.setMat4("uViewProj", viewProj);
    s.setVec3("uCameraPos", m_camera.position);

    glm::vec3 lightPos[2];
    glm::vec3 lightDir[2];
    glm::vec3 lightColor[2];
    float cosInner[2];
    float cosOuter[2];
    float range[2];
    glm::mat4 lightViewProj[2];
    for (int i = 0; i < 2; ++i) {
        lightPos[i] = m_lights[i].position;
        lightDir[i] = m_lights[i].direction;
        lightColor[i] = m_lights[i].color;
        cosInner[i] = m_lights[i].cosInner;
        cosOuter[i] = m_lights[i].cosOuter;
        range[i] = m_lights[i].range;
        lightViewProj[i] = m_lights[i].viewProj;
    }
    s.setVec3Array("uLightPos[0]", lightPos, 2);
    s.setVec3Array("uLightDir[0]", lightDir, 2);
    s.setVec3Array("uLightColor[0]", lightColor, 2);
    s.setFloatArray("uLightCosInner[0]", cosInner, 2);
    s.setFloatArray("uLightCosOuter[0]", cosOuter, 2);
    s.setFloatArray("uLightRange[0]", range, 2);
    s.setMat4Array("uLightViewProj[0]", lightViewProj, 2);

    s.setInt("uShadowsOn", params.shadowsOn ? 1 : 0);
    s.setVec3("uSigmaT", params.sigmaExtinction());
    s.setFloat("uAmbient", 0.0f);

    glBindTextureUnit(0, m_shadowDepth[0]);
    glBindTextureUnit(1, m_shadowDepth[1]);
    s.setInt("uShadowMap0", 0);
    s.setInt("uShadowMap1", 1);
}

void Renderer::drawItem(const DrawItem& item, const Scene& scene, const RenderParams& params) {
    (void)params;
    const Material& mat = scene.materials().get(item.material);
    Shader& s = m_surfaceShader;
    s.setMat4("uModel", item.model);
    s.setVec3("uAlbedo", mat.albedo);
    s.setFloat("uRoughness", mat.roughness);
    s.setFloat("uMetallic", mat.metallic);
    s.setVec3("uAlbedoWorn", mat.albedoWorn);
    s.setFloat("uRoughnessWorn", mat.roughnessWorn);
    s.setFloat("uMetallicWorn", mat.metallicWorn);
    s.setFloat("uUseWear", mat.useWear);
    s.setFloat("uNormalStrength", mat.normalStrength);
    s.setVec2("uTiling", mat.tiling);
    s.setInt("uTriplanar", mat.triplanar);
    glBindTextureUnit(2, mat.albedoTex ? mat.albedoTex : m_whiteTexture);
    glBindTextureUnit(3, mat.normalTex ? mat.normalTex : m_flatNormalTexture);
    s.setInt("uAlbedoTex", 2);
    s.setInt("uNormalTex", 3);
    item.mesh->draw();
}

void Renderer::opaquePass(const Scene& scene, const RenderParams& params) {
    m_hdrAFbo.bindForDraw();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    m_surfaceShader.use();
    bindSurfaceCommon(scene, params);
    for (const DrawItem& item : scene.opaqueItems()) {
        if (!item.mesh || !item.mesh->valid()) continue;
        drawItem(item, scene, params);
    }
}

void Renderer::copyHdrToB(int width, int height) {
    m_hdrBFbo.bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    m_copyShader.use();
    glBindTextureUnit(0, m_hdrAColor);
    m_copyShader.setInt("uSource", 0);
    m_fullscreen.draw();
}

void Renderer::render(const FrameInput& frame, const Scene& scene, const RenderParams& params) {
    if (m_width <= 0 || m_height <= 0) return;
    m_params = &params;
    m_camera = frame.camera;

    updateLights(frame, params);

    if (params.shadowsOn) {
        shadowPass(scene, params);
    } else {
        // Unbind shadow maps so shader samples are defined but disabled.
    }

    opaquePass(scene, params);

    if (params.fogOn && m_atmosphere.ready()) {
        m_atmosphere.renderFog(frame, params, m_lights, m_sceneDepth);
        m_atmosphere.composite(m_hdrAColor, m_sceneDepth, m_hdrBFbo.fbo, m_width, m_height, params);
    } else {
        copyHdrToB(m_width, m_height);
    }

    if (params.snowOn && m_atmosphere.ready()) {
        m_atmosphere.renderSnow(frame, params, m_lights, m_hdrBFbo.fbo, m_sceneDepth, m_width, m_height);
    }

    if (m_post.ready()) {
        m_post.render(m_hdrBColor, m_width, m_height, params, m_finalFbo.fbo);
    } else {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_finalFbo.fbo);
        glViewport(0, 0, m_width, m_height);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        m_tonemapFallback.use();
        glBindTextureUnit(0, m_hdrBColor);
        m_tonemapFallback.setInt("uHdr", 0);
        m_tonemapFallback.setFloat("uExposure", std::exp2(params.exposureEV));
        m_tonemapFallback.setInt("uTonemap", params.tonemapOn ? 1 : 0);
        m_fullscreen.draw();
    }
}

void Renderer::beginOverlay() {
    m_finalFbo.bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
}

void Renderer::endOverlay() {
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

void Renderer::blitToScreen(int windowWidth, int windowHeight) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_finalFbo.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, m_width, m_height,
                      0, 0, windowWidth, windowHeight,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::captureRGBA8(std::vector<uint8_t>& pixels) {
    pixels.resize((size_t)m_width * m_height * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_finalFbo.fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_width, m_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // GL origin is bottom-left; PNG rows are top-down.
    std::vector<uint8_t> row((size_t)m_width * 4);
    for (int y = 0; y < m_height / 2; ++y) {
        uint8_t* a = pixels.data() + (size_t)y * m_width * 4;
        uint8_t* b = pixels.data() + (size_t)(m_height - 1 - y) * m_width * 4;
        std::memcpy(row.data(), a, row.size());
        std::memcpy(a, b, row.size());
        std::memcpy(b, row.data(), row.size());
    }
}

float Renderer::readCenterDepthMeters() const {
    if (m_width <= 0 || m_height <= 0) return 0.0f;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, const_cast<Renderer*>(this)->m_hdrAFbo.fbo);
    glReadBuffer(GL_NONE);
    float depth = 1.0f;
    glReadPixels(m_width / 2, m_height / 2, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (depth >= 0.99999f) return m_camera.farZ;
    float ndc = depth * 2.0f - 1.0f;
    float nearZ = m_camera.nearZ, farZ = m_camera.farZ;
    float linear = 2.0f * nearZ * farZ / (farZ + nearZ - ndc * (farZ - nearZ));
    return linear;
}
