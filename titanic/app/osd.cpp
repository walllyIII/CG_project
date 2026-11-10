#include "app/osd.hpp"

#include "engine/log.hpp"
#include "engine/texture.hpp"

#include "stb_easy_font.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// Documentary ROV OSD: three fixed data rows + one subtle status row, drawn as
// stb_easy_font bitmap quads straight into the final LDR target. No textures, no
// rounded chrome, no gradients: this is meant to read like a 1990s survey-video
// character generator. The only "fancy" part is the pair of red laser scale dots.
namespace {

constexpr float kFovY = 55.0f * kDegToRad;   // matches Camera::fovY used by the renderer
constexpr int kGlowSize = 64;
constexpr int kFloatsPerVertex = 8;

// Palette: slightly warm white for the data rows, dimmer cyan-white for the
// secondary status row, pure black drop shadow.
const glm::vec4 kTextColor{0.94f, 0.96f, 0.97f, 1.0f};
const glm::vec4 kShadowColor{0.0f, 0.0f, 0.0f, 0.72f};
const glm::vec4 kSubtleColor{0.76f, 0.83f, 0.86f, 0.70f};
const glm::vec4 kHoldColor{0.92f, 0.95f, 0.97f, 0.88f};
const glm::vec4 kLaserColor{1.0f, 0.05f, 0.02f, 1.0f};

// stb_easy_font is ASCII only, so degrees are printed as "deg" (documented fallback).
int textWidthPx(const char* text, int fontScale) {
    static std::vector<char> scratch;
    size_t len = std::strlen(text);
    scratch.resize(len + 1);
    std::memcpy(scratch.data(), text, len + 1);
    return stb_easy_font_width(scratch.data()) * fontScale;
}

void formatMissionClock(float secondsOfDayUtc, char* out, size_t size) {
    double s = std::fmod((double)secondsOfDayUtc, 86400.0);
    if (s < 0.0) s += 86400.0;
    int total = (int)std::lround(s) % 86400;
    if (total < 0) total += 86400;
    int hh = total / 3600;
    int mm = (total / 60) % 60;
    int ss = total % 60;
    // Mission date is part of the teaser scenario; time of day comes from OsdData.
    std::snprintf(out, size, "2026-11-12  %02d:%02d:%02d UTC", hh, mm, ss);
}

float cleanSmall(float v) { return std::abs(v) < 0.05f ? 0.0f : v; }

}  // namespace

bool Osd::init() {
    if (!m_shader.load("osd.vert", "osd.frag")) {
        logger::error("OSD: shader failed to load; ROV overlay disabled");
        return false;
    }

    glCreateVertexArrays(1, &m_vao);
    glCreateBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    const GLsizei stride = (GLsizei)(kFloatsPerVertex * sizeof(float));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (const void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (const void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (!createGlowTexture()) {
        logger::error("OSD: laser glow texture creation failed");
        return false;
    }

    m_vertices.reserve(1u << 18);
    m_stbScratch.resize(1u << 16);
    logger::info("OSD: stb_easy_font text + 10 cm laser scale dots ready");
    return true;
}

void Osd::shutdown() {
    if (m_vbo) { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
    tex::destroy(m_glowTexture);
    m_shader.destroy();
    m_vertices.clear();
    m_vertices.shrink_to_fit();
    m_stbScratch.clear();
    m_stbScratch.shrink_to_fit();
    m_textScratch.clear();
    m_textScratch.shrink_to_fit();
}

bool Osd::createGlowTexture() {
    std::vector<unsigned char> pixels((size_t)kGlowSize * kGlowSize * 4, 0);
    const float half = (float)kGlowSize * 0.5f;
    for (int y = 0; y < kGlowSize; ++y) {
        for (int x = 0; x < kGlowSize; ++x) {
            const float u = ((float)x + 0.5f - half) / half;
            const float v = ((float)y + 0.5f - half) / half;
            const float r = std::sqrt(u * u + v * v);
            // Hard little core plus a soft halo; the quad is sized so the core is
            // ~0.20 of the half width (see emitLaserDots).
            const float core = 1.0f - std::max(0.0f, std::min(1.0f, (r - 0.18f) / 0.16f));
            const float halo = std::exp(-r * r * 4.5f) * 0.22f;
            const float alpha = std::max(0.0f, std::min(1.0f, core + halo * (1.0f - core)));
            size_t i = ((size_t)y * kGlowSize + x) * 4;
            pixels[i + 0] = 255;
            pixels[i + 1] = 255;
            pixels[i + 2] = 255;
            pixels[i + 3] = (unsigned char)std::lround(alpha * 255.0f);
        }
    }
    m_glowTexture = tex::create2D(kGlowSize, kGlowSize, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                                  pixels.data(), false, false);
    if (!m_glowTexture) return false;
    tex::setFilter(m_glowTexture, GL_LINEAR, GL_LINEAR);
    tex::setWrap(m_glowTexture, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    return true;
}

void Osd::emitVertex(float x, float y, const glm::vec4& color, float u, float v) {
    m_vertices.push_back(x);
    m_vertices.push_back(y);
    m_vertices.push_back(color.r);
    m_vertices.push_back(color.g);
    m_vertices.push_back(color.b);
    m_vertices.push_back(color.a);
    m_vertices.push_back(u);
    m_vertices.push_back(v);
}

void Osd::emitQuad(float x0, float y0, float x1, float y1, const glm::vec4& color) {
    emitVertex(x0, y0, color, 0.0f, 0.0f);
    emitVertex(x1, y0, color, 0.0f, 0.0f);
    emitVertex(x1, y1, color, 0.0f, 0.0f);
    emitVertex(x0, y0, color, 0.0f, 0.0f);
    emitVertex(x1, y1, color, 0.0f, 0.0f);
    emitVertex(x0, y1, color, 0.0f, 0.0f);
}

void Osd::emitText(float x, float y, const char* text, const glm::vec4& color, int fontScale) {
    size_t len = std::strlen(text);
    if (len == 0) return;
    m_textScratch.resize(len + 1);
    std::memcpy(m_textScratch.data(), text, len + 1);

    size_t needed = 1024 + len * 384;
    if (m_stbScratch.size() < needed) m_stbScratch.resize(needed);
    int quads = stb_easy_font_print(0.0f, 0.0f, m_textScratch.data(), nullptr,
                                    m_stbScratch.data(), (int)m_stbScratch.size());
    const unsigned char* src = m_stbScratch.data();
    const float scale = (float)fontScale;
    for (int q = 0; q < quads; ++q) {
        float vx[4], vy[4];
        for (int j = 0; j < 4; ++j) {
            const unsigned char* vert = src + (size_t)(q * 4 + j) * 16u;
            float localX = 0.0f, localY = 0.0f;
            std::memcpy(&localX, vert + 0, sizeof(float));
            std::memcpy(&localY, vert + 4, sizeof(float));
            vx[j] = x + localX * scale;
            vy[j] = y + localY * scale;
        }
        // Font quads are 1-px-thick strokes; two triangles per quad.
        emitVertex(vx[0], vy[0], color, 0.0f, 0.0f);
        emitVertex(vx[1], vy[1], color, 0.0f, 0.0f);
        emitVertex(vx[2], vy[2], color, 0.0f, 0.0f);
        emitVertex(vx[0], vy[0], color, 0.0f, 0.0f);
        emitVertex(vx[2], vy[2], color, 0.0f, 0.0f);
        emitVertex(vx[3], vy[3], color, 0.0f, 0.0f);
    }
}

void Osd::emitLaserDots(const OsdData& data, int fontScale) {
    if (!data.laserOn) return;
    const int w = data.screenWidth;
    const int h = data.screenHeight;
    if (w <= 0 || h <= 0) return;

    const float distance = data.laserDistanceMeters;
    if (!std::isfinite(distance) || distance < 0.30f || distance > 60.0f) return;

    // A pair of parallel beams 10 cm apart: on screen the spots are simply the two
    // world points (camera +/- 5 cm right) at the measured range, projected through
    // the 55 deg camera. So separation and spot size shrink with range and the pair
    // drifts toward the centre when the surface is far away.
    const float tanHalf = std::tan(0.5f * kFovY);
    const float pxPerMetre = (float)h / (2.0f * distance * tanHalf);
    float halfSeparationPx = 0.05f * pxPerMetre;
    const float coreRadiusPx = clampf(0.016f * pxPerMetre, 1.0f * (float)fontScale, 18.0f);

    const float fade = clampf((60.0f - distance) / 18.0f, 0.0f, 1.0f) *
                       clampf((distance - 0.30f) / 0.45f, 0.0f, 1.0f);
    if (fade <= 0.02f) return;
    halfSeparationPx = std::min(halfSeparationPx, (float)w * 0.24f);

    const float quadHalf = coreRadiusPx / 0.20f;   // glow texture core is at r < ~0.18
    const float cx = (float)w * 0.5f;
    const float cy = (float)h * 0.5f;
    glm::vec4 color = kLaserColor;
    color.a = fade;

    for (int side = -1; side <= 1; side += 2) {
        const float x0 = cx + (float)side * halfSeparationPx - quadHalf;
        const float x1 = x0 + 2.0f * quadHalf;
        const float y0 = cy - quadHalf;
        const float y1 = cy + quadHalf;
        emitVertex(x0, y0, color, 0.0f, 0.0f);
        emitVertex(x1, y0, color, 1.0f, 0.0f);
        emitVertex(x1, y1, color, 1.0f, 1.0f);
        emitVertex(x0, y0, color, 0.0f, 0.0f);
        emitVertex(x1, y1, color, 1.0f, 1.0f);
        emitVertex(x0, y1, color, 0.0f, 1.0f);
    }
}

void Osd::buildLayout(const OsdData& data) {
    const int w = data.screenWidth;
    const int h = data.screenHeight;
    if (w <= 0 || h <= 0) return;

    // Resolution scaling. The bitmap font is drawn at an integer scale so every
    // stroke stays a crisp hard-edged quad: 2 at 540p/720p, 3 at 1080p, 4 at 1440p
    // (cap height stays ~2.2% of the frame at 720p and above).
    const int fontScale = std::max(2, (int)std::lround((float)h / 360.0f));
    const int charW = 6 * fontScale;
    const int lineH = 12 * fontScale;
    const int linePitch = (int)std::lround((float)lineH * 1.10f);
    const int marginX = std::max(10, (int)std::lround((float)w * 0.018f));
    const int marginY = std::max(10, (int)std::lround((float)h * 0.024f));
    const int shadow = fontScale;   // 2 px at 720p reference, scales with the strokes

    auto text = [&](float x, float y, const char* s, const glm::vec4& color, bool dropShadow) {
        if (dropShadow) emitText(x + (float)shadow, y + (float)shadow, s, kShadowColor, fontScale);
        emitText(x, y, s, color, fontScale);
    };

    const int colB = marginX + 23 * charW;
    const int colC = marginX + 40 * charW;

    // --- row 1: mission ID (left) + UTC mission clock (right) -----------------
    const char* title = "TITANIC SURVEY - ROV HERCULES";
    const int y1 = marginY;
    text((float)marginX, (float)y1, title, kTextColor, true);

    char clock[64];
    formatMissionClock(data.secondsOfDayUtc, clock, sizeof(clock));
    const int clockX = w - marginX - textWidthPx(clock, fontScale);
    text((float)clockX, (float)y1, clock, kTextColor, true);

    // --- row 2: depth / heading / altitude ------------------------------------
    char row[192];
    const int y2 = y1 + linePitch;
    const float depth = std::fabs(data.depthMeters) > 9999.0f ? 9999.9f : data.depthMeters;
    std::snprintf(row, sizeof(row), "DEPTH %7.1f m", (double)depth);
    text((float)marginX, (float)y2, row, kTextColor, true);

    float heading = std::fmod(data.headingDeg, 360.0f);
    if (heading < 0.0f) heading += 360.0f;
    int headingDeg = ((int)std::lround(heading)) % 360;
    if (headingDeg < 0) headingDeg += 360;
    std::snprintf(row, sizeof(row), "HDG  %03d deg", headingDeg);
    text((float)colB, (float)y2, row, kTextColor, true);

    std::snprintf(row, sizeof(row), "ALT   %5.1f m", (double)std::max(0.0f, data.altitudeMeters));
    text((float)colC, (float)y2, row, kTextColor, true);

    // --- row 3: pitch / roll / lights ----------------------------------------
    const int y3 = y2 + linePitch;
    std::snprintf(row, sizeof(row), "PITCH %6.1f deg", (double)cleanSmall(data.pitchDeg));
    text((float)marginX, (float)y3, row, kTextColor, true);

    std::snprintf(row, sizeof(row), "ROLL %4.1f deg", (double)cleanSmall(data.rollDeg));
    text((float)colB, (float)y3, row, kTextColor, true);

    std::snprintf(row, sizeof(row), "LIGHTS  %d/2  %2.0f%%", data.lightsOn,
                  (double)clampf(data.lightPercent, 0.0f, 100.0f));
    text((float)colC, (float)y3, row, kTextColor, true);

    // --- row 4: subtle speed readout + autopilot hold annunciators -----------
    const int y4 = y3 + linePitch;
    std::snprintf(row, sizeof(row), "SPD  %4.2f m/s", (double)clampf(data.speedMetersPerSecond, 0.0f, 9.99f));
    text((float)marginX, (float)y4, row, kSubtleColor, false);

    char holds[96];
    holds[0] = '\0';
    if (data.depthHold) std::strcat(holds, "DIVE HOLD");
    if (data.headingHold) {
        if (holds[0] != '\0') std::strcat(holds, "    ");
        std::strcat(holds, "HDG HOLD");
    }
    if (holds[0] != '\0') {
        text((float)(marginX + 24 * charW), (float)y4, holds, kHoldColor, false);
    }

    // Text is done; anything emitted after this point is the laser pass.
    m_textVertexFloats = m_vertices.size();
    emitLaserDots(data, fontScale);
}

void Osd::submit(const OsdData& data) {
    if (!m_shader.valid() || m_vao == 0 || m_vertices.empty()) return;

    const size_t textVerts = m_textVertexFloats / (size_t)kFloatsPerVertex;
    const size_t totalVerts = m_vertices.size() / (size_t)kFloatsPerVertex;
    const size_t laserVerts = totalVerts - textVerts;

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m_vertices.size() * sizeof(float)),
                 m_vertices.data(), GL_STREAM_DRAW);

    m_shader.use();
    m_shader.setVec2("uScreenSize", glm::vec2((float)data.screenWidth, (float)data.screenHeight));
    m_shader.setInt("uGlow", 0);

    if (textVerts > 0) {
        m_shader.setInt("uUseTexture", 0);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)textVerts);
    }
    if (laserVerts > 0 && m_glowTexture != 0) {
        glBindTextureUnit(0, m_glowTexture);
        m_shader.setInt("uUseTexture", 1);
        // Premultiplied "over": the hard core reads as saturated red on top of a lit
        // surface while the halo adds a little red bloom into the darkness.
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, (GLint)textVerts, (GLsizei)laserVerts);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Osd::render(const OsdData& data) {
    if (!m_shader.valid() || m_vao == 0) return;
    if (data.screenWidth <= 0 || data.screenHeight <= 0) return;
    m_vertices.clear();
    m_textVertexFloats = 0;
    buildLayout(data);
    submit(data);
}