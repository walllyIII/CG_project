#include "scene/scene.hpp"
#include "scene/startup.hpp"
#include "scene/hull.hpp"
#include "scene/slide.hpp"
#include "scene/talus.hpp"
#include "engine/texture.hpp"
#include "scene/railings.hpp"
#include "scene/anchors.hpp"
#include "scene/fittings.hpp"
#include "scene/rusticles.hpp"
#include "scene/debris.hpp"
#include "scene/debris_field.hpp"
#include "scene/stern.hpp"
#include "scene/seabed_chunks.hpp"
#include "scene/superstructure.hpp"
#include "scene/boatdeck.hpp"
#include "scene/deckgear.hpp"
#include "scene/forecastle.hpp"
#include "scene/wreckbreak.hpp"
#include "scene/break_plant.hpp"
#include "scene/plates.hpp"
#include "scene/hulltrim.hpp"
#include "scene/argonaut.hpp"
#include "scene/ads_gear.hpp"
#include "scene/interior_cargo.hpp"
#include "scene/interior_b64.hpp"
#include "scene/interior_stairs.hpp"
#include "scene/interior_boiler.hpp"
#include "scene/interior_marconi.hpp"
#include "scene/collision.hpp"
#include "scene/fauna.hpp"
#include "engine/log.hpp"

void Scene::build() {
    // Mesh builders own their output and RNGs. Preserve the exact old
    // append and upload order irrespective of worker completion order.
    logger::info("startup: %u extra loading slots",startup::workers());
    auto driftJob=startup::prepare(0,[]{
        auto displaced=slide::build();
        auto bed=talus::build(displaced);
        return std::make_pair(std::move(displaced),std::move(bed));
    });
    auto superJob=startup::prepare(1,[]{
        MeshData crust;
        auto body=superstructure::build(&crust);
        return std::make_pair(std::move(body),std::move(crust));
    });
    auto breakJob=startup::prepare(2,[]{
        MeshData fine;
        auto body=wreckbreak::build(&fine);
        return std::make_pair(std::move(body),std::move(fine));
    });
    auto deckJob=startup::prepare(3,[]{return boatdeck::build();});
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
    MeshData crust;
    {
        auto body=superJob.get();
        wreck.append(body.first);
        crust=std::move(body.second);
    }
    wreck.append(deckJob.get());
    wreck.append(forecastle::build());
    const size_t superstructureTriangles =
        wreck.triangles() - hullTriangles - fittingsTriangles - deckgearTriangles;
    {
        auto fracture=breakJob.get();
        wreck.append(fracture.first);
        const auto& fine=fracture.second;
        m_fractureFine.upload(fine.vertices,fine.indices,GL_TRIANGLES,2.f);
        logger::info("fracture close detail: %zu tris",fine.triangles());
    }
    wreck.append(plates::build());
    {
        const auto driftSet=driftJob.get();
        wreck.append(driftSet.first);
        const auto& drift=driftSet.second;
        m_talus.upload(drift.rubble.vertices, drift.rubble.indices, GL_TRIANGLES, 3.f);
        m_sedimentContact = tex::create2D(talus::width, talus::height, GL_RG8, GL_RG,
                                          GL_UNSIGNED_BYTE, drift.pixels.data(), true, false);
        logger::info("settled debris: %zu tris", drift.rubble.triangles());
    }
    auto cabinJob=startup::prepare(0,[]{return interior_b64::build();});
    wreck.append(hulltrim::build(&crust));
    m_crust.upload(crust.vertices,crust.indices,GL_TRIANGLES,1.8f);
    logger::info("gallery oxide: %zu tris",crust.triangles());
    crust={};
    wreck.append(debris_field::build());
    wreck.append(stern::build());
    const MeshData rusticleData = rusticles::build();
    const MeshData debrisData = debris::build();
    const MeshData argusData = argonaut::build();
    const MeshData gearData = ads_gear::build();

    // Keep a close lamp from submitting the decks above and below the
    // camera in one batch, especially at the torn promenade and the hatches.
    m_wreck.upload(wreck.vertices, wreck.indices,GL_TRIANGLES,4.f);
    const size_t allSteel=wreck.triangles();
    wreck={};
    m_rusticles.upload(rusticleData.vertices, rusticleData.indices,GL_TRIANGLES,5.f);
    m_debris.upload(debrisData.vertices, debrisData.indices,GL_TRIANGLES,10.f);
    m_argus.upload(argusData.vertices, argusData.indices);
    m_gear.upload(gearData.vertices, gearData.indices);
    const auto arm=ads_gear::manipulator();
    for(size_t i=0;i<arm.size();++i)m_joints[i].upload(arm[i].vertices,arm[i].indices);

    // W3 interiors: each room is a closed mesh with one portal quad. Portal culling is
    // done by the renderer; the rooms are registered here in roomId order.
    m_roomMeshes.clear();
    m_rooms.clear();
    collision::clearCarvedRooms();
    // Keep only metadata and the GPU mesh after upload. Building rooms
    // in sequence also avoids an initializer_list of full geometry copies.
    auto uploadRoom = [&](Room room) {
        const auto count = room.mesh.triangles();
        if (count == 0) return;
        auto mesh = std::make_unique<Mesh>();
        mesh->upload(room.mesh.vertices, room.mesh.indices,GL_TRIANGLES,2.5f);
        if (!mesh->valid()) return;
        m_roomMeshes.push_back(std::move(mesh));
        room.mesh = {};
        m_rooms.emplace_back(std::move(room));
        collision::addCarvedRoom(m_rooms.back().boundsMin, m_rooms.back().boundsMax,
                                 m_rooms.back().portal);
        logger::info("room '%s' (%d): %zu tris (carved for collision)", m_rooms.back().name,
                     m_rooms.back().roomId, count);
    };
    uploadRoom(interior_cargo::build());
    uploadRoom(interior_stairs::build());
    uploadRoom(interior_boiler::build());
    uploadRoom(cabinJob.get());
    uploadRoom(interior_marconi::build());

    for(int j=0;j<manifest::parts;++j) {
        const auto part=manifest::Part(j);
        if(part!=manifest::Part::Insert) {
            const auto geo=manifest::build(part);
            m_caseProps[j].upload(geo.vertices,geo.indices);
        }
        const int id=manifest::roomId(part);
        m_caseRooms[j]=-1;
        for(size_t r=0;r<m_rooms.size();++r)
            if(m_rooms[r].roomId==id)m_caseRooms[j]=int(r);
        if(m_caseProps[j].valid())
            logger::info("B-64 part %d, room %d, triangles %u", j,id,m_caseProps[j].indexCount()/3);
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

    logger::info("base scene: %d triangles (%zu draw items, %zu rooms)", triangleCount(), m_opaque.size(), m_rooms.size());
    logger::info("  wreck     : %zu tris (shell + decks %zu, fittings %zu, deck gear %zu, superstructure %zu, other steelwork %zu)",
                 allSteel, hullTriangles, fittingsTriangles, deckgearTriangles, superstructureTriangles,
                 allSteel - hullTriangles - fittingsTriangles - deckgearTriangles - superstructureTriangles);
    logger::info("  argus     : %zu tris", argusData.triangles());
    logger::info("  gear      : %zu tris", gearData.triangles());
    logger::info("  rusticles : %zu tris", rusticleData.triangles());
    logger::info("  debris    : %zu tris", debrisData.triangles());
}

void Scene::buildBaseItems() {
    m_baseItems.clear();
    m_roomItems.clear();
    m_pickupItems.clear();
    m_argusItem = -1;
    m_gearItem = -1;
    auto add = [&](const Mesh* mesh, int material, bool castShadow) {
        if (mesh && mesh->valid()) m_baseItems.push_back(DrawItem{mesh, glm::mat4(1.0f), material, castShadow});
    };
    add(&m_wreck, material_id::kCorrosion, true);
    add(&m_crust, material_id::kCorrosion, true);
    // The loose carpet rides the deforming bed. Like the terrain itself
    // it receives lamp shadows and participates in screen-space occlusion.
    add(&m_talus, material_id::kCorrosion, false);
    m_fractureFineItem=int(m_baseItems.size());
    m_baseItems.push_back({nullptr,glm::mat4(1.f),material_id::kCorrosion,true});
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
    // Keep stable slots even while a recovered key or cleared silt is hidden.
    m_caseFirst=m_baseItems.size();
    for(auto& part:m_caseProps)
        m_baseItems.push_back({&part,glm::mat4(1.f),material_id::kCorrosion,true});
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
    const auto& chunks = seabed_chunks::items();
    m_opaque.insert(m_opaque.end(), chunks.begin(), chunks.end());
    m_dynamicStart = m_opaque.size();
}

void Scene::destroy() {
    fauna::destroy();
    m_roomMeshes.clear();
    m_rooms.clear();
    m_pickupMeshes.clear();
    m_pickupInfo.clear();
    m_crust.destroy();
    m_talus.destroy();
    if (m_sedimentContact) glDeleteTextures(1, &m_sedimentContact);
    m_sedimentContact = 0;
    m_wreck.destroy();
    for(auto& part:m_caseProps)part.destroy();
    m_fractureFine.destroy();
    m_fractureFineItem=-1;
    m_rusticles.destroy();
    m_debris.destroy();
    m_argus.destroy();
    m_gear.destroy();
    for(auto& mesh:m_joints)mesh.destroy();
    m_argusItem = -1;
    m_gearItem = -1;
    m_dynamicStart = 0;
    m_baseItems.clear();
    m_materials.destroy();
    m_opaque.clear();
    seabed_chunks::destroy();
}

int Scene::triangleCount() const {
    // Resident draw list before frustum/portal culling, including streamed chunks.
    int total = 0;
    for (const auto& item : m_opaque) {
        if (item.mesh) total += (int)(item.mesh->indexCount() / 3);
    }
    return total;
}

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
    if (m_fractureFineItem>=0 && m_fractureFine.valid()) {
        const size_t i=size_t(m_fractureFineItem);
        const bool visible=break_plant::visibleDetail(focus,m_baseItems[i].mesh!=nullptr);
        m_opaque[i].mesh=m_baseItems[i].mesh=visible?&m_fractureFine:nullptr;
    }
    seabed_chunks::update(focus);
    if (seabed_chunks::revision() != m_chunkRevision) {
        m_chunkRevision = seabed_chunks::revision();
        refreshDrawItems();
    }
}
void Scene::setDynamicItems(const std::vector<DrawItem>& items) {
    m_opaque.resize(m_dynamicStart);
    m_opaque.insert(m_opaque.end(), items.begin(), items.end());
}

void Scene::setCaseState(bool keyTaken,bool jewelTaken,float clearing,float open,const manifest::LockPose& pose) {
    using namespace manifest;
    auto place=[&](Part part,bool visible,glm::mat4 model=glm::mat4(1.f)) {
        const size_t i=m_caseFirst+size_t(part);
        if(i>=m_baseItems.size() || i>=m_opaque.size())return;
        auto& slot=m_baseItems[i];
        const auto shape=part==Part::Insert ? Part::Key : part;
        slot.mesh=visible?&m_caseProps[int(shape)]:nullptr;
        slot.model=model;
        m_opaque[i]=slot;
    };
    place(Part::Key,!keyTaken);
    place(Part::Jewel,!jewelTaken);
    place(Part::Door,true,doorModel(open));
    place(Part::Wheel,true,wheelModel(open));
    place(Part::Insert,pose.inserted,insertModel(open,pose.turned));
    for(int i=0;i<3;++i)
        place(Part(int(Part::Dial0)+i),true,dialModel(open,i,pose.dial[size_t(i)]));
    const V p=lock-up*.40f;
    const auto compress=glm::translate(glm::mat4(1.f),p)*
        glm::scale(glm::mat4(1.f),V(1.f-.51f*clearing,1.f-.95f*clearing,1.f-.51f*clearing))*
        glm::translate(glm::mat4(1.f),-p);
    place(Part::Silt,clearing<1.f,compress);
}

void Scene::appendArm(const glm::mat4& gear,const ads_gear::Actuators& pose) {
    for(size_t i=0;i<pose.size();++i)
        m_opaque.push_back({&m_joints[i],gear*pose[i],material_id::kCorrosion,false});
}
void Scene::appendRecovered(int index,manifest::Target clue,const glm::mat4& model) {
    const Mesh* mesh=nullptr;
    if(index>=0 && index<pickupCount())mesh=m_pickupMeshes[size_t(index)].get();
    else if(clue==manifest::Target::Key)mesh=&m_caseProps[int(manifest::Part::Key)];
    else if(clue==manifest::Target::Jewel)mesh=&m_caseProps[int(manifest::Part::Jewel)];
    const int source=clue==manifest::Target::Key?4:(clue==manifest::Target::Jewel?1:0);
    if(mesh)m_opaque.push_back({mesh,model,material_id::kCorrosion,true,0.f,source});
}

void Scene::setResidue(int index,float amount) {
    if(index<0 || index>=int(m_pickupItems.size()))return;
    const size_t i=size_t(m_pickupItems[size_t(index)]);
    m_baseItems[i].residue=m_opaque[i].residue=glm::clamp(amount,0.f,1.f);
}

void Scene::setPickupVisible(int index, bool visible) {
    if (index < 0 || index >= (int)m_pickupItems.size()) return;
    const int itemIndex = m_pickupItems[(size_t)index];
    const Mesh* mesh = nullptr;
    if (visible && index < (int)m_pickupMeshes.size()) mesh = m_pickupMeshes[(size_t)index].get();
    if (itemIndex >= 0 && itemIndex < (int)m_baseItems.size()) m_baseItems[(size_t)itemIndex].mesh = mesh;
    if (itemIndex >= 0 && itemIndex < (int)m_opaque.size()) m_opaque[(size_t)itemIndex].mesh = mesh;
}
