#pragma once
#include "engine/mesh.hpp"
#include "scene/artifacts.hpp"
#include "scene/ads_gear.hpp"
#include "scene/case_props.hpp"
#include "scene/materials.hpp"
#include "scene/rooms.hpp"
#include "engine/math.hpp"
#include <memory>
#include <string>
#include <vector>

struct DrawItem {
    const Mesh* mesh = nullptr;
    glm::mat4 model{1.0f};
    int material = 0;
    bool castShadow = true;
    float residue=0.f;
    // Rigid pickup in transit. Retain the object's material coordinates
    // and light response without culling it against the original doorway.
    int sourceRoom=-1;
};

// Metadata of one collectable slot (W4). The mesh lives in its own DrawItem so it can be
// hidden when the artifact is recovered.
struct PickupInfo {
    glm::vec3 position{0.0f};
    float radius = 0.3f;
    std::string id;
    std::string name;
    bool sideQuest = false;
};

class Scene {
public:
    void build();
    void destroy();
    int triangleCount() const;
    GLuint sedimentContact() const { return m_sedimentContact; }
    // Scan textures are world-anchored. Moving suits, fish and artifacts keep
    // their own materials. Chunked terrain and static debris share the deck maps.
    bool weatherable(size_t index) const {
        if (index >= m_dynamicStart) return false;
        const Mesh* mesh = m_opaque[index].mesh;
        return mesh==&m_talus || mesh==&m_crust || mesh==&m_wreck || mesh==&m_fractureFine || mesh==&m_rusticles || mesh==&m_debris ||
               index>=m_baseItems.size();
    }
    const std::vector<DrawItem>& opaqueItems() const { return m_opaque; }
    const MaterialLibrary& materials() const { return m_materials; }
    // The DSV ARGONAUT hovers above the pilot: its model matrix is refreshed every frame
    // from the Argus light position (Scene owns the mesh, the app owns the transform).
    void setArgusTransform(const glm::mat4& model);
    // First-person ADS gear: drawn with the camera-to-world matrix, no shadow casting.
    void setGearTransform(const glm::mat4& model);
    void setGearVisible(bool visible);
    // Called every frame with the camera position: streams the seabed chunk LODs.
    void update(const glm::vec3& focus);
    // Dynamic drawables (fauna, later fish/bubbles): matrices refreshed every frame by
    // their owner (fauna::items()); appended to the draw list after the static items.
    void setDynamicItems(const std::vector<DrawItem>& items);

    // W4 collectables
    int pickupCount() const { return (int)m_pickupInfo.size(); }
    const PickupInfo& pickupInfo(int index) const { return m_pickupInfo[(size_t)index]; }
    void setPickupVisible(int index, bool visible);
    void setResidue(int index,float amount);
    // Append after terrain streaming and fauna, avoiding a second upload.
    void appendArm(const glm::mat4& gear,const ads_gear::Actuators& pose);
    void appendRecovered(int index,manifest::Target clue,const glm::mat4& model);

    void setCaseState(bool keyTaken,bool jewelTaken,float clearing,float open,const manifest::LockPose& lock);
    bool movingCase(size_t drawIndex) const {
        const size_t part=drawIndex-m_caseFirst;
        return part>=size_t(manifest::Part::Door) && part<=size_t(manifest::Part::Dial2);
    }
    int caseRoom(size_t drawIndex) const {
        const size_t part=drawIndex-m_caseFirst;
        return part<manifest::parts ? m_caseRooms[part] : -1;
    }

    // Anchors used for camera framing / debug.
    glm::vec3 stemHead() const { return glm::vec3(0.0f, 12.0f, -6.0f); }
    const std::vector<Room>& rooms() const { return m_rooms; }
    // Indices in opaqueItems() of the per-room draw items (parallel to rooms()).
    const std::vector<int>& roomItemIndices() const { return m_roomItems; }

private:
    void buildBaseItems();
    void refreshDrawItems();

    GLuint m_sedimentContact = 0;
    Mesh m_talus, m_crust, m_wreck, m_rusticles, m_debris, m_fractureFine;
    int m_fractureFineItem = -1;
    Mesh m_caseProps[manifest::parts];
    size_t m_caseFirst=0;
    int m_caseRooms[manifest::parts]{};
    Mesh m_argus;
    Mesh m_gear;
    Mesh m_joints[ads_gear::JointCount];
    std::vector<std::unique_ptr<Mesh>> m_roomMeshes;
    std::vector<Room> m_rooms;
    std::vector<int> m_roomItems;

    std::vector<std::unique_ptr<Mesh>> m_pickupMeshes;
    std::vector<PickupInfo> m_pickupInfo;
    std::vector<int> m_pickupItems;

    std::vector<DrawItem> m_baseItems;
    std::vector<DrawItem> m_opaque;
    int m_argusItem = -1;
    int m_gearItem = -1;
    size_t m_dynamicStart = 0;
    unsigned m_chunkRevision = 0;

    MaterialLibrary m_materials;
};
