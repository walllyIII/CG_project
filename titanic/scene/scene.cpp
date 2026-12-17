#include "scene/scene.hpp"
#include "scene/hull.hpp"
#include "scene/railings.hpp"
#include "scene/anchors.hpp"
#include "scene/fittings.hpp"
#include "scene/rusticles.hpp"
#include "scene/debris.hpp"
#include "scene/debris_field.hpp"
#include "scene/stern.hpp"
#include "scene/seabed.hpp"
#include "scene/seabed_chunks.hpp"
#include "scene/superstructure.hpp"
#include "scene/boatdeck.hpp"
#include "scene/deckgear.hpp"
#include "scene/forecastle.hpp"
#include "scene/wreckbreak.hpp"
#include "scene/plates.hpp"
#include "scene/hulltrim.hpp"
#include "scene/argonaut.hpp"
#include "scene/ads_gear.hpp"
#include "scene/interior_cargo.hpp"
#include "scene/interior_stairs.hpp"
#include "scene/interior_boiler.hpp"
#include "scene/interior_marconi.hpp"
#include "scene/collision.hpp"
#include "scene/fauna.hpp"
#include "engine/log.hpp"

void Scene::build() {
    m_materials.build();

    // Steelwork (hull + everything bolted to it) is merged into one mesh: one draw
    // call per pass. Rusticles and debris stay separate so they can be toggled.
    MeshData wreck = hull::buildBow();
    const size_t hullTriangles = wreck.triangles();
    wreck.append(railings::build());
    wreck.append(anchors::build());
    wreck.append(fittings::build());
    const size_t fittingsTriangles = wreck.triangles() - hullTriangles;
    wreck.append(deckgear::build());
    const size_t deckgearTriangles = wreck.triangles() - hullTriangles - fittingsTriangles;
    wreck.append(superstructure::build());
    wreck.append(boatdeck::build());
    wreck.append(forecastle::build());
    const size_t superstructureTriangles =
        wreck.triangles() - hullTriangles - fittingsTriangles - deckgearTriangles;
    wreck.append(wreckbreak::build());
    wreck.append(plates::build());
    wreck.append(hulltrim::build());
    wreck.append(debris_field::build());
    wreck.append(stern::build());
    const MeshData rusticleData = rusticles::build();
    const MeshData debrisData = debris::build();
    // The W2 chunked-LOD seabed (scene/seabed_chunks.*) replaces the legacy single 512^2
    // sheet; building/uploading the old 524k-tri mesh only to hide it wastes startup time.
    const MeshData seabedData;
    const MeshData argusData = argonaut::build();
    const MeshData gearData = ads_gear::build();

    m_wreck.upload(wreck.vertices, wreck.indices,GL_TRIANGLES,9.f);
    m_rusticles.upload(rusticleData.vertices, rusticleData.indices,GL_TRIANGLES,5.f);
    m_debris.upload(debrisData.vertices, debrisData.indices,GL_TRIANGLES,10.f);
    m_seabed.upload(seabedData.vertices, seabedData.indices);
    m_argus.upload(argusData.vertices, argusData.indices);
    m_gear.upload(gearData.vertices, gearData.indices);

    // W3 interiors: each room is a closed mesh with one portal quad. Portal culling is
    // done by the renderer; the rooms are registered here in roomId order.
    m_roomMeshes.clear();
    m_rooms.clear();
    collision::clearCarvedRooms();
    for (Room room : {interior_cargo::build(), interior_stairs::build(), interior_boiler::build(),
                     interior_marconi::build()}) {
        if (room.mesh.triangles() == 0) continue;
        auto mesh = std::make_unique<Mesh>();
        mesh->upload(room.mesh.vertices, room.mesh.indices);
        if (!mesh->valid()) continue;
        m_roomMeshes.push_back(std::move(mesh));
        m_rooms.push_back(room);
        collision::addCarvedRoom(m_rooms.back().boundsMin, m_rooms.back().boundsMax,
                                 m_rooms.back().portal);
        logger::info("room '%s' (%d): %zu tris (carved for collision)", m_rooms.back().name,
                     m_rooms.back().roomId, room.mesh.triangles());
    }

    // W4 collectables: each artifact is its own DrawItem so the quest system can hide it.
    m_pickupMeshes.clear();
    m_pickupInfo.clear();
    m_pickupItems.clear();
    for (artifacts::Pickup pickup : artifacts::pickups()) {
        if (pickup.mesh.triangles() == 0) continue;
        auto mesh = std::make_unique<Mesh>();
        mesh->upload(pickup.mesh.vertices, pickup.mesh.indices);
        if (!mesh->valid()) continue;
        PickupInfo info;
        info.position = pickup.position;
        info.radius = pickup.radius;
        info.id = pickup.id;
        info.name = pickup.name;
        info.sideQuest = m_pickupInfo.size() >= 4;   // mainline first, side quest after
        m_pickupMeshes.push_back(std::move(mesh));
        m_pickupInfo.push_back(info);
        logger::info("pickup '%s' (%s): %zu tris", pickup.name.c_str(), pickup.id.c_str(),
                     pickup.mesh.triangles());
    }

    // W5 living layer: fish shoals, sessile life, shark, squid cameo, cable tangles.
    fauna::build();

    seabed_chunks::build();
    buildBaseItems();

    m_triangles = (int)(wreck.triangles() + rusticleData.triangles() + debrisData.triangles() + seabedData.triangles() +
                        gearData.triangles());
    logger::info("scene built: %d triangles (%zu draw items, %zu rooms)", m_triangles, m_opaque.size(), m_rooms.size());
    logger::info("  wreck     : %zu tris (shell + decks %zu, fittings %zu, deck gear %zu, superstructure %zu, break %zu)",
                 wreck.triangles(), hullTriangles, fittingsTriangles, deckgearTriangles, superstructureTriangles,
                 wreck.triangles() - hullTriangles - fittingsTriangles - deckgearTriangles - superstructureTriangles);
    logger::info("  argus     : %zu tris", argusData.triangles());
    logger::info("  gear      : %zu tris", gearData.triangles());
    logger::info("  rusticles : %zu tris", rusticleData.triangles());
    logger::info("  debris    : %zu tris", debrisData.triangles());
    logger::info("  seabed    : %zu tris", seabedData.triangles());
}

void Scene::buildBaseItems() {
    m_baseItems.clear();
    m_roomItems.clear();
    m_pickupItems.clear();
    m_argusItem = -1;
    m_gearItem = -1;
    m_seabedItem = -1;
    auto add = [&](const Mesh* mesh, int material, bool castShadow) {
        if (mesh && mesh->valid()) m_baseItems.push_back(DrawItem{mesh, glm::mat4(1.0f), material, castShadow});
    };
    add(&m_seabed, material_id::kSediment, false);
    if (!m_baseItems.empty()) m_seabedItem = (int)m_baseItems.size() - 1;
    add(&m_wreck, material_id::kCorrosion, true);
    add(&m_rusticles, material_id::kCorrosion, true);
    add(&m_debris, material_id::kCorrosion, true);
    for (auto& mesh : m_roomMeshes) {
        add(mesh.get(), material_id::kCorrosion, true);
        m_roomItems.push_back((int)m_baseItems.size() - 1);
    }
    for (auto& mesh : m_pickupMeshes) {
        add(mesh.get(), material_id::kCorrosion, true);
        m_pickupItems.push_back((int)m_baseItems.size() - 1);
    }
    // The DSV must not cast shadows: its own Argus flood sits inside it, so a shadow
    // pass would black out the whole wreck underneath. Same for the first-person gear.
    add(&m_argus, material_id::kCorrosion, false);
    if (m_argus.valid()) m_argusItem = (int)m_baseItems.size() - 1;
    add(&m_gear, material_id::kCorrosion, false);
    if (m_gear.valid()) m_gearItem = (int)m_baseItems.size() - 1;
    m_chunkRevision = seabed_chunks::revision();
    refreshDrawItems();
}

void Scene::refreshDrawItems() {
    m_opaque = m_baseItems;
    // Drop the legacy single-sheet seabed once the chunked LOD takes over.
    if (seabed_chunks::ready() && m_seabedItem >= 0 && !m_opaque.empty()) {
        const size_t idx = (size_t)m_seabedItem;
        m_opaque[idx].mesh = nullptr;   // keep indices stable; the renderer skips null meshes
        m_opaque[idx].castShadow = false;
    }
    const auto& chunks = seabed_chunks::items();
    for (const DrawItem& item : chunks) m_opaque.push_back(item);
    for (const DrawItem& item : m_dynamicItems) m_opaque.push_back(item);
}

void Scene::destroy() {
    fauna::destroy();
    m_roomMeshes.clear();
    m_rooms.clear();
    m_pickupMeshes.clear();
    m_pickupInfo.clear();
    m_dynamicItems.clear();
    m_wreck.destroy();
    m_rusticles.destroy();
    m_debris.destroy();
    m_seabed.destroy();
    m_argus.destroy();
    m_gear.destroy();
    m_argusItem = -1;
    m_gearItem = -1;
    m_seabedItem = -1;
    m_baseItems.clear();
    m_materials.destroy();
    m_opaque.clear();
    m_triangles = 0;
    seabed_chunks::destroy();
}

int Scene::triangleCount() const { return m_triangles; }

void Scene::setArgusTransform(const glm::mat4& model) {
    if (m_argusItem >= 0 && m_argusItem < (int)m_baseItems.size()) m_baseItems[(size_t)m_argusItem].model = model;
    if (m_argusItem >= 0 && m_argusItem < (int)m_opaque.size()) m_opaque[(size_t)m_argusItem].model = model;
}

void Scene::setGearTransform(const glm::mat4& model) {
    if (m_gearItem >= 0 && m_gearItem < (int)m_baseItems.size()) m_baseItems[(size_t)m_gearItem].model = model;
    if (m_gearItem >= 0 && m_gearItem < (int)m_opaque.size()) m_opaque[(size_t)m_gearItem].model = model;
}

// Visibility instead of a degenerate model matrix (a zero/NaN matrix crashes the normal path).
void Scene::setGearVisible(bool visible) {
    if (m_gearItem < 0) return;
    const Mesh* mesh = visible ? &m_gear : nullptr;
    if (m_gearItem < (int)m_baseItems.size()) m_baseItems[(size_t)m_gearItem].mesh = mesh;
    if (m_gearItem < (int)m_opaque.size()) m_opaque[(size_t)m_gearItem].mesh = mesh;
}

void Scene::update(const glm::vec3& focus) {
    seabed_chunks::update(focus);
    if (seabed_chunks::revision() != m_chunkRevision) {
        m_chunkRevision = seabed_chunks::revision();
        refreshDrawItems();
    }
}
void Scene::setDynamicItems(const std::vector<DrawItem>& items) {
    m_dynamicItems = items;
    refreshDrawItems();
}

void Scene::setPickupVisible(int index, bool visible) {
    if (index < 0 || index >= (int)m_pickupItems.size()) return;
    const int itemIndex = m_pickupItems[(size_t)index];
    const Mesh* mesh = nullptr;
    if (visible && index < (int)m_pickupMeshes.size()) mesh = m_pickupMeshes[(size_t)index].get();
    if (itemIndex >= 0 && itemIndex < (int)m_baseItems.size()) m_baseItems[(size_t)itemIndex].mesh = mesh;
    if (itemIndex >= 0 && itemIndex < (int)m_opaque.size()) m_opaque[(size_t)itemIndex].mesh = mesh;
}
