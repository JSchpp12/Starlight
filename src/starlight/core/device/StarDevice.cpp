#include "device/StarDevice.hpp"

#include "starlight/core/Exceptions.hpp"
#include "starlight/core/logging/LoggingFactory.hpp"
#include "starlight/util/log/PhysicalDeviceLogging.hpp"

#include <star_common/helper/CastHelpers.hpp>

#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace star::core::device
{

template <typename NameRange> static void AppendNameList(std::ostringstream &oss, const NameRange &names)
{
    if (names.empty())
    {
        oss << "  none\n";
        return;
    }

    for (const auto &name : names)
    {
        oss << "  " << name << '\n';
    }
}

inline static void LogPhysicalDeviceInfo(const vk::PhysicalDevice &physicalDevice)
{
    std::string log = "Selected physical device info: \n";
    log += star::log::makePhysicalDeviceLog(physicalDevice);
    star::core::logging::log(core::logging::LogLevel::info, log);
}

static std::vector<PhysicalDeviceFeatureRequest> GetEngineRequiredPhysicalDeviceFeatureRequests(
    bool requiresShaderFloat64)
{
    std::vector<PhysicalDeviceFeatureRequest> requests{
        {&vk::PhysicalDeviceFeatures::geometryShader, "geometryShader"},
        {&vk::PhysicalDeviceFeatures::samplerAnisotropy, "samplerAnisotropy"},
        {&vk::PhysicalDeviceFeatures::fillModeNonSolid, "fillModeNonSolid"},
        {&vk::PhysicalDeviceFeatures::logicOp, "logicOp"},
    };

    if (requiresShaderFloat64)
    {
        requests.push_back({&vk::PhysicalDeviceFeatures::shaderFloat64, "shaderFloat64"});
    }

    return requests;
}

static std::vector<std::string_view> GetMissingRequiredPhysicalDeviceFeatures(
    const std::vector<PhysicalDeviceFeatureRequest> &requiredFeatureRequests,
    const vk::PhysicalDeviceFeatures &supportedFeatures)
{
    std::vector<std::string_view> missingFeatures;

    for (const auto &request : requiredFeatureRequests)
    {
        if (supportedFeatures.*request.feature == VK_FALSE)
        {
            missingFeatures.push_back(request.name);
        }
    }

    return missingFeatures;
}

static vk::PhysicalDeviceFeatures CreateEnabledPhysicalDeviceFeatures(
    const std::vector<PhysicalDeviceFeatureRequest> &requiredFeatureRequests)
{
    vk::PhysicalDeviceFeatures features{};

    for (const auto &request : requiredFeatureRequests)
    {
        features.*request.feature = VK_TRUE;
    }

    return features;
}

static std::vector<const char *> GetUniqueRequiredDeviceExtensions(std::vector<const char *> extensions)
{
    std::set<std::string_view> uniqueExtensionNames;
    std::vector<const char *> uniqueExtensions;
    uniqueExtensions.reserve(extensions.size());

    for (const char *extension : extensions)
    {
        if (extension == nullptr)
        {
            STAR_THROW("Required device extension name cannot be null");
        }

        if (uniqueExtensionNames.insert(std::string_view{extension}).second)
        {
            uniqueExtensions.push_back(extension);
        }
    }

    return uniqueExtensions;
}

static vk::Device CreateLogicalDevice(vk::PhysicalDevice physicalDevice, core::RenderingInstance &instance,
                                      const vk::PhysicalDeviceFeatures &enabledDeviceFeatures,
                                      const std::vector<const char *> &requiredDeviceExtensions,
                                      const std::set<Rendering_Device_Features> &deviceFeatures,
                                      std::optional<vk::SurfaceKHR> renderingSurface)
{
    vk::Device device{VK_NULL_HANDLE};

    vk::PhysicalDeviceDynamicRenderingFeatures dynamicRenderingFeatures =
        vk::PhysicalDeviceDynamicRenderingFeatures().setDynamicRendering(true);

    vk::PhysicalDeviceTimelineSemaphoreFeatures timelineSemaphoreFeature =
        vk::PhysicalDeviceTimelineSemaphoreFeatures().setTimelineSemaphore(true).setPNext(&dynamicRenderingFeatures);
    void *next = &dynamicRenderingFeatures;
    if (deviceFeatures.contains(Rendering_Device_Features::timeline_semaphores))
    {
        next = &timelineSemaphoreFeature;
    }
    auto syncFeatures = vk::PhysicalDeviceSynchronization2Features().setSynchronization2(true).setPNext(next);

    {
        auto queueInfo = StarDevice::FindQueueFamilies(
            physicalDevice, renderingSurface.has_value() ? &renderingSurface.value() : nullptr);
        auto families = queueInfo.getQueueFamilies();

        uint32_t numDeviceExtensions = uint32_t();
        star::common::casts::SafeCast<size_t, uint32_t>(requiredDeviceExtensions.size(), numDeviceExtensions);

        std::vector<const char *> validationLayerNames = instance.getValidationLayerNames();
        uint32_t numValidationLayers = uint32_t();
        star::common::casts::SafeCast<size_t, uint32_t>(validationLayerNames.size(), numValidationLayers);

        std::vector<vk::DeviceQueueCreateInfo> queueCreateInfos =
            std::vector<vk::DeviceQueueCreateInfo>(families.size());
        for (size_t i{0}; i < queueCreateInfos.size(); i++)
        {
            queueCreateInfos[i] = vk::DeviceQueueCreateInfo()
                                      .setQueueFamilyIndex(families[i].getQueueFamilyIndex())
                                      .setQueueCount(families[i].getQueueCount())
                                      .setPQueuePriorities(families[i].getQueuePriorities().data());
        }

        uint32_t numQueues = 0;
        star::common::casts::SafeCast(queueCreateInfos.size(), numQueues);

        const vk::DeviceCreateInfo createInfo = vk::DeviceCreateInfo()
                                                    .setQueueCreateInfoCount(numQueues)
                                                    .setPQueueCreateInfos(queueCreateInfos.data())
                                                    .setEnabledExtensionCount(numDeviceExtensions)
                                                    .setPEnabledExtensionNames(requiredDeviceExtensions)
                                                    .setPEnabledFeatures(&enabledDeviceFeatures)
                                                    .setEnabledLayerCount(numValidationLayers)
                                                    .setPEnabledLayerNames(validationLayerNames)
                                                    .setPNext(syncFeatures);

        // call to create the logical device
        // The global Vulkan-Hpp dispatcher is initialized at instance scope so it remains valid for multiple logical
        // devices. Reinitializing it with a single vk::Device would make simultaneous multi-device use unsafe.
        device = physicalDevice.createDevice(createInfo);
    }

    return device;
}

static bool DoesDeviceSupportPresentation(vk::PhysicalDevice physicalDevice, const vk::SurfaceKHR &surface)
{
    uint32_t queueFamilyCount;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());

    for (uint32_t i = 0; i < queueFamilyCount; ++i)
    {
        if (physicalDevice.getSurfaceSupportKHR(i, surface))
            return true;
    }
    return false;
}

static std::vector<std::string> GetMissingRequiredDeviceExtensions(
    const vk::PhysicalDevice &device, const std::vector<const char *> &requiredDeviceExtensions)
{
    uint32_t extensionCount;
    {
        auto result = device.enumerateDeviceExtensionProperties(nullptr, &extensionCount, nullptr);
        if (result != vk::Result::eSuccess)
        {
            STAR_THROW("Failed to get number of device extension properties");
        }
    }

    std::vector<vk::ExtensionProperties> availableExtensions(extensionCount);
    {
        auto result = device.enumerateDeviceExtensionProperties(nullptr, &extensionCount, availableExtensions.data());
        if (result != vk::Result::eSuccess)
        {
            STAR_THROW("Failed to get all available device extensions");
        }
    }

    std::set<std::string> availableNames;
    for (const auto &extension : availableExtensions)
    {
        availableNames.insert(extension.extensionName);
    }

    std::vector<std::string> missingNames;
    missingNames.reserve(requiredDeviceExtensions.size());
    for (const char *requiredExtension : requiredDeviceExtensions)
    {
        if (requiredExtension == nullptr)
        {
            STAR_THROW("Required device extension name cannot be null");
        }

        if (availableNames.find(requiredExtension) == availableNames.end())
        {
            missingNames.emplace_back(requiredExtension);
        }
    }

    return missingNames;
}

static void LogPhysicalDeviceSelectionResult(const vk::PhysicalDevice &device,
                                             const std::vector<const char *> &requiredDeviceExtensions,
                                             const std::vector<PhysicalDeviceFeatureRequest> &requiredFeatureRequests,
                                             const std::vector<std::string> &missingDeviceExtensions,
                                             const std::vector<std::string_view> &missingDeviceFeatures,
                                             bool hasPresentationSurface, bool presentationSupported,
                                             bool swapChainAdequate, size_t graphicsFamilies, size_t computeFamilies,
                                             size_t transferFamilies, bool suitable)
{
    const auto properties = device.getProperties();

    std::ostringstream oss;
    oss << "Considered physical device \"" << properties.deviceName
        << "\": " << star::log::deviceTypeToStr(properties.deviceType) << ", Vulkan "
        << star::log::formatApiVersion(properties.apiVersion) << '\n';

    oss << "Required device extensions (" << requiredDeviceExtensions.size() << "):\n";
    AppendNameList(oss, requiredDeviceExtensions);

    oss << "Missing required device extensions (" << missingDeviceExtensions.size() << "):\n";
    AppendNameList(oss, missingDeviceExtensions);

    oss << "Required physical device features (" << requiredFeatureRequests.size() << "):\n";
    if (requiredFeatureRequests.empty())
    {
        oss << "  none\n";
    }
    else
    {
        for (const auto &request : requiredFeatureRequests)
        {
            oss << "  " << request.name << '\n';
        }
    }

    oss << "Missing required physical device features (" << missingDeviceFeatures.size() << "):\n";
    AppendNameList(oss, missingDeviceFeatures);

    oss << "Queue families: graphics=" << graphicsFamilies << ", compute=" << computeFamilies
        << ", transfer=" << transferFamilies << '\n'
        << "Presentation support: "
        << (hasPresentationSurface ? (presentationSupported ? "yes" : "no") : "not required") << '\n'
        << "Swapchain adequate: " << (hasPresentationSurface ? (swapChainAdequate ? "yes" : "no") : "not required")
        << '\n'
        << "Result: " << (suitable ? "accepted" : "rejected") << '\n';

    star::core::logging::log(suitable ? core::logging::LogLevel::info : core::logging::LogLevel::warning, oss.str());
}

static bool IsDeviceSuitable(const std::vector<const char *> &requiredDeviceExtensions,
                             const std::vector<PhysicalDeviceFeatureRequest> &requiredFeatureRequests,
                             const vk::PhysicalDevice &device, const vk::SurfaceKHR *optionalRenderingSurface)
{
    const bool hasPresentationSurface = optionalRenderingSurface != nullptr;

    QueueFamilyIndices indices = StarDevice::FindQueueFamilies(device, optionalRenderingSurface);
    const std::vector<std::string> missingDeviceExtensions =
        GetMissingRequiredDeviceExtensions(device, requiredDeviceExtensions);
    const bool extensionsSupported = missingDeviceExtensions.empty();

    bool presentationSupported = false;
    bool swapChainAdequate = false;
    if (extensionsSupported && hasPresentationSurface)
    {
        presentationSupported = DoesDeviceSupportPresentation(device, *optionalRenderingSurface);
        if (presentationSupported)
        {
            const auto swapChainSupport = StarDevice::QuerySwapchainSupport(device, *optionalRenderingSurface);
            swapChainAdequate = !swapChainSupport.formats.empty() && !swapChainSupport.presentModes.empty();
        }
    }

    const vk::PhysicalDeviceFeatures supportedFeatures = device.getFeatures();
    const std::vector<std::string_view> missingDeviceFeatures =
        GetMissingRequiredPhysicalDeviceFeatures(requiredFeatureRequests, supportedFeatures);
    const bool supportsRequiredFeatures = missingDeviceFeatures.empty();

    const auto queueFamilies = device.getQueueFamilyProperties();
    size_t graphicsFamilies = 0;
    size_t computeFamilies = 0;
    size_t transferFamilies = 0;
    for (const auto &queueFamily : queueFamilies)
    {
        if (queueFamily.queueFlags & vk::QueueFlagBits::eGraphics)
            ++graphicsFamilies;
        if (queueFamily.queueFlags & vk::QueueFlagBits::eCompute)
            ++computeFamilies;
        if (queueFamily.queueFlags & vk::QueueFlagBits::eTransfer)
            ++transferFamilies;
    }

    const bool properQueueFamilySupport = indices.isSuitable(hasPresentationSurface);
    const bool suitable = properQueueFamilySupport && extensionsSupported && supportsRequiredFeatures &&
                          (!hasPresentationSurface || (presentationSupported && swapChainAdequate));

    LogPhysicalDeviceSelectionResult(device, requiredDeviceExtensions, requiredFeatureRequests, missingDeviceExtensions,
                                     missingDeviceFeatures, hasPresentationSurface, presentationSupported,
                                     swapChainAdequate, graphicsFamilies, computeFamilies, transferFamilies, suitable);

    return suitable;
}

vk::PhysicalDevice StarDevice::Builder::pickPhysicalDevice(
    const std::vector<const char *> &requiredDeviceExtensions,
    const std::vector<PhysicalDeviceFeatureRequest> &requiredFeatureRequests) const
{
    const bool needsPresentationSupport = m_surface ? true : false;
    std::vector<vk::PhysicalDevice> devices = m_instance.getVulkanInstance().enumeratePhysicalDevices();
    std::vector<vk::PhysicalDevice> suitableDevices;
    suitableDevices.reserve(devices.size());
    vk::PhysicalDevice picked{VK_NULL_HANDLE};

    // check devices and see if they are suitable for use
    if (m_overrideDevice.has_value() && m_overrideDevice.value().deviceID != -1)
    {
        const int overrideDeviceID = m_overrideDevice.value().deviceID;
        if (devices.empty() || overrideDeviceID < 0 || static_cast<size_t>(overrideDeviceID) >= devices.size())
        {
            std::ostringstream oss;
            oss << "Attempted to manually select a device with an invalid index. Selected index: " << overrideDeviceID
                << ". Available devices: " << devices.size();
            throw std::invalid_argument(oss.str());
        }

        const auto &overrideDevice = devices[static_cast<size_t>(overrideDeviceID)];
        if (IsDeviceSuitable(requiredDeviceExtensions, requiredFeatureRequests, overrideDevice,
                             m_surface.has_value() ? &m_surface.value() : nullptr))
        {
            suitableDevices.push_back(overrideDevice);
        }
    }
    else
    {
        for (const auto &nDevice : devices)
        {
            if (IsDeviceSuitable(requiredDeviceExtensions, requiredFeatureRequests, nDevice,
                                 m_surface.has_value() ? &m_surface.value() : nullptr))
            {
                if (nDevice)
                    suitableDevices.push_back(nDevice);
            }
        }
    }

    // pick the best device of the potential devices that are suitable
    std::vector<vk::PhysicalDevice> optimalDevices = std::vector<vk::PhysicalDevice>();
    uint32_t largestQueueFamilyCount = 0;
    for (const auto &nDevice : suitableDevices)
    {
        auto indicies = FindQueueFamilies(nDevice, m_surface.has_value() ? &m_surface.value() : nullptr);
        if (indicies.isOptimalSupport(needsPresentationSupport))
        {
            // try to pick the device that has the most seperate queue families
            if (indicies.getUniques().size() > largestQueueFamilyCount)
            {
                largestQueueFamilyCount = star::common::casts::size_t_to_unsigned_int(indicies.getUniques().size());
                picked = nDevice;
            }
        }
    }

    // check for a fully supported device that also satisfies all required features and extensions
    if (!picked)
    {
        for (const auto &nDevice : suitableDevices)
        {
            auto indicies = FindQueueFamilies(nDevice, m_surface.has_value() ? &m_surface.value() : nullptr);
            if (indicies.isFullySupported(needsPresentationSupport))
            {
                picked = nDevice;
            }
        }
    }

    return picked;
}

StarDevice::Builder &StarDevice::Builder::setOverrideDeviceID(int deviceID)
{
    assert(!m_overrideDevice);
    m_overrideDevice = OverridenDeviceSelected{.deviceID = std::move(deviceID)};
    return *this;
}

StarDevice::Builder &StarDevice::Builder::addRequiredDeviceRequirements(const DeviceRequirements &requirements)
{
    m_additionalDeviceRequirements.requiredDeviceExtensions.insert(
        m_additionalDeviceRequirements.requiredDeviceExtensions.end(), requirements.requiredDeviceExtensions.begin(),
        requirements.requiredDeviceExtensions.end());
    m_additionalDeviceRequirements.physicalDeviceFeatureRequests.insert(
        m_additionalDeviceRequirements.physicalDeviceFeatureRequests.end(),
        requirements.physicalDeviceFeatureRequests.begin(), requirements.physicalDeviceFeatureRequests.end());
    return *this;
}

StarDevice::Builder &StarDevice::Builder::setRenderingDeviceFeatures(std::set<Rendering_Device_Features> features)
{
    m_deviceFeatures = std::move(features);
    return *this;
}

StarDevice::Builder &StarDevice::Builder::setAdditionalExtensions(const std::vector<const char *> &extensions)
{
    m_extensions = extensions;
    return *this;
}

StarDevice::Builder &StarDevice::Builder::setOptionalSurface(vk::SurfaceKHR surface)
{
    m_surface = surface;
    return *this;
}

StarDevice::Builder &StarDevice::Builder::setRequiresShaderFloat64(bool requiresShaderFloat64)
{
    m_requiresShaderFloat64 = requiresShaderFloat64;
    return *this;
}

StarDevice StarDevice::Builder::build()
{
    vk::PhysicalDevice physicalDevice{VK_NULL_HANDLE};
    vk::Device device{VK_NULL_HANDLE};

    auto requiredFeatureRequests = GetEngineRequiredPhysicalDeviceFeatureRequests(m_requiresShaderFloat64);
    requiredFeatureRequests.insert(requiredFeatureRequests.end(),
                                   m_additionalDeviceRequirements.physicalDeviceFeatureRequests.begin(),
                                   m_additionalDeviceRequirements.physicalDeviceFeatureRequests.end());

    auto requiredDeviceExtensions = GetRequiredDeviceExtensions();
    requiredDeviceExtensions.insert(requiredDeviceExtensions.end(),
                                    m_additionalDeviceRequirements.requiredDeviceExtensions.begin(),
                                    m_additionalDeviceRequirements.requiredDeviceExtensions.end());
    requiredDeviceExtensions.insert(requiredDeviceExtensions.end(), m_extensions.begin(), m_extensions.end());
    requiredDeviceExtensions = GetUniqueRequiredDeviceExtensions(std::move(requiredDeviceExtensions));

    physicalDevice = pickPhysicalDevice(requiredDeviceExtensions, requiredFeatureRequests);
    if (physicalDevice == VK_NULL_HANDLE)
    {
        STAR_THROW("Failed to select a physical device satisfying the required device features and extensions");
    }
    LogPhysicalDeviceInfo(physicalDevice);

    vk::PhysicalDeviceFeatures enabledPhysicalDeviceFeatures =
        CreateEnabledPhysicalDeviceFeatures(requiredFeatureRequests);

    // Enable the optional texture-compression features that the selected device supports.
    {
        const vk::PhysicalDeviceFeatures supportedFeatures = physicalDevice.getFeatures();
        enabledPhysicalDeviceFeatures.textureCompressionBC = supportedFeatures.textureCompressionBC;
        enabledPhysicalDeviceFeatures.textureCompressionASTC_LDR = supportedFeatures.textureCompressionASTC_LDR;
        enabledPhysicalDeviceFeatures.textureCompressionETC2 = supportedFeatures.textureCompressionETC2;
    }

    device = CreateLogicalDevice(physicalDevice, m_instance, enabledPhysicalDeviceFeatures, requiredDeviceExtensions,
                                 m_deviceFeatures, m_surface);
    if (device == VK_NULL_HANDLE)
        STAR_THROW("Failed to create logical vulkan device");

    Allocator allocator(device, physicalDevice, m_instance.getVulkanInstance());
    return m_surface ? StarDevice(std::move(allocator), std::move(device), std::move(physicalDevice), m_surface.value())
                     : StarDevice(std::move(allocator), std::move(device), std::move(physicalDevice));
}

StarDevice::StarDevice(StarDevice &&other) noexcept
    : m_vulkanDevice(other.m_vulkanDevice), m_allocator(std::move(other.m_allocator)), m_physicalDevice(other.m_physicalDevice)
{
    other.m_vulkanDevice = VK_NULL_HANDLE;
}

StarDevice &StarDevice::operator=(StarDevice &&other) noexcept
{
    if (this != &other)
    {
        m_vulkanDevice = std::move(other.m_vulkanDevice);
        m_allocator = std::move(other.m_allocator);
        m_physicalDevice = std::move(other.m_physicalDevice);

        other.m_vulkanDevice = VK_NULL_HANDLE;
    }

    return *this;
}

StarDevice::StarDevice(star::Allocator allocator, vk::Device device, vk::PhysicalDevice physicalDevice)
    : m_allocator(std::move(allocator)), m_vulkanDevice(std::move(device)), m_physicalDevice(std::move(physicalDevice))
{
}

StarDevice::StarDevice(star::Allocator allocator, vk::Device device, vk::PhysicalDevice physicalDevice,
                       vk::SurfaceKHR optionalRenderingSurface)
    : m_allocator(std::move(allocator)), m_vulkanDevice(std::move(device)), m_physicalDevice(std::move(physicalDevice)),
      m_renderingSurface(std::move(optionalRenderingSurface))
{
}

StarDevice::~StarDevice()
{
    if (m_vulkanDevice != VK_NULL_HANDLE)
    {
        m_allocator.cleanupRender();
        m_vulkanDevice.destroy();
        m_vulkanDevice = VK_NULL_HANDLE;
    }
}

QueueFamilyIndices StarDevice::getQueueInfo()
{
    return FindQueueFamilies(m_physicalDevice, m_renderingSurface.has_value() ? &m_renderingSurface.value() : nullptr);
}

QueueFamilyIndices StarDevice::FindQueueFamilies(const vk::PhysicalDevice &device,
                                                 const vk::SurfaceKHR *optionalRenderingSurface)
{
    QueueFamilyIndices indicies;

    std::vector<vk::QueueFamilyProperties> queueFamilies = device.getQueueFamilyProperties();

    uint32_t i = 0;
    for (const auto &queueFamily : queueFamilies)
    {
        bool supportPresent = false;
        if (optionalRenderingSurface != nullptr && device.getSurfaceSupportKHR(i, *optionalRenderingSurface))
        {
            supportPresent = true;
        }

        indicies.registerFamily(i, queueFamily.queueFlags, supportPresent, queueFamily.queueCount);
        i++;
    }

    return indicies;
}

uint32_t StarDevice::findMemoryType(uint32_t typeFilter, vk::MemoryPropertyFlags propertyFlags)
{
    // query available memory -- right now only concerned with memory type, not the heap that it comes from
    /*VkPhysicalDeviceMemoryProperties contains:
    1. memoryTypes
    2. memoryHeaps - distinct memory resources (dedicated VRAM or swap space)
    */
    vk::PhysicalDeviceMemoryProperties memProperties = this->m_physicalDevice.getMemoryProperties();

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++)
    {
        // use binary AND to test each bit (Left Shift)
        // check memory types array for more detailed information on memory capabilities
        // we need to be able to write to memory, so speficially looking to be able to MAP to the memory to write to it
        // from the CPU -- VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
        // also need VK_MEMORY_PROPERTY_HOST_COHERENT_BIT

        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & propertyFlags) == propertyFlags)
        {
            return i;
        }
    }

    STAR_THROW("failed to find suitable memory type");
}

bool StarDevice::verifyImageCreate(vk::ImageCreateInfo imageInfo)
{
    try
    {
        vk::ImageFormatProperties pros = this->m_physicalDevice.getImageFormatProperties(
            imageInfo.format, imageInfo.imageType, imageInfo.tiling, imageInfo.usage, imageInfo.flags);
    }
    catch (const std::exception &ex)
    {
        std::ostringstream oss;
        oss << "An error occurred while attempting to verify new image: " << ex.what();
        star::core::logging::warning(oss.str());
        return false;
    }
    return true;
}

bool StarDevice::findSupportedFormat(const std::vector<vk::Format> &candidates, vk::ImageTiling tiling,
                                     vk::FormatFeatureFlags features, vk::Format &selectedFormat) const
{
    for (vk::Format format : candidates)
    {
        // VkFormatProperties:
        // linearTilingFeatures
        // optimalTilingFeatures
        // bufferFeatures
        vk::FormatProperties props = this->m_physicalDevice.getFormatProperties(format);

        // check if the properties matches the requirenments for tiling
        if (tiling == vk::ImageTiling::eLinear && (props.linearTilingFeatures & features) == features)
        {
            selectedFormat = format;
            return true;
        }
        else if ((tiling == vk::ImageTiling::eOptimal) && (props.optimalTilingFeatures & features) == features)
        {
            selectedFormat = format;
            return true;
        }
    }

    return false;
}

void StarDevice::createBuffer(vk::DeviceSize size, vk::BufferUsageFlags usageFlags, vk::MemoryPropertyFlags properties,
                              vk::Buffer &buffer, vk::DeviceMemory &bufferMemory)
{
    vk::BufferCreateInfo bufferInfo{};

    bufferInfo.sType = vk::StructureType::eBufferCreateInfo;
    bufferInfo.size = size;
    bufferInfo.usage = usageFlags; // purpose of data in buffer
    bufferInfo.sharingMode =
        vk::SharingMode::eExclusive; // buffers can be owned by specific queue family or shared between them at the same
                                     // time. This only used for graphics queue

    buffer = this->m_vulkanDevice.createBuffer(bufferInfo);

    if (!buffer)
    {
        STAR_THROW("Failed to create buffer");
    }

    // need to allocate memory for the buffer object
    /* VkMemoryRequirements:
        1. size - number of required bytes in memory
        2. alignments - offset in bytes where the buffer begins in the allocated region of memory (depends on
       bufferInfo.useage and bufferInfo.flags)
        3. memoryTypeBits - bit fied of the memory types that are suitable for the buffer
    */
    vk::MemoryRequirements memRequirenments = this->m_vulkanDevice.getBufferMemoryRequirements(buffer);

    assert(size <= memRequirenments.size);

    vk::MemoryAllocateInfo allocInfo{};
    allocInfo.sType = vk::StructureType::eMemoryAllocateInfo;
    allocInfo.allocationSize = memRequirenments.size;
    allocInfo.memoryTypeIndex = findMemoryType(memRequirenments.memoryTypeBits, properties);

    bufferMemory = this->m_vulkanDevice.allocateMemory(allocInfo);

    // should not call vkAllocateMemory for every object. Bundle objects into one call and use offsets
    if (!bufferMemory)
    {
        STAR_THROW("failed to allocate buffer memory");
    }

    // 4th argument: offset within the region of memory. Since memory is allocated specifically for this vertex buffer,
    // the offset is 0 if not 0, required to be divisible by memRequirenments.alignment
    this->m_vulkanDevice.bindBufferMemory(buffer, bufferMemory, 0);
}

void StarDevice::createImageWithInfo(const vk::ImageCreateInfo &imageInfo, vk::MemoryPropertyFlags properties,
                                     vk::Image &image, vk::DeviceMemory &imageMemory)
{

    image = this->m_vulkanDevice.createImage(imageInfo);
    if (!image)
    {
        STAR_THROW("Failed to create vulkan image");
    }

    /* Allocate the memory for the imag*/
    vk::MemoryRequirements memRequirements = this->m_vulkanDevice.getImageMemoryRequirements(image);

    vk::MemoryAllocateInfo allocInfo{};
    allocInfo.sType = vk::StructureType::eMemoryAllocateInfo;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, properties);

    imageMemory = this->m_vulkanDevice.allocateMemory(allocInfo);
    if (!imageMemory)
    {
        STAR_THROW("Failed to allocate image memory");
    }

    this->m_vulkanDevice.bindImageMemory(image, imageMemory, 0);
}

core::SwapChainSupportDetails StarDevice::QuerySwapchainSupport(const vk::PhysicalDevice &device,
                                                                vk::SurfaceKHR surface)
{
    core::SwapChainSupportDetails details;
    uint32_t formatCount, presentModeCount;

    // get surface capabilities
    details.capabilities = device.getSurfaceCapabilitiesKHR(surface);

    {
        const auto result = device.getSurfaceFormatsKHR(surface, &formatCount, nullptr);
        if (result != vk::Result::eSuccess)
        {
            STAR_THROW("Failed to get any surface formats from device");
        }
    }

    {
        const auto result = device.getSurfacePresentModesKHR(surface, &presentModeCount, nullptr);
        if (result != vk::Result::eSuccess)
        {
            STAR_THROW("Failed to get surface present modes from device");
        }
    }

    if (formatCount != 0)
    {
        // resize vector in order to hold all available formats
        details.formats.resize(formatCount);

        const auto result = device.getSurfaceFormatsKHR(surface, &formatCount, details.formats.data());
        if (result != vk::Result::eSuccess)
        {
            STAR_THROW("Failed to get surface present modes from device");
        }
    }

    if (presentModeCount != 0)
    {
        // resize for same reasons as format
        details.presentModes.resize(presentModeCount);

        const auto result = device.getSurfacePresentModesKHR(surface, &presentModeCount, details.presentModes.data());
        if (result != vk::Result::eSuccess)
        {
            STAR_THROW("Failed to get surface present modes from device");
        }
    }

    return details;
}

void StarDevice::assignDebugName(vk::ObjectType objectType, uint64_t objectHandle, const std::string &name)
{
#ifndef NDEBUG
    if (name.empty())
    {
        return;
    }

    if (VULKAN_HPP_DEFAULT_DISPATCHER.vkSetDebugUtilsObjectNameEXT == nullptr)
    {
        static std::once_flag entryPointUnavailableLogged;
        std::call_once(entryPointUnavailableLogged, [] {
            star::core::logging::log(
                star::core::logging::LogLevel::warning,
                "StarDevice: vkSetDebugUtilsObjectNameEXT could not be resolved; debug object names will not be "
                "attached. Ensure the VK_EXT_debug_utils instance extension is enabled.");
        });

        return;
    }

    vk::DebugUtilsObjectNameInfoEXT nameInfo = vk::DebugUtilsObjectNameInfoEXT()
                                                   .setObjectType(objectType)
                                                   .setObjectHandle(objectHandle)
                                                   .setPObjectName(name.c_str());
    this->m_vulkanDevice.setDebugUtilsObjectNameEXT(nameInfo);
#else
    static_cast<void>(objectType);
    static_cast<void>(objectHandle);
    static_cast<void>(name);
#endif
}
} // namespace star::core::device