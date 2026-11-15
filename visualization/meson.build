
vulkan_dep = dependency('vulkan', required: false)
#===========================================
# Visualization
#===========================================

shaderc_dep = dependency('shaderc')
vma_dep = dependency('VulkanMemoryAllocator', version: '>=3.3.0')

if get_option('imgui') and not get_option('glfw')
  error('The ImGui frontend currently requires GLFW; enable -Dglfw=true or disable -Dimgui')
endif

# glTF compression extensions (only with glTF support, -Djson=true).
# meshoptimizer falls back to its wrap; Draco, a heavier build, only does so
# when explicitly enabled.
draco_dep = dependency('', required: false)
# Draco with its encoder, for tests that compress meshes.
draco_encoder_dep = dependency('', required: false)
meshopt_dep = dependency('', required: false)
if get_option('json')
  if not get_option('draco').disabled()
    # The subprojects/draco wrapper builds the draco-src wrap.
    draco_dep = dependency('draco', method: 'cmake', required: false, include_type: 'system')
    draco_encoder_dep = draco_dep
    if not draco_dep.found() and get_option('draco').enabled()
      draco_proj = subproject('draco')
      draco_dep = draco_proj.get_variable('draco_dep')
      draco_encoder_dep = draco_proj.get_variable('draco_encoder_dep')
    endif
  endif
  if not get_option('meshopt').disabled()
    meshopt_dep = dependency('meshoptimizer', method: 'cmake', required: false)
    if not meshopt_dep.found()
      meshopt_opts = cmake.subproject_options()
      meshopt_opts.add_cmake_defines({'BUILD_SHARED_LIBS': false,
                                      'CMAKE_POSITION_INDEPENDENT_CODE': true})
      meshopt_opts.set_install(false)
      meshopt_dep = cmake.subproject('meshoptimizer', options: meshopt_opts).dependency('meshoptimizer')
    endif
  endif
endif

# Shader source files are part of the dependency contract, so a binary system
# package cannot satisfy it. Always use the pinned source subproject.
colormap_proj = subproject('colormap_shaders')
colormap_shaders_dep = colormap_proj.get_variable('colormap_shaders_dep')
colormap_shader_dir = meson.current_source_dir() / '..' / 'subprojects' / 'colormap_shaders' / 'shaders' / 'glsl'

embed_probe = '''
constexpr unsigned char local_shader[] = {
#embed "flat.vert"
};
constexpr unsigned char colormap_shader[] = {
#embed "MATLAB_jet.frag"
};
static_assert(sizeof(local_shader) > 0);
static_assert(sizeof(colormap_shader) > 0);
'''

embed_args = [
  '--embed-dir=' + meson.current_source_dir() / 'resources' / 'glsl',
  '--embed-dir=' + colormap_shader_dir,
]

if not cc.compiles(embed_probe, args: embed_args, name: 'C++26 #embed shader resources')
  error('visualization requires C++26 #embed support; disable it with -Dvisualization=false')
endif

# ── ImGui ─────────────────────────────────────────────────────────────────
# The WrapDB subproject compiles backend implementations (vulkan, glfw, …)
# directly into the imgui library.  A system install ships them as
# separate source files that we must compile ourselves.
#
# Everything imgui-related is resolved here; the rest of the file just uses
# imgui_dep, imgui_backend_sources, and imgui_backend_inc.
imgui_backend_sources = []
imgui_backend_inc = []
if get_option('imgui')
  imgui_dep = dependency(
    'imgui',
    default_options: [
      'dx9=disabled',
      'dx10=disabled',
      'dx11=disabled',
      'dx12=disabled',
      'metal=disabled',
      'opengl=disabled',
      'sdl2_renderer=disabled',
      'sdl3_renderer=disabled',
      'sdl3_gpu=disabled',
      'vulkan=enabled',
      'webgpu=disabled',
      'glfw=enabled',
      'sdl2=disabled',
      'sdl3=disabled',
      'osx=disabled',
      'win=disabled',
      'allegro5=disabled',
    ],
  )
  if imgui_dep.type_name() != 'internal'
    imgui_prefix = imgui_dep.get_variable(pkgconfig: 'prefix')
    imgui_bd = imgui_prefix / 'res' / 'bindings'
    imgui_backend_inc = [include_directories(imgui_bd, is_system: true)]
    imgui_backend_sources += imgui_bd / 'imgui_impl_vulkan.cpp'
    if get_option('glfw')
      imgui_backend_sources += imgui_bd / 'imgui_impl_glfw.cpp'
    endif
  endif
endif

# Public deps: propagated to consumers via declare_dependency().
visualization_public_deps = [vulkan_dep, shaderc_dep, dl_lib, colormap_shaders_dep]
# Private deps: used only for building the library (not propagated).
visualization_private_deps = [vma_dep]

visualization_sources = [
  'src/vulkan/film.cpp',
  'src/vulkan/logging.cpp',
  'src/vulkan/scene_base.cpp',
  'src/vulkan/pipeline.cpp',
  'src/vulkan/vulkan_buffer.cpp',
  'src/vulkan/BufferAllocator.cpp',
  'src/vulkan/BufferUploadBatch.cpp',
  'src/vulkan/mesh_buffers.cpp',
  'src/vulkan/vertex_format.cpp',
  'src/vulkan/mesh_pipeline.cpp',
  'src/vulkan/mesh_scene.cpp',
  'src/vulkan/DescriptorAllocator.cpp',
  'src/controls/Panel.cpp',
  'src/controls/builtin_panels.cpp',
  'src/vulkan/vulkan_mesh_drawable.cpp',
  'src/shaders/abstract_shader.cpp',
  'src/shaders/shader_library.cpp',
  'src/shaders/embedded_sources.cpp',
  'src/shaders/program_shader.cpp',
  'src/shaders/ShaderProgram.cpp',
  'src/shaders/embedded_colormaps.cpp',
  'src/vulkan/native_film.cpp',
  'src/vulkan/window.cpp',
  'src/vulkan/orbit_camera_controller.cpp',
  'src/touch_gesture_tracker.cpp',
  'src/scene_graph/Object.cpp',
  'src/scene_graph/Camera.cpp',
  'src/scene_graph/camera_frustum.cpp',
  'src/scene_graph/MeshRenderer.cpp',
  'src/ObjectKind.cpp',
  'src/scene_graph/DebugView.cpp',
  'src/scene_graph/MeshGeometry.cpp',
  'src/scene_graph/BasicShading.cpp',
  'src/scene_graph/DrawableGroup.cpp',
  'src/scene_graph/ImageData.cpp',
  'src/scene_graph/SceneLoader.cpp',
  'src/scene_graph/AttributeSemantic.cpp',
  'src/scene_graph/GeometryView.cpp',
  'src/scene_graph/MeshRole.cpp',
  'src/scene_graph/lighting.cpp',
  'src/scene_graph/MeshInstance.cpp',
  'src/vulkan/VulkanTexture.cpp',
  'src/vulkan/one_shot_command.cpp',
  'src/vulkan/sampled_image.cpp',
  'src/vulkan/texture_cache.cpp',
  'src/vulkan/ImagePipelineManager.cpp',
  'src/vulkan/VulkanImageDrawable.cpp',
  'src/vulkan/ImageScene.cpp',
  'src/image_io.cpp',
  'src/mesh_conversion.cpp',
  'src/normalize_mesh.cpp',
]

# ── glTF ──────────────────────────────────────────────────────────────────
# glTF uses balsa's reflection-based JSON, so it is built whenever -Djson=true
# (core checks for reflection and propagates -freflection).
# BALSA_VISUALIZATION_GLTF marks support.
visualization_public_args = []
# Only for building the library itself.
visualization_private_args = qt_private_args
if draco_dep.found()
  visualization_private_deps += draco_dep
  visualization_public_args += ['-DBALSA_VISUALIZATION_DRACO']
  visualization_sources += 'src/scene_graph/gltf/detail/draco.cpp'
endif
if meshopt_dep.found()
  visualization_private_deps += meshopt_dep
  visualization_public_args += ['-DBALSA_VISUALIZATION_MESHOPT']
  visualization_sources += 'src/scene_graph/gltf/detail/meshopt.cpp'
endif
if get_option('json')
  visualization_public_args += ['-DBALSA_VISUALIZATION_GLTF']
  visualization_sources += [
    'src/scene_graph/gltf/Accessor.cpp',
    'src/scene_graph/gltf/Animation.cpp',
    'src/scene_graph/gltf/Asset.cpp',
    'src/scene_graph/gltf/Buffer.cpp',
    'src/scene_graph/gltf/BufferView.cpp',
    'src/scene_graph/gltf/Camera.cpp',
    'src/scene_graph/gltf/Document.cpp',
    'src/scene_graph/gltf/detail/Glb.cpp',
    'src/scene_graph/gltf/detail/accessors.cpp',
    'src/scene_graph/gltf/detail/meshes.cpp',
    'src/scene_graph/gltf/detail/nodes.cpp',
    'src/scene_graph/gltf/scene_conversion.cpp',
    'src/scene_graph/gltf/mesh_conversion.cpp',
    'src/scene_graph/gltf/material_conversion.cpp',
    'src/scene_graph/gltf/AccessorView.cpp',
    'src/scene_graph/gltf/glTF.cpp',
    'src/scene_graph/gltf/Image.cpp',
    'src/scene_graph/gltf/Material.cpp',
    'src/scene_graph/gltf/Mesh.cpp',
    'src/scene_graph/gltf/Node.cpp',
    'src/scene_graph/gltf/Sampler.cpp',
    'src/scene_graph/gltf/Scene.cpp',
    'src/scene_graph/gltf/Skin.cpp',
    'src/scene_graph/gltf/Texture.cpp',
  ]
endif

if get_option('qt')
  visualization_public_deps += qt_dep
  visualization_qt_sources = [
    'src/qt/vulkan/film.cpp',
    'src/qt/vulkan/window.cpp',
    'src/qt/ControlsWidget.cpp',
    'src/qt/vertical_tab_widget.cpp',
    'src/qt/SceneGraphModel.cpp',
    'src/qt/SceneGraphWidget.cpp',
    ]

  visualization_moc_headers = [
    'include/balsa/visualization/qt/ControlsWidget.hpp',
    'include/balsa/visualization/qt/vertical_tab_widget.hpp',
    'include/balsa/visualization/qt/SceneGraphModel.hpp',
    'include/balsa/visualization/qt/SceneGraphWidget.hpp',
    ]

  visualization_qt_mocced = qt.compile_moc(
    headers: visualization_moc_headers,
    include_directories: include_dir,
    dependencies: qt_dep
    )

  visualization_sources += visualization_qt_sources
  visualization_sources += visualization_qt_mocced
endif
if get_option('glfw')
  glfw_dep = dependency('glfw3')
  visualization_public_deps += glfw_dep
  visualization_sources += [
    'src/glfw/vulkan/film.cpp',
    'src/glfw/vulkan/window.cpp',
  ]
endif

if get_option('imgui')
  visualization_public_deps += imgui_dep
  visualization_sources += 'src/vulkan/imgui_integration.cpp'
  visualization_sources += 'src/vulkan/imgui/mesh_controls_panel.cpp'
  visualization_sources += 'src/vulkan/imgui/controls.cpp'
  visualization_sources += 'src/vulkan/imgui/image_controls_panel.cpp'
  visualization_sources += imgui_backend_sources
  # Finds the installed glyph font (scene tree icons).
  fontconfig_dep = dependency('fontconfig', required: false)
  if fontconfig_dep.found()
    visualization_private_deps += fontconfig_dep
    visualization_private_args += '-DBALSA_VISUALIZATION_FONTCONFIG'
  endif
endif

visualization_public_deps += core_dep
visualization_public_deps += geometry_dep
visualization_public_deps += image_dep
include_dir = [include_directories('include')]

visualization_lib = library('balsaVisualization', visualization_sources,
  dependencies: visualization_public_deps + visualization_private_deps,
  include_directories: include_dir + imgui_backend_inc,
  cpp_args: embed_args + visualization_public_args + visualization_private_args)

# For consumers: propagate public deps (including imgui shared library).
visualization_dep = declare_dependency(link_with: visualization_lib, dependencies: visualization_public_deps, include_directories: include_dir, compile_args: visualization_public_args)
meson.override_dependency('balsaVisualization', visualization_dep)

if get_option('testing')
  subdir('tests')
endif
if get_option('examples') and get_option('glfw') and get_option('imgui')
  subdir('examples')
endif
subdir('tools')
