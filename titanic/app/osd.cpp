#include "app/osd.hpp"
#include "engine/log.hpp"

// PLACEHOLDER OSD (app agent implements stb_easy_font text + laser dots).
bool Osd::init() {
    logger::info("OSD: placeholder (text + laser dots not implemented yet)");
    return true;
}
void Osd::shutdown() {}
void Osd::render(const OsdData&) {}
