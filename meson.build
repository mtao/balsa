project('balsa', 'cpp',
  version : '0.1',
  meson_version : '>=1.3.0',
  default_options : ['warning_level=3', 'cpp_std=c++26,vc++latest',
                     'fmt:default_library=static'])

cc = meson.get_compiler('cpp')
dl_lib = cc.find_library('dl', required: false)

# ── Core dependencies (system or WrapDB subproject fallback) ──────────────
# Force spdlog to static when building as subproject: spdlog's wrapdb meson.build
# leaks -DFMT_EXPORT into interface compile_args when built as shared with std::format,
# which breaks fmt's own headers for any target that also depends on fmt directly.
spdlog_dep = dependency('spdlog', version: '>=1.9.2', default_options: ['tests=disabled', 'default_library=static'])
zipper_dep = dependency('zipper', default_options: ['testing=false'])

core_required_deps = [spdlog_dep, zipper_dep]

# Eigen is optional: balsa/eigen/* headers (e.g. zipper_compat.hpp) are
# shipped for consumers that bring their own Eigen; their tests only build
# when Eigen is found.
eigen_dep = dependency('eigen3', version: '>=3.4.0', required: false)

# ── Optional dependencies (system packages) ────────────────────────────────
if get_option('protobuf')
  protobuf_dep = dependency('protobuf')
  core_required_deps += [protobuf_dep]
endif

if get_option('perfetto')
  perfetto_dep = dependency('perfetto')
  core_required_deps += [perfetto_dep]
endif

cmake = import('cmake')

if get_option('embree')
  embree_dep = dependency('embree3')
endif

if get_option('openvdb')
  # OpenVDB lacks a .pc file and its FindOpenVDB.cmake is hard for Meson to
  # consume (transitive Boost/TBB find-modules).  Since it's a shared library
  # with its transitive deps already linked in, a simple find_library suffices.
  _openvdb_lib = cc.find_library('openvdb')
  # TBB headers are required at compile time (OpenVDB headers pull them in).
  _tbb_dep = dependency('tbb')
  openvdb_dep = declare_dependency(
    dependencies: [_openvdb_lib, _tbb_dep],
  )
endif

# Resolve the installed viewer's libraries relative to the executable, and
# resolve each library's dependencies relative to the library itself.
install_libraries = get_option('install_libraries')
static_libraries = get_option('default_library') == 'static'
balsa_library_rpath = ''
viewer_install_rpath = ''
if install_libraries and not static_libraries and host_machine.system() != 'windows'
  balsa_library_rpath = host_machine.system() == 'darwin' ? '@loader_path' : '$ORIGIN'
  fs = import('fs')
  prefix = get_option('prefix')
  viewer_install_rpath = balsa_library_rpath / fs.relative_to(
    prefix / get_option('libdir'), prefix / get_option('bindir'))
endif

# For balsa's own Qt code only (never in a dependency's compile_args):
# Qt's bare emit / signals / slots macros clash with TBB's emit(), so balsa
# writes Q_EMIT / Q_SIGNALS / Q_SLOTS.  Libraries using balsa keep Qt's
# keywords.
qt_private_args = []
if get_option('qt')
  qt_private_args += '-DQT_NO_KEYWORDS'
  qt = import('qt6')
  qt_required_modules = ['Core']
  if get_option('visualization')
    qt_required_modules += ['Gui', 'Widgets', 'OpenGLWidgets']
  endif
  qt_dep = dependency('qt6', modules: qt_required_modules, include_type: 'system')
endif

subdir('core')

subdir('image')

subdir('geometry')

if get_option('visualization')
  subdir('visualization')
endif
