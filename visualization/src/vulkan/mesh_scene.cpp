#include "balsa/visualization/vulkan/mesh_scene.hpp"
#include "balsa/scene_graph/Light.hpp"
#include "balsa/visualization/vulkan/BufferUploadBatch.hpp"
#include "balsa/visualization/vulkan/film.hpp"
#include "balsa/visualization/vulkan/logging.hpp"
#include "balsa/visualization/vulkan/vulkan_mesh_drawable.hpp"

#include <algorithm>
#include <format>

#include <spdlog/spdlog.h>
#include <zipper/transform/view.hpp>

namespace balsa::visualization::vulkan {

// ── Constructor / Destructor ─────────────────────────────────────────

MeshScene::MeshScene(const shaders::ShaderLibrary &library)
  : _scene_root("Root"), _pipeline_manager(library) {
    // The viewport camera lives outside the graph; scene cameras are
    // ordinary Objects under the root.
    _default_camera_object = &_viewport;
    _active_camera_object = &_viewport;
    _default_camera = &_viewport.emplace_feature<scene_graph::Camera>();
    _default_camera->set_fov_axis(scene_graph::Camera::FovAxis::ShorterSide);

    auto &lights = _scene_root.add_child("Lights");
    lights.permanent = true;
    _light_collection = &lights;
    // A default key light: down, away from a camera on +Z and from one
    // side.  An ordinary light, independent of the camera.
    auto &key = lights.add_child("Directional Light");
    key.set_rotation_euler(scene_graph::Vec3f{-45.0f, 30.0f, 0.0f});
    key.emplace_feature<scene_graph::Light>(scene_graph::Light::Directional{});

    _environment = &scene_graph::environment(_scene_root);
}

MeshScene::~MeshScene() {
    release_vulkan_resources();
}

// ── SceneBase overrides ──────────────────────────────────────────────

void MeshScene::initialize(Film &film) {
    SceneBase::initialize(film);
    _film = &film;

    // Each drawable allocates concurrent_frame_count() descriptor sets
    // (one per frame-in-flight).  Scale the pool accordingly.
    const uint32_t max_sets = 32 * static_cast<uint32_t>(film.concurrent_frame_count());
    _pipeline_manager.init(film, max_sets);
    _initialized = true;

    // Init any VulkanMeshDrawables that were added before initialize().
    for (auto *drawable : _drawable_group) {
        auto *vmd = dynamic_cast<VulkanMeshDrawable *>(drawable);
        if (vmd && !vmd->is_initialized()) {
            vmd->init(film);
        }
    }

    logger()->debug("MeshScene initialized with {} drawable(s)",
                    _drawable_group.size());
}

void MeshScene::draw(Film &film) {
    if (!_initialized) return;
    ProfileScope profile("MeshScene::draw", spdlog::level::trace);
    BufferUploadBatch uploads(film);

    // Use the active camera for rendering.
    auto *active_cam = _active_camera_object->find_feature<scene_graph::Camera>();
    if (!active_cam) active_cam = _default_camera;

    // Resolve scene-level lighting once per frame.
    const auto lighting = scene_graph::resolve_lighting(_scene_root, *active_cam);

    for (auto *drawable : _drawable_group) {
        auto *vmd = dynamic_cast<VulkanMeshDrawable *>(drawable);
        if (!vmd) continue;
        vmd->set_scene_lighting(lighting);
        vmd->draw(*active_cam, film);
    }
    uploads.submit();
}

void MeshScene::release_vulkan_resources() {
    if (!_initialized) return;

    logger()->debug("MeshScene: releasing Vulkan resources ({} drawables)",
                    _drawable_group.size());

    // Release all VulkanMeshDrawables first (they reference pipeline
    // manager's descriptor pool).
    for (auto *drawable : _drawable_group) {
        auto *vmd = dynamic_cast<VulkanMeshDrawable *>(drawable);
        if (vmd) vmd->release();
    }

    // Then release the pipeline manager (destroys pool, layouts, cached
    // pipelines).
    _pipeline_manager.release();

    _film = nullptr;
    _initialized = false;
}

// ── Mesh management ──────────────────────────────────────────────────

scene_graph::Object &
    MeshScene::add_mesh(const std::string &name,
                        std::shared_ptr<scene_graph::MeshGeometry> geometry) {
    if (!geometry) geometry = std::make_shared<scene_graph::MeshGeometry>();
    auto &obj = _scene_root.add_child(name);
    obj.emplace_feature<scene_graph::MeshInstance>(std::move(geometry));
    obj.emplace_feature<scene_graph::BasicShading>();
    auto &vmd = obj.emplace_feature<VulkanMeshDrawable>(
      _drawable_group, _pipeline_manager);

    // If the scene is already initialized, init the drawable now.
    if (_initialized && _film) {
        vmd.init(*_film);
    }

    return obj;
}

scene_graph::Object &MeshScene::add_mesh(const std::string &name,
                                         scene_graph::MeshGeometry geometry) {
    return add_mesh(
        name, std::make_shared<scene_graph::MeshGeometry>(std::move(geometry)));
}

scene_graph::Object &
    MeshScene::add_object(std::unique_ptr<scene_graph::Object> object) {
    auto &added = _scene_root.add_child(std::move(object));
    ensure_drawables(added);
    return added;
}

void MeshScene::ensure_drawables(scene_graph::Object &obj) {
    ensure_drawable(obj);
    for (auto &child : obj.children()) { ensure_drawables(*child); }
}

void MeshScene::ensure_drawable(scene_graph::Object &obj) {
    // If the Object shows a mesh but has no VulkanMeshDrawable, add one.
    if (!obj.find_feature<scene_graph::MeshInstance>()) return;
    if (obj.find_feature<VulkanMeshDrawable>()) return;
    if (!obj.find_feature<scene_graph::BasicShading>()) {
        // Default layers for the mesh's dimension, fitted to it.
        const auto *geometry = obj.find_feature<scene_graph::MeshInstance>()->geometry();
        obj.emplace_feature<scene_graph::BasicShading>(
               scene_graph::make_default_mesh_render_layers(
                   geometry ? geometry->dimension() : 2))
            .fit_to_geometry();
    }

    auto &vmd = obj.emplace_feature<VulkanMeshDrawable>(
      _drawable_group, _pipeline_manager);

    if (_initialized && _film) {
        vmd.init(*_film);
    }
}

bool MeshScene::remove_mesh(const scene_graph::Object *obj) {
    if (!obj) return false;

    auto &children = _scene_root.children();
    auto it = std::find_if(children.begin(), children.end(), [obj](const auto &p) { return p.get() == obj; });
    if (it == children.end()) return false;

    // Wait for the GPU to finish all in-flight command buffers before
    // releasing resources.  Without this, removing a mesh mid-frame
    // (e.g. when the BVH overlay rebuilds during ImGui interaction)
    // destroys buffers still referenced by queued draw commands,
    // causing a VK_ERROR_DEVICE_LOST.
    if (_initialized && _film) {
        _film->device().waitIdle();
    }

    // Release the subtree's GPU resources first.
    const auto release = [](this const auto &self, scene_graph::Object &o) -> void {
        if (auto *vmd = o.find_feature<VulkanMeshDrawable>()) vmd->release();
        for (auto &child : o.children()) self(*child);
    };
    release(**it);

    // Remove from the scene graph.  The Object's destructor will
    // unregister its VulkanMeshDrawable from the DrawableGroup.
    // We need to use detach via the object itself.
    // Since children are owned by root, we need to remove from root's
    // children list.  Object doesn't expose erase-by-iterator, so
    // we use detach() on the child itself.
    auto *mutable_obj = const_cast<scene_graph::Object *>(obj);
    auto detached = mutable_obj->detach();
    // detached goes out of scope and is destroyed.

    return true;
}

std::size_t MeshScene::mesh_count() const {
    std::size_t count = 0;
    for (auto &child : _scene_root.children()) {
        if (child->find_feature<scene_graph::MeshInstance>()) {
            ++count;
        }
    }
    return count;
}

scene_graph::Object *MeshScene::mesh_object(std::size_t index) {
    std::size_t count = 0;
    for (auto &child : _scene_root.children()) {
        if (child->find_feature<scene_graph::MeshInstance>()) {
            if (count == index) return child.get();
            ++count;
        }
    }
    return nullptr;
}

const scene_graph::Object *MeshScene::mesh_object(std::size_t index) const {
    std::size_t count = 0;
    for (auto &child : _scene_root.children()) {
        if (child->find_feature<scene_graph::MeshInstance>()) {
            if (count == index) return child.get();
            ++count;
        }
    }
    return nullptr;
}

// ── Camera accessors ────────────────────────────────────────────────

scene_graph::Camera &MeshScene::camera() {
    auto *cam = _active_camera_object->find_feature<scene_graph::Camera>();
    return cam ? *cam : *_default_camera;
}

const scene_graph::Camera &MeshScene::camera() const {
    auto *cam = _active_camera_object->find_feature<scene_graph::Camera>();
    return cam ? *cam : *_default_camera;
}

scene_graph::Object &MeshScene::camera_object() {
    return *_active_camera_object;
}

const scene_graph::Object &MeshScene::camera_object() const {
    return *_active_camera_object;
}

void MeshScene::set_active_camera(scene_graph::Object *cam_obj) {
    if (!cam_obj) {
        _active_camera_object = _default_camera_object;
        return;
    }
    auto *cam = cam_obj->find_feature<scene_graph::Camera>();
    if (!cam) {
        logger()->warn("set_active_camera: Object '{}' has no Camera feature",
                       cam_obj->name);
        return;
    }
    _active_camera_object = cam_obj;
    // Fill the window like the viewport.
    cam->update_aspect(_default_camera->aspect());
}

// ── Camera helpers ───────────────────────────────────────────────────

void MeshScene::look_at(const scene_graph::Vec3f &eye,
                        const scene_graph::Vec3f &center,
                        const scene_graph::Vec3f &up) {
    // The Camera derives view_matrix as inverse(world_transform).
    // lookAt() returns a view matrix, so we set the camera Object's
    // local transform to the *inverse* of the lookAt result, which
    // is the camera's world-space pose.
    //
    // However, since the camera is a direct child of root (which has
    // identity transform), local_transform == world_transform.  So:
    //   view = lookAt(eye, center, up)
    //   camera.local_transform = inverse(view)
    //
    // But Camera::view_matrix() already returns inverse(world_transform),
    // so setting local_transform = inverse(lookAt(...)) gives us
    // view_matrix() == lookAt(...).  That's correct.
    auto view = ::zipper::transform::look_at(eye, center, up);
    auto inv_view = view.inverse();
    _default_camera_object->set_from_transform(
      scene_graph::AffineTransformf{ inv_view.to_matrix() });
}

void MeshScene::set_perspective(float fov_y, float aspect, float near, float far) {
    _default_camera->set_perspective(fov_y, aspect, near, far);
}

void MeshScene::update_aspect(float aspect) {
    _default_camera->update_aspect(aspect);
    // A scene camera being looked through fills the window too.
    if (auto *camera = _active_camera_object->find_feature<scene_graph::Camera>()) {
        camera->update_aspect(aspect);
    }
}

// ── Scene lighting ──────────────────────────────────────────────────

auto MeshScene::active_camera() const -> const scene_graph::Camera & {
    const auto *camera = _active_camera_object->find_feature<scene_graph::Camera>();
    return camera ? *camera : *_default_camera;
}

scene_graph::Camera &MeshScene::make_camera(scene_graph::Object &obj) {
    if (auto *camera = obj.find_feature<scene_graph::Camera>()) return *camera;
    auto &camera = obj.emplace_feature<scene_graph::Camera>();
    const auto &lens = *_default_camera;
    camera.set_fov_axis(lens.fov_axis());
    camera.set_perspective(lens.fov_y(), lens.aspect(), lens.near_plane(), lens.far_plane());
    camera.exposure = lens.exposure;
    return camera;
}

scene_graph::Object &MeshScene::add_camera_from_view(scene_graph::Object *parent) {
    auto &obj = (parent ? *parent : _scene_root).add_child("Camera");
    obj.set_world_transform(_viewport.world_transform());
    make_camera(obj);
    return obj;
}

scene_graph::Object &MeshScene::add_light(scene_graph::Light::Shape shape,
                                          scene_graph::Object *parent) {
    if (!parent) parent = &light_collection();
    auto &obj = parent->add_child(std::format("{} Light", scene_graph::Light::name(shape)));
    scene_graph::place_light(obj, shape, _active_camera_object->world_transform());
    return obj;
}

}// namespace balsa::visualization::vulkan
