#pragma once
#include "engine/mesh.hpp"
#include "scene/artifacts.hpp"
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
    // Scan textures are world-anchored. Moving suits, fish and artifacts keep
    // their own materials. Chunked terrain and static debris share the deck maps.
    bool weatherable(size_t index) const {
        if (index >= m_opaque.size()-m_dynamicItems.size()) return false;
        const Mesh* mesh = m_opaque[index].mesh;
        return mesh==&m_wreck || mesh==&m_rusticles || mesh==&m_debris ||
               mesh==&m_seabed || index>=m_baseItems.size();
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

    // Anchors used for camera framing / debug.
    glm::vec3 stemHead() const { return glm::vec3(0.0f, 12.0f, -6.0f); }
    const std::vector<Room>& rooms() const { return m_rooms; }
    // Indices in opaqueItems() of the per-room draw items (parallel to rooms()).
    const std::vector<int>& roomItemIndices() const { return m_roomItems; }

private:
    void buildBaseItems();
    void refreshDrawItems();

    Mesh m_wreck, m_rusticles, m_debris, m_seabed;
    Mesh m_argus;
    Mesh m_gear;
    std::vector<std::unique_ptr<Mesh>> m_roomMeshes;
    std::vector<Room> m_rooms;
    std::vector<int> m_roomItems;

    std::vector<std::unique_ptr<Mesh>> m_pickupMeshes;
    std::vector<PickupInfo> m_pickupInfo;
    std::vector<int> m_pickupItems;

    std::vector<DrawItem> m_baseItems;
    std::vector<DrawItem> m_dynamicItems;
    std::vector<DrawItem> m_opaque;
    int m_argusItem = -1;
    int m_gearItem = -1;
    int m_seabedItem = -1;
    unsigned m_chunkRevision = 0;

    MaterialLibrary m_materials;
    int m_triangles = 0;
};
