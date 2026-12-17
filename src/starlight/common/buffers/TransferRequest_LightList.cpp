#include "TransferRequest_LightList.hpp"

#include "starlight/core/Exceptions.hpp"
#include "starlight/maker/buffer/MakeBuffer.hpp"

#include <star_common/helper/CastHelpers.hpp>

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::LightList::createStagingBuffer(
    core::device::StarDevice &device) const
{
    uint32_t numLights = 0;
    star::common::casts::SafeCast<size_t, uint32_t>(m_myLights.size(), numLights);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult = star::maker::buffer::MakeBuffer(device)
                                .setCreateInfo(Allocator::AllocationBuilder()
                                                   .setFlags(VMA_ALLOCATION_CREATE_MAPPED_BIT |
                                                             VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT)
                                                   .setUsage(VMA_MEMORY_USAGE_AUTO)
                                                   .build(),
                                               vk::BufferCreateInfo()
                                                   .setSharingMode(vk::SharingMode::eExclusive)
                                                   .setSize(sizeof(LightBufferObject) * numLights)
                                                   .setUsage(vk::BufferUsageFlagBits::eTransferSrc),
                                               "LightList_Stage")
                                .setInstanceCount(numLights)
                                .setInstanceSize(sizeof(LightBufferObject))
                                .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create staging buffer for light list: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::LightList::createFinal(
    core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const
{
    std::vector<uint32_t> indices = std::vector<uint32_t>{this->m_graphicsQueueFamilyIndex};
    indices.reserve(transferQueueFamilyIndex.size() + 1);
    for (const auto &index : transferQueueFamilyIndex)
        indices.push_back(index);

    uint32_t numIndices, numLights;
    star::common::casts::SafeCast<size_t, uint32_t>(indices.size(), numIndices);
    star::common::casts::SafeCast<size_t, uint32_t>(m_myLights.size(), numLights);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult = star::maker::buffer::MakeBuffer(device)
                                .setCreateInfo(Allocator::AllocationBuilder()
                                                   .setFlags(VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT)
                                                   .setUsage(VMA_MEMORY_USAGE_AUTO)
                                                   .build(),
                                               vk::BufferCreateInfo()
                                                   .setSharingMode(vk::SharingMode::eConcurrent)
                                                   .setPQueueFamilyIndices(indices.data())
                                                   .setQueueFamilyIndexCount(numIndices)
                                                   .setSize(sizeof(LightBufferObject) * numLights)
                                                   .setUsage(vk::BufferUsageFlagBits::eTransferDst |
                                                             vk::BufferUsageFlagBits::eStorageBuffer),
                                               "LightList")
                                .setInstanceCount(numLights)
                                .setInstanceSize(sizeof(LightBufferObject))
                                .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create final buffer for light list: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

void star::TransferRequest::LightList::writeDataToStageBuffer(StarBuffers::Buffer &buffer) const
{
    void *mapped = nullptr;
    buffer.map(&mapped);

    std::vector<LightBufferObject> lightInformation(this->m_myLights.size());
    LightBufferObject newBufferObject{};

    for (size_t i = 0; i < this->m_myLights.size(); i++)
    {
        const Light &currLight = this->m_myLights.at(i);
        newBufferObject.position = glm::vec4{currLight.getPosition(), 1.0f};
        newBufferObject.direction = glm::vec4{currLight.getDirection(), 0.0f};
        newBufferObject.ambient = glm::vec4{currLight.getAmbient(), 1.0f};
        newBufferObject.diffuse = glm::vec4{currLight.getDiffuse(), 1.0f};
        newBufferObject.specular = glm::vec4{currLight.getSpecular(), 1.0f};
        newBufferObject.settings.x = currLight.getEnabled() ? 1 : 0;
        newBufferObject.settings.y = currLight.getType();
        newBufferObject.controls.x = glm::cos(
            glm::radians(currLight.getInnerDiameter())); // represent the diameter of light as the cos of the light
                                                         // (increase shader performance when doing comparison)
        newBufferObject.controls.y = glm::cos(glm::radians(currLight.getOuterDiameter()));
        newBufferObject.luminance = m_myLights[i].getLuminance();
        lightInformation[i] = newBufferObject;
    }

    buffer.writeToBuffer(lightInformation.data(), mapped, sizeof(LightBufferObject) * lightInformation.size());

    buffer.unmap();
}
