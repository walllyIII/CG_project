#include "app/osd.hpp"

#include "engine/log.hpp"

#include "stb_easy_font.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr int kFloatsPerVertex = 8;

const glm::vec4 kTextColor{0.94f, 0.96f, 0.97f, 1.0f};
const glm::vec4 kShadowColor{0.0f, 0.0f, 0.0f, 0.72f};
const glm::vec4 kSubtleColor{0.78f, 0.84f, 0.87f, 0.72f};
const glm::vec4 kReticleColor{0.92f, 0.95f, 0.97f, 0.34f};

int textWidthPx(const char* text, int fontScale) {
    static std::vector<char> scratch;
    const size_t len = std::strlen(text);
    scratch.resize(len + 1);
    std::memcpy(scratch.data(), text, len + 1);
    return stb_easy_font_width(scratch.data()) * fontScale;
}

void formatMissionClock(double secondsOfDayUtc, char* out, size_t size) {
    double s = std::fmod(secondsOfDayUtc, 86400.0);
    if (s < 0.0) s += 86400.0;
    const int total = (int)s % 86400;
    std::snprintf(out, size, "2026-11-12  %02d:%02d:%02d UTC", total / 3600, (total / 60) % 60, total % 60);
}

}  // namespace

bool Osd::init() {
    if (!m_shader.load("osd.vert", "osd.frag")) {
        logger::error("OSD: shader failed to load; overlay disabled");
        return false;
    }
    glCreateVertexArrays(1, &m_vao);
    glCreateBuffers(1, &m_vbo);
    const GLsizei stride = (GLsizei)(kFloatsPerVertex * sizeof(float));
    glVertexArrayVertexBuffer(m_vao, 0, m_vbo, 0, stride);
    glEnableVertexArrayAttrib(m_vao, 0);
    glVertexArrayAttribFormat(m_vao, 0, 2, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(m_vao, 0, 0);
    glEnableVertexArrayAttrib(m_vao, 1);
    glVertexArrayAttribFormat(m_vao, 1, 4, GL_FLOAT, GL_FALSE, 2 * sizeof(float));
    glVertexArrayAttribBinding(m_vao, 1, 0);
    glEnableVertexArrayAttrib(m_vao, 2);
    glVertexArrayAttribFormat(m_vao, 2, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float));
    glVertexArrayAttribBinding(m_vao, 2, 0);
    m_vertices.reserve(1u << 17);
    m_stbScratch.resize(1u << 16);
    return true;
}

void Osd::shutdown() {
    if (m_vbo) { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
    m_shader.destroy();
    m_vertices.clear();
}

void Osd::emitVertex(float x, float y, const glm::vec4& color) {
    const float v[kFloatsPerVertex] = {x, y, color.r, color.g, color.b, color.a, 0.0f, 0.0f};
    m_vertices.insert(m_vertices.end(), v, v + kFloatsPerVertex);
}

void Osd::emitQuad(float x0, float y0, float x1, float y1, const glm::vec4& color) {
    emitVertex(x0, y0, color);
    emitVertex(x1, y0, color);
    emitVertex(x1, y1, color);
    emitVertex(x0, y0, color);
    emitVertex(x1, y1, color);
    emitVertex(x0, y1, color);
}

void Osd::emitText(float x, float y, const char* text, const glm::vec4& color, int fontScale) {
    const size_t len = std::strlen(text);
    if (len == 0) return;
    m_textScratch.resize(len + 1);
    std::memcpy(m_textScratch.data(), text, len + 1);
    const size_t needed = 1024 + len * 384;
    if (m_stbScratch.size() < needed) m_stbScratch.resize(needed);
    const int quads = stb_easy_font_print(0.0f, 0.0f, m_textScratch.data(), nullptr, m_stbScratch.data(),
                                          (int)m_stbScratch.size());
    const unsigned char* src = m_stbScratch.data();
    const float scale = (float)fontScale;
    for (int q = 0; q < quads; ++q) {
        float vx[4], vy[4];
        for (int j = 0; j < 4; ++j) {
            const unsigned char* vert = src + (size_t)(q * 4 + j) * 16u;
            float lx = 0.0f, ly = 0.0f;
            std::memcpy(&lx, vert + 0, sizeof(float));
            std::memcpy(&ly, vert + 4, sizeof(float));
            vx[j] = x + lx * scale;
            vy[j] = y + ly * scale;
        }
        emitVertex(vx[0], vy[0], color);
        emitVertex(vx[1], vy[1], color);
        emitVertex(vx[2], vy[2], color);
        emitVertex(vx[0], vy[0], color);
        emitVertex(vx[2], vy[2], color);
        emitVertex(vx[3], vy[3], color);
    }
}

void Osd::emitLine(float x0, float y0, float x1, float y1, float thickness, const glm::vec4& color) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) return;
    dx /= len;
    dy /= len;
    const float nx = -dy * 0.5f * thickness;
    const float ny = dx * 0.5f * thickness;
    emitVertex(x0 + nx, y0 + ny, color);
    emitVertex(x1 + nx, y1 + ny, color);
    emitVertex(x1 - nx, y1 - ny, color);
    emitVertex(x0 + nx, y0 + ny, color);
    emitVertex(x1 - nx, y1 - ny, color);
    emitVertex(x0 - nx, y0 - ny, color);
}

// =============================================================================
// ADS helmet HUD (v2 7.3): projected on the helmet glass, not a game UI.  Kept to
// five cheap groups - depth + mode, life support + battery, compass ribbon, current
// objective, and the sonar ring; plus a low-O2 red strobe and the visor glass haze.
// The ROV survey overlay below is untouched and still used in the F8 free camera.
void Osd::buildLayout(const OsdData& data) {
    const int w = data.screenWidth;
    const int h = data.screenHeight;

    // Integer font scale keeps every stroke a crisp quad: 2 at 720p, 3 at 1080p, 4 at 1440p.
    const int fontScale = std::max(2, (int)std::lround((float)h / 360.0f));
    const int charW = 6 * fontScale;
    const int linePitch = (int)std::lround(12.0f * (float)fontScale * 1.10f);
    const int marginX = std::max(10, (int)std::lround((float)w * 0.018f));
    const int marginY = std::max(10, (int)std::lround((float)h * 0.024f));

    if (data.adsHud) {
        buildAdsHud(data, fontScale, linePitch);
        return;
    }

    auto text = [&](float x, float y, const char* s, const glm::vec4& color) {
        emitText(x + (float)fontScale, y + (float)fontScale, s, kShadowColor, fontScale);
        emitText(x, y, s, color, fontScale);
    };

    const int colB = marginX + 23 * charW;
    const int colC = marginX + 40 * charW;
    char row[192];

    // row 1: mission ID + UTC clock
    const int y1 = marginY;
    text((float)marginX, (float)y1, "ABYSS SALVAGE - DSV ARGONAUT", kTextColor);
    formatMissionClock(data.secondsOfDayUtc, row, sizeof(row));
    text((float)(w - marginX - textWidthPx(row, fontScale)), (float)y1, row, kTextColor);

    // row 2: depth / heading / altitude
    const int y2 = y1 + linePitch;
    std::snprintf(row, sizeof(row), "DEPTH %7.1f m", (double)clampf(data.depthMeters, 0.0f, 9999.9f));
    text((float)marginX, (float)y2, row, kTextColor);
    int heading = ((int)std::lround(data.headingDeg)) % 360;
    if (heading < 0) heading += 360;
    std::snprintf(row, sizeof(row), "HDG  %03d deg", heading);
    text((float)colB, (float)y2, row, kTextColor);
    std::snprintf(row, sizeof(row), "ALT   %5.1f m", (double)std::max(0.0f, data.altitudeMeters));
    text((float)colC, (float)y2, row, kTextColor);

    // row 3: camera tilt / range / lights
    const int y3 = y2 + linePitch;
    const float pitch = std::abs(data.pitchDeg) < 0.05f ? 0.0f : data.pitchDeg;
    std::snprintf(row, sizeof(row), "TILT  %+6.1f deg", (double)pitch);
    text((float)marginX, (float)y3, row, kTextColor);
    if (data.rangeMeters > 0.05f && data.rangeMeters < 99.0f) {
        std::snprintf(row, sizeof(row), "RNG  %5.2f m", (double)data.rangeMeters);
    } else {
        std::snprintf(row, sizeof(row), "RNG   --.-- m");
    }
    text((float)colB, (float)y3, row, kTextColor);
    if (data.lampsOn) std::snprintf(row, sizeof(row), "LAMPS %3d%%  DSV %s", data.lampPercent, data.argusOn ? "ON" : "OFF");
    else std::snprintf(row, sizeof(row), "LAMPS  OFF  DSV %s", data.argusOn ? "ON" : "OFF");
    text((float)colC, (float)y3, row, kTextColor);

    // row 4: speed, thruster gain, autopilot
    const int y4 = y3 + linePitch;
    std::snprintf(row, sizeof(row), "SPD  %4.2f m/s", (double)clampf(data.speedMetersPerSecond, 0.0f, 9.99f));
    text((float)marginX, (float)y4, row, kSubtleColor);
    std::snprintf(row, sizeof(row), "GAIN x%4.2f", (double)data.gear);
    text((float)colB, (float)y4, row, kSubtleColor);
    if (data.depthHold) text((float)colC, (float)y4, "DEPTH HOLD", kTextColor);

    if (data.hint && data.hint[0] != '\0') {
        text((float)marginX, (float)(h - marginY - 8 * fontScale), data.hint, kSubtleColor);
    }

    // Frame-centre marks (where the range is measured, between the two laser dots).
    if (data.reticle) {
        const float cx = 0.5f * (float)w;
        const float cy = 0.5f * (float)h;
        const float gap = 0.022f * (float)h;
        const float len = 0.014f * (float)h;
        const float t = std::max(1.0f, 0.5f * (float)fontScale);
        emitQuad(cx - gap - len, cy - t, cx - gap, cy + t, kReticleColor);
        emitQuad(cx + gap, cy - t, cx + gap + len, cy + t, kReticleColor);
        emitQuad(cx - t, cy - gap - len, cx + t, cy - gap, kReticleColor);
        emitQuad(cx - t, cy + gap, cx + t, cy + gap + len, kReticleColor);
    }
}


namespace {
// ADS HUD palette: dim glass-white, warm amber for battery, red for life support.
const glm::vec4 kAdsText{0.88f, 0.93f, 0.95f, 0.90f};
const glm::vec4 kAdsSubtle{0.72f, 0.80f, 0.83f, 0.55f};
const glm::vec4 kAdsWarm{0.96f, 0.70f, 0.42f, 0.92f};
const glm::vec4 kAdsCrit{1.00f, 0.28f, 0.20f, 0.95f};
const glm::vec4 kAdsReticle{0.86f, 0.92f, 0.94f, 0.30f};

float wrapDegrees(float deg) {
    float d = std::fmod(deg + 540.0f, 360.0f) - 180.0f;
    return d;
}
}  // namespace

void Osd::buildAdsHud(const OsdData& data, int fontScale, int linePitch) {
    const int w = data.screenWidth;
    const int h = data.screenHeight;
    const float fw = (float)w;
    const float fh = (float)h;
    const int marginX = std::max(11, (int)std::lround(fw * 0.024f));
    const int marginY = std::max(11, (int)std::lround(fh * 0.032f));
    const int charW = 6 * fontScale;

    auto text = [&](float x, float y, const char* s, const glm::vec4& color) {
        emitText(x + (float)fontScale, y + (float)fontScale, s, kShadowColor, fontScale);
        emitText(x, y, s, color, fontScale);
    };
    auto textRight = [&](float rightX, float y, const char* s, const glm::vec4& color) {
        text(rightX - (float)textWidthPx(s, fontScale), y, s, color);
    };
    auto textCentered = [&](float cx, float y, const char* s, const glm::vec4& color) {
        text(cx - 0.5f * (float)textWidthPx(s, fontScale), y, s, color);
    };
    char row[192];

    // ---------- helmet glass: soft edge haze, breathing fog, faint scratches ----
    {
        const float breathe = 0.5f + 0.5f * std::sin(data.breathePhase * kPi * 2.0f);
        const float haze = 0.030f + 0.012f * breathe;
        const int bands = 5;
        const float depth = 0.11f * fh;
        for (int i = 0; i < bands; ++i) {
            const float t = (float)i / (float)bands;
            const float a = haze * (1.0f - t);
            const float inset = depth * (1.0f - t);
            const glm::vec4 fog(0.56f, 0.63f, 0.67f, a);
            emitQuad(0.0f, 0.0f, fw, inset, fog);
            emitQuad(0.0f, fh - inset, fw, fh, fog);
            emitQuad(0.0f, inset, inset * 0.55f, fh - inset, fog);
            emitQuad(fw - inset * 0.55f, inset, fw, fh - inset, fog);
        }
        const glm::vec4 scratch(0.84f, 0.90f, 0.92f, 0.09f);
        emitLine(fw * 0.16f, fh * 0.11f, fw * 0.225f, fh * 0.165f, 1.0f, scratch);
        emitLine(fw * 0.225f, fh * 0.165f, fw * 0.215f, fh * 0.205f, 1.0f, scratch);
        emitLine(fw * 0.805f, fh * 0.135f, fw * 0.845f, fh * 0.11f, 1.0f, scratch);
    }

    // ---------- top-left: depth + walk/swim -----------------------------------
    std::snprintf(row, sizeof(row), "DEPTH  %5.1f m", (double)clampf(data.depthMeters, 0.0f, 9999.9f));
    text((float)marginX, (float)marginY, row, kAdsText);
    text((float)marginX, (float)(marginY + linePitch), data.walking ? "WALK" : "SWIM", kAdsSubtle);

    // ---------- top-right: life support + battery + tiny bars ------------------
    {
        const float right = fw - (float)marginX;
        const int o2Seconds = (int)std::lround(clampf(data.oxygen, 0.0f, 1.0f) * 48.0f * 60.0f);
        std::snprintf(row, sizeof(row), "O2  %02d:%02d", o2Seconds / 60, o2Seconds % 60);
        const glm::vec4 o2Color = data.lowOxygen ? kAdsCrit : (data.oxygen < 0.35f ? kAdsWarm : kAdsText);
        textRight(right, (float)marginY, row, o2Color);

        std::snprintf(row, sizeof(row), "BAT  %3d%%", (int)std::lround(clampf(data.battery, 0.0f, 1.0f) * 100.0f));
        textRight(right, (float)(marginY + linePitch), row, data.lowBattery ? kAdsWarm : kAdsText);

        // two thin meters under the readouts, aligned to the right edge
        const float barW = 9.0f * (float)charW;
        const float barH = std::max(2.0f, 1.6f * (float)fontScale);
        const float barY = (float)(marginY + 2 * linePitch + 2 * fontScale);
        auto meter = [&](float y, float value, const glm::vec4& color) {
            emitQuad(right - barW, y, right, y + barH, glm::vec4(0.62f, 0.68f, 0.71f, 0.20f));
            emitQuad(right - barW, y, right - barW + barW * clampf(value, 0.0f, 1.0f), y + barH, color);
        };
        meter(barY, data.oxygen, data.lowOxygen ? kAdsCrit : glm::vec4(0.80f, 0.90f, 0.94f, 0.55f));
        meter(barY + barH + 3.0f * (float)fontScale, data.battery,
              data.lowBattery ? kAdsWarm : glm::vec4(0.80f, 0.90f, 0.94f, 0.55f));
        if (data.lowOxygen) {
            const float strobe = 0.5f + 0.5f * std::sin(data.breathePhase * kPi * 8.0f);
            textRight(right, (float)(barY + 3.0f * (float)fontScale + 2 * linePitch), "O2 CRITICAL",
                      glm::vec4(kAdsCrit.r, kAdsCrit.g, kAdsCrit.b, 0.45f + 0.5f * strobe));
        } else if (data.lowBattery) {
            textRight(right, (float)(barY + 3.0f * (float)fontScale + 2 * linePitch), "LAMP LOW", kAdsWarm);
        }
    }

    // ---------- bottom-centre: compass ribbon --------------------------------
    {
        const float cx = fw * 0.5f;
        const float halfW = 0.19f * fw;
        const float baseY = fh - (float)marginY - 4.6f * (float)fontScale;
        const float span = 70.0f;   // degrees each side
        emitQuad(cx - halfW, baseY, cx + halfW, baseY + std::max(1.0f, 0.30f * (float)fontScale),
                 glm::vec4(0.70f, 0.77f, 0.80f, 0.26f));
        const float tickH = 0.8f * (float)fontScale;
        for (int d = -60; d <= 60; d += 15) {
            if (d == 0) continue;
            const float x = cx + ((float)d / span) * halfW;
            const bool major = (d % 45) == 0;
            emitLine(x, baseY, x, baseY - (major ? tickH * 2.0f : tickH), 1.0f,
                     glm::vec4(0.80f, 0.86f, 0.88f, major ? 0.55f : 0.28f));
        }
        static const char* kCardinals[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        for (int i = 0; i < 8; ++i) {
            const float delta = wrapDegrees((float)(i * 45) - data.headingDeg);
            if (std::fabs(delta) > span) continue;
            const float x = cx + (delta / span) * halfW;
            textCentered(x, baseY - 3.6f * (float)fontScale, kCardinals[i], kAdsSubtle);
        }
        // centre caret marks the exact facing; the numeric heading sits above it
        const float caret = 0.5f * (float)fontScale;
        emitLine(cx, baseY - 2.2f * (float)fontScale, cx - caret, baseY - 3.0f * (float)fontScale, 1.2f,
                 glm::vec4(0.92f, 0.96f, 0.97f, 0.65f));
        emitLine(cx, baseY - 2.2f * (float)fontScale, cx + caret, baseY - 3.0f * (float)fontScale, 1.2f,
                 glm::vec4(0.92f, 0.96f, 0.97f, 0.65f));
        int heading = ((int)std::lround(data.headingDeg)) % 360;
        if (heading < 0) heading += 360;
        std::snprintf(row, sizeof(row), "%03d", heading);
        textCentered(cx, baseY - 6.4f * (float)fontScale, row, kAdsText);
    }

    // ---------- bottom-left: current objective --------------------------------
    {
        const float y = fh - (float)marginY - 8.0f * (float)fontScale;
        const char* task = (data.taskLine && data.taskLine[0]) ? data.taskLine : "SURVEY THE FORWARD WRECK";
        text((float)marginX, y, task, kAdsText);
        if (data.taskProgress > 0.001f) {
            const int recovered = (int)std::lround(clampf(data.taskProgress, 0.0f, 1.0f) * 4.0f);
            std::snprintf(row, sizeof(row), "%d/4", recovered);
            textRight((float)(marginX + textWidthPx(task, fontScale) + 3.0f * (float)charW), y, row, kAdsSubtle);
        }
        if (data.hint && data.hint[0] != '\0') {
            text((float)marginX, y - 1.6f * (float)linePitch, data.hint, kAdsSubtle);
        }
    }

    // ---------- reticle: small ring + dot -------------------------------------
    {
        const float cx = 0.5f * fw;
        const float cy = 0.5f * fh;
        const float r = 0.014f * fh;
        const int segments = 24;
        for (int i = 0; i < segments; ++i) {
            const float a0 = kPi * 2.0f * (float)i / (float)segments;
            const float a1 = kPi * 2.0f * (float)(i + 1) / (float)segments;
            emitLine(cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1),
                     cy + r * std::sin(a1), std::max(1.0f, 0.4f * (float)fontScale), kAdsReticle);
        }
        emitQuad(cx - 1.0f, cy - 1.0f, cx + 1.0f, cy + 1.0f, glm::vec4(0.90f, 0.95f, 0.97f, 0.50f));
    }

    // ---------- sonar pulse (Q) ----------------------------------------------
    if (data.scanProgress > 0.0f && data.scanProgress < 1.0f) {
        const float cx = 0.5f * fw;
        const float cy = 0.5f * fh;
        const float age = clampf(data.scanProgress, 0.0f, 1.0f);
        const float radius = age * 0.58f * fh;
        const float alpha = (1.0f - age) * 0.5f;
        const int segments = 48;
        for (int i = 0; i < segments; ++i) {
            const float a0 = kPi * 2.0f * (float)i / (float)segments;
            const float a1 = kPi * 2.0f * (float)(i + 1) / (float)segments;
            emitLine(cx + radius * std::cos(a0), cy + radius * std::sin(a0), cx + radius * std::cos(a1),
                     cy + radius * std::sin(a1), std::max(1.0f, 0.9f * (float)fontScale),
                     glm::vec4(0.78f, 0.91f, 0.96f, alpha));
        }
    }

    // ---------- low O2: red strobe round the visor ----------------------------
    if (data.lowOxygen) {
        const float strobe = 0.5f + 0.5f * std::sin(data.breathePhase * kPi * 8.0f);
        const float a = 0.10f + 0.16f * strobe;
        const glm::vec4 red(1.0f, 0.16f, 0.12f, a);
        const float edge = 0.035f * fh;
        emitQuad(0.0f, 0.0f, fw, edge, red);
        emitQuad(0.0f, fh - edge, fw, fh, red);
        emitQuad(0.0f, edge, edge * 0.7f, fh - edge, red);
        emitQuad(fw - edge * 0.7f, edge, fw, fh - edge, red);
    }
}

void Osd::render(const OsdData& data) {
    if (!m_shader.valid() || m_vao == 0) return;
    if (data.screenWidth <= 0 || data.screenHeight <= 0) return;
    m_vertices.clear();
    buildLayout(data);
    if (m_vertices.empty()) return;

    glNamedBufferData(m_vbo, (GLsizeiptr)(m_vertices.size() * sizeof(float)), m_vertices.data(), GL_STREAM_DRAW);
    m_shader.use();
    m_shader.setVec2("uScreenSize", glm::vec2((float)data.screenWidth, (float)data.screenHeight));
    m_shader.setInt("uUseTexture", 0);
    m_shader.setInt("uGlow", 0);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(m_vertices.size() / (size_t)kFloatsPerVertex));
    glBindVertexArray(0);
}
