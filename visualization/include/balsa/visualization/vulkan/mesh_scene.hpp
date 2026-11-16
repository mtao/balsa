#pragma once
#include <memory>
#include <string>
#include <vector>

#include "balsa/scene_graph/BasicShading.hpp"
#include "balsa/scene_graph/Camera.hpp"
#include "balsa/scene_graph/DrawableGroup.hpp"
#include "balsa/scene_graph/Environment.hpp"
#include "balsa/scene_graph/Light.hpp"
#include "balsa/scene_graph/lighting.hpp"
#include "balsa/scene_graph/MeshGeometry.hpp"
#include "balsa/scene_graph/MeshInstance.hpp"
#include "balsa/scene_graph/Object.hpp"
#include "balsa/visualization/vulkan/mesh_pipeline.hpp"
#include "balsa/visualization/vulkan/mesh_render_state.hpp"
#include "balsa/visualization/vulkan/scene_base.hpp"

namespace balsa::visualization::vulkan {

class VulkanMeshDrawable;

// ── MeshScene ────────────────────────────────────────────────────────
//
// SceneBase subclass that uses a scene graph for camera and mesh
// management.  Owns:
//
//   - A root scene_graph::Object (the scene graph root)
//   - A camera Object (child of root) with a Camera feature
//   - A DrawableGroup (flat registry of all VulkanMeshDrawables)
//   - A MeshPipelineManager (shared by all drawables)
//
// Lifecycle:
//   1. Construct MeshScene
//   2. Add meshes via add_mesh() — creates an Object with a MeshInstance
//      (showing a new MeshGeometry), BasicShading and VulkanMeshDrawable
//   3. Call initialize(film) — creates pipeline manager, inits all
//      VulkanMeshDrawables
//   4. Each frame: Window calls begin_render_pass → draw → end_render_pass
//   5. On teardown: release_vulkan_resources() destroys everything
//
// Thread-safety: NOT thread-safe — call only from the rendering thread.

class MeshScene : public SceneBase {
  public:
    explicit MeshScene(const shaders::ShaderLibrary &library =
                           shaders::builtin_shader_library());
    ~MeshScene() override;

    // Non-copyable, non-movable (holds Vulkan resources + raw Film pointer)
    MeshScene(const MeshScene &) = delete;
    MeshScene &operator=(const MeshScene &) = delete;
    MeshScene(MeshScene &&) = delete;
    MeshScene &operator=(MeshScene &&) = delete;

    // ── SceneBase overrides ─────────────────────────────────────────

    // Initialize the pipeline manager and all VulkanMeshDrawables.
    void initialize(Film &film) override;

    // Draw all visible drawables.
    void draw(Film &film) override;

    // Destroy all Vulkan resources (pipeline manager, drawables, UBOs).
    // Idempotent — safe to call from both the renderer and destructor.
    void release_vulkan_resources() override;

    // ── Mesh management (scene graph API) ───────────────────────────

    // Add a mesh to the scene.  Creates a child Object under the root
    // with a MeshInstance showing `geometry` (a new, empty one if null),
    // BasicShading and VulkanMeshDrawable.  Returns the Object, owned by
    // the scene, so the caller can set shading and transforms.
    //
    // If the scene is already initialized, the VulkanMeshDrawable is
    // immediately init'd with the Film.
    scene_graph::Object &
        add_mesh(const std::string &name = "Mesh",
                 std::shared_ptr<scene_graph::MeshGeometry> geometry = nullptr);
    // Same, taking ownership of a geometry value.
    scene_graph::Object &add_mesh(const std::string &name,
                                  scene_graph::MeshGeometry geometry);

    // Adds an Object tree (e.g. a glTF scene) under the root, with drawables
    // for its meshes.
    scene_graph::Object &
        add_object(std::unique_ptr<scene_graph::Object> object);

    // Remove a mesh Object (and its descendants) from the scene by
    // pointer, releasing their GPU resources.  Returns true if found and
    // removed.
    bool remove_mesh(const scene_graph::Object *obj);

    // Number of mesh Objects in the scene.
    std::size_t mesh_count() const;

    // Access mesh Objects by index (children of root that have a
    // MeshInstance).
    // Returns nullptr if index is out of range.
    scene_graph::Object *mesh_object(std::size_t index);
    const scene_graph::Object *mesh_object(std::size_t index) const;

    // ── Camera ──────────────────────────────────────────────────────

    // The active camera's Camera feature.
    scene_graph::Camera &camera();
    const scene_graph::Camera &camera() const;

    // The active camera Object (for reading position/orientation).
    scene_graph::Object &camera_object();
    const scene_graph::Object &camera_object() const;

    // The viewport camera: what you navigate with.  Owned by the scene but
    // not part of its graph (not under root(), so not in scene trees).
    scene_graph::Object &default_camera_object() {
        return *_default_camera_object;
    }
    const scene_graph::Object &default_camera_object() const {
        return *_default_camera_object;
    }

    // The active camera Object (may differ from the default).
    // Returns the default camera if no other camera has been activated.
    scene_graph::Object &active_camera_object() {
        return *_active_camera_object;
    }
    const scene_graph::Object &active_camera_object() const {
        return *_active_camera_object;
    }

    // Set the active camera.  Pass nullptr to revert to the default.
    // The Object must have a Camera feature.
    void set_active_camera(scene_graph::Object *cam_obj);

    // Returns true if the active camera is the default camera.
    bool is_default_camera_active() const {
        return _active_camera_object == _default_camera_object;
    }

    // Convenience: set camera position via look_at parameters.
    // Always operates on the **default** camera Object.
    void look_at(const scene_graph::Vec3f &eye,
                 const scene_graph::Vec3f &center,
                 const scene_graph::Vec3f &up);

    // Convenience: set perspective projection on the camera.
    void set_perspective(float fov_y, float aspect, float near, float far);

    // Convenience: update aspect ratio (e.g. on window resize).
    void update_aspect(float aspect);

    // ── Scene graph access ──────────────────────────────────────────

    scene_graph::Object &root() { return _scene_root; }
    const scene_graph::Object &root() const { return _scene_root; }

    scene_graph::DrawableGroup &drawable_group() { return _drawable_group; }
    const scene_graph::DrawableGroup &drawable_group() const {
        return _drawable_group;
    }

    // ── Drawable helpers ───────────────────────────────────────────

    // Ensure an Object has a VulkanMeshDrawable.  If the Object has a
    // MeshInstance but no VulkanMeshDrawable, one is emplaced (with a
    // BasicShading if missing) and initialized (if the scene is already
    // initialized).  No-op if the Object already has a VulkanMeshDrawable
    // or has no MeshInstance.
    void ensure_drawable(scene_graph::Object &obj);
    // ensure_drawable for obj and its descendants.
    void ensure_drawables(scene_graph::Object &obj);

    // ── Pipeline manager access (for advanced use) ──────────────────

    MeshPipelineManager &pipeline_manager() { return _pipeline_manager; }
    const MeshPipelineManager &pipeline_manager() const {
        return _pipeline_manager;
    }

    // ── Scene lighting ──────────────────────────────────────────────

    // Scene-wide ambient light (a feature of the root).  Finding, resolving
    // and placing lights are scene_graph/lighting.hpp's.
    scene_graph::Environment &environment() { return *_environment; }
    const scene_graph::Environment &environment() const { return *_environment; }

    // The active camera, or the default one if it has none.
    [[nodiscard]] auto active_camera() const -> const scene_graph::Camera &;

    // Where new lights go by default: a permanent "Lights" Object under
    // the root.  A new scene has one directional light in it.
    scene_graph::Object &light_collection() { return *_light_collection; }

    // Adds an Object with a Light of shape's type under parent (the light
    // collection by default), at the active camera's pose so it lights
    // what is in view.
    // Gives obj a Camera (if it has none) with the viewport's lens: field
    // of view and axis, clipping and exposure.  obj keeps its transform.
    scene_graph::Camera &make_camera(scene_graph::Object &obj);
    // A new camera under parent (the root by default) at the viewport's
    // pose, with its lens. On placement failure, the scene is unchanged.
    [[nodiscard]] auto add_camera_from_view(scene_graph::Object *parent = nullptr)
        -> std::expected<scene_graph::Object *, scene_graph::TransformError>;

    // On placement failure, the scene is unchanged.
    [[nodiscard]] auto add_light(scene_graph::Light::Shape shape,
                                 scene_graph::Object *parent = nullptr)
        -> std::expected<scene_graph::Object *, scene_graph::TransformError>;

  private:
    // Scene graph
    scene_graph::Object _scene_root;
    scene_graph::Object _viewport{"Viewport"};
    scene_graph::Object *_default_camera_object = nullptr;
    scene_graph::Object *_active_camera_object = nullptr;
    scene_graph::Camera *_default_camera = nullptr;
    scene_graph::Environment *_environment = nullptr;
    scene_graph::Object *_light_collection = nullptr;
    scene_graph::DrawableGroup _drawable_group;

    // Vulkan resources
    MeshPipelineManager _pipeline_manager;
    Film *_film = nullptr;
    bool _initialized = false;
};

} // namespace balsa::visualization::vulkan
