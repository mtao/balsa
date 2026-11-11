#include "balsa/visualization/vulkan/imgui_integration.hpp"
#include "balsa/visualization/ObjectKind.hpp"
#include "balsa/visualization/vulkan/film.hpp"
#include "balsa/visualization/vulkan/logging.hpp"

#include <optional>
#include <string>
#include <string_view>

#if defined(BALSA_VISUALIZATION_FONTCONFIG)
#include <fontconfig/fontconfig.h>
#endif

#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_impl_glfw.h>

#include <spdlog/spdlog.h>
#include <stdexcept>
#include <cassert>

namespace balsa::visualization::vulkan {

// ---------------------------------------------------------------------------
// Move semantics
// ---------------------------------------------------------------------------

ImGuiIntegration::ImGuiIntegration(ImGuiIntegration &&other) noexcept
  : _context(other._context),
    _descriptor_pool(other._descriptor_pool),
    _device(other._device),
    _has_glfw_backend(other._has_glfw_backend) {
    other._context = nullptr;
    other._descriptor_pool = VK_NULL_HANDLE;
    other._device = VK_NULL_HANDLE;
    other._has_glfw_backend = false;
}

ImGuiIntegration &ImGuiIntegration::operator=(ImGuiIntegration &&other) noexcept {
    if (this != &other) {
        shutdown();
        _context = other._context;
        _descriptor_pool = other._descriptor_pool;
        _device = other._device;
        _has_glfw_backend = other._has_glfw_backend;
        other._context = nullptr;
        other._descriptor_pool = VK_NULL_HANDLE;
        other._device = VK_NULL_HANDLE;
        other._has_glfw_backend = false;
    }
    return *this;
}

// ---------------------------------------------------------------------------
// Destructor
// ---------------------------------------------------------------------------

ImGuiIntegration::~ImGuiIntegration() {
    if (is_initialized()) {
        // Best-effort cleanup. In normal use, the caller should have called
        // shutdown() explicitly before the Film's device is destroyed.
        shutdown();
    }
}

// ---------------------------------------------------------------------------
// init
// ---------------------------------------------------------------------------

namespace {
    // The installed file of the font family (exactly), if any.
    auto find_font_file([[maybe_unused]] std::string_view family) -> std::optional<std::string> {
#if defined(BALSA_VISUALIZATION_FONTCONFIG)
        const std::string name(family);
        FcPattern *pattern = FcNameParse(reinterpret_cast<const FcChar8 *>(name.c_str()));
        if (!pattern) return std::nullopt;
        FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
        FcDefaultSubstitute(pattern);
        FcResult result{};
        FcPattern *match = FcFontMatch(nullptr, pattern, &result);
        FcPatternDestroy(pattern);
        if (!match) return std::nullopt;
        // fontconfig always matches something: keep only the family asked for.
        std::optional<std::string> path;
        FcChar8 *matched_family = nullptr;
        FcChar8 *file = nullptr;
        if (FcPatternGetString(match, FC_FAMILY, 0, &matched_family) == FcResultMatch
            && name == reinterpret_cast<const char *>(matched_family)
            && FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch) {
            path = reinterpret_cast<const char *>(file);
        }
        FcPatternDestroy(match);
        return path;
#else
        return std::nullopt;
#endif
    }

    // Merges the scene tree's glyph font into the default font, if installed.
    auto add_glyph_font(ImGuiIO &io) -> void {
        const auto path = find_font_file(glyph_font_family);
        if (!path) {
            logger()->debug("ImGuiIntegration: '{}' not found; scene tree icons fall back to text",
                            glyph_font_family);
            return;
        }
        io.Fonts->AddFontDefault();
        ImFontConfig config;
        config.MergeMode = true;
        config.GlyphMinAdvanceX = 13.0f; // monospaced icons, the default font's size
        io.Fonts->AddFontFromFileTTF(path->c_str(), 13.0f, &config);
    }
} // namespace

void ImGuiIntegration::init(Film &film, GLFWwindow *glfw_window) {
    if (is_initialized()) {
        logger()->warn(
            "ImGuiIntegration::init() called but already initialized — "
            "ignoring");
        return;
    }

    // --- Create ImGui context ---
    _context = ImGui::CreateContext();
    ImGui::SetCurrentContext(_context);

    ImGuiIO &io = ImGui::GetIO();
    // Enable keyboard nav (optional, but nice default)
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    add_glyph_font(io);

    // --- Create descriptor pool for ImGui ---
    // ImGui needs a pool for its font texture descriptor (and any user textures).
    // A single COMBINED_IMAGE_SAMPLER of size 1000 is generous and conventional.
    VkDescriptorPoolSize pool_size = {};
    pool_size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_size.descriptorCount = 1000;

    VkDescriptorPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = 1000;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes = &pool_size;

    _device = static_cast<VkDevice>(film.device());
    VkResult result = vkCreateDescriptorPool(_device, &pool_info, nullptr, &_descriptor_pool);
    if (result != VK_SUCCESS) {
        ImGui::DestroyContext(_context);
        _context = nullptr;
        throw std::runtime_error("ImGuiIntegration: failed to create descriptor pool");
    }

    // --- Populate ImGui Vulkan init info ---
    ImGui_ImplVulkan_InitInfo init_info = {};
    init_info.Instance = static_cast<VkInstance>(film.instance());
    init_info.PhysicalDevice = static_cast<VkPhysicalDevice>(film.physical_device());
    init_info.Device = _device;
    init_info.QueueFamily = film.graphics_queue_family_index();
    init_info.Queue = static_cast<VkQueue>(film.graphics_queue());
    init_info.PipelineCache = VK_NULL_HANDLE;
    init_info.DescriptorPool = _descriptor_pool;
    init_info.MinImageCount = film.swapchain_image_count();
    init_info.ImageCount = film.swapchain_image_count();
    init_info.Allocator = nullptr;
    init_info.CheckVkResultFn = [](VkResult err) {
        if (err != VK_SUCCESS) {
            logger()->error("ImGui Vulkan error: {}", static_cast<int>(err));
        }
    };

#if IMGUI_VERSION_NUM >= 19200
    // ImGui 1.92+: RenderPass, Subpass, MSAASamples moved into PipelineInfoMain
    init_info.ApiVersion = VK_API_VERSION_1_0;
    init_info.PipelineInfoMain.RenderPass = static_cast<VkRenderPass>(film.default_render_pass());
    init_info.PipelineInfoMain.Subpass = 0;
    init_info.PipelineInfoMain.MSAASamples = static_cast<VkSampleCountFlagBits>(film.sample_count());
#else
    // ImGui < 1.92: these fields live directly on the init struct
    init_info.Subpass = 0;
    init_info.MSAASamples = static_cast<VkSampleCountFlagBits>(film.sample_count());
#endif

    // --- Init Vulkan rendering backend ---
#if IMGUI_VERSION_NUM >= 19200
    if (!ImGui_ImplVulkan_Init(&init_info)) {
#else
    if (!ImGui_ImplVulkan_Init(&init_info, static_cast<VkRenderPass>(film.default_render_pass()))) {
#endif
        vkDestroyDescriptorPool(_device, _descriptor_pool, nullptr);
        _descriptor_pool = VK_NULL_HANDLE;
        ImGui::DestroyContext(_context);
        _context = nullptr;
        throw std::runtime_error("ImGuiIntegration: ImGui_ImplVulkan_Init failed");
    }

    // --- Init GLFW platform backend (optional) ---
    if (glfw_window) {
        // install_callbacks = true: ImGui chains onto existing GLFW callbacks
        ImGui_ImplGlfw_InitForVulkan(glfw_window, true);
        _has_glfw_backend = true;
    }

#if IMGUI_VERSION_NUM >= 19200
    // ImGui 1.92+: font texture upload is handled automatically by the backend
    // via ImGuiBackendFlags_RendererHasTextures — no manual upload_fonts() needed.
#else
    // ImGui < 1.92: manually upload font textures via a one-shot command buffer.
    {
        VkCommandPool cmd_pool = static_cast<VkCommandPool>(film.graphics_command_pool());
        VkCommandBufferAllocateInfo alloc_info = {};
        alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc_info.commandPool = cmd_pool;
        alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc_info.commandBufferCount = 1;

        VkCommandBuffer cmd;
        vkAllocateCommandBuffers(_device, &alloc_info, &cmd);

        VkCommandBufferBeginInfo begin_info = {};
        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin_info);

        ImGui_ImplVulkan_CreateFontsTexture(cmd);

        vkEndCommandBuffer(cmd);

        VkSubmitInfo submit_info = {};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &cmd;

        VkQueue queue = static_cast<VkQueue>(film.graphics_queue());
        vkQueueSubmit(queue, 1, &submit_info, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);

        vkFreeCommandBuffers(_device, cmd_pool, 1, &cmd);
        ImGui_ImplVulkan_DestroyFontUploadObjects();
    }
#endif

    logger()->debug("ImGuiIntegration initialized (GLFW backend: {})",
                    _has_glfw_backend);
}

// ---------------------------------------------------------------------------
// new_frame
// ---------------------------------------------------------------------------

void ImGuiIntegration::new_frame() {
    assert(is_initialized() && "ImGuiIntegration::new_frame() called before init()");
    ImGui::SetCurrentContext(_context);
    ImGui_ImplVulkan_NewFrame();
    if (_has_glfw_backend) {
        ImGui_ImplGlfw_NewFrame();
    }
    ImGui::NewFrame();
}

// ---------------------------------------------------------------------------
// render
// ---------------------------------------------------------------------------

void ImGuiIntegration::render(Film &film) {
    assert(is_initialized() && "ImGuiIntegration::render() called before init()");
    ImGui::SetCurrentContext(_context);
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(
      ImGui::GetDrawData(),
      static_cast<VkCommandBuffer>(film.current_command_buffer()));
}

// ---------------------------------------------------------------------------
// shutdown
// ---------------------------------------------------------------------------

void ImGuiIntegration::shutdown() {
    if (!is_initialized()) {
        return;
    }

    ImGui::SetCurrentContext(_context);

    // Wait for the device to finish all pending work before tearing down
    if (_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(_device);
    }

    ImGui_ImplVulkan_Shutdown();

    if (_has_glfw_backend) {
        ImGui_ImplGlfw_Shutdown();
        _has_glfw_backend = false;
    }

    if (_descriptor_pool != VK_NULL_HANDLE && _device != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(_device, _descriptor_pool, nullptr);
        _descriptor_pool = VK_NULL_HANDLE;
    }

    ImGui::DestroyContext(_context);
    _context = nullptr;
    _device = VK_NULL_HANDLE;

    logger()->debug("ImGuiIntegration shut down");
}

}// namespace balsa::visualization::vulkan
