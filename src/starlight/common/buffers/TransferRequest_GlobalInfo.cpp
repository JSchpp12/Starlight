#include "TransferRequest_GlobalInfo.hpp"

#include "starlight/core/Exceptions.hpp"
#include "starlight/maker/buffer/MakeBuffer.hpp"

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::GlobalInfo::createStagingBuffer(
    core::device::StarDevice &device) const
{
    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult = star::maker::buffer::MakeBuffer(device)
                                .setCreateInfo(Allocator::AllocationBuilder()
                                                   .setFlags(VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                                             VMA_ALLOCATION_CREATE_MAPPED_BIT)
                                                   .setUsage(VMA_MEMORY_USAGE_AUTO)
                                                   .build(),
                                               vk::BufferCreateInfo()
                                                   .setSharingMode(vk::SharingMode::eExclusive)
                                                   .setSize(sizeof(GlobalUniformBufferObject))
                                                   .setUsage(vk::BufferUsageFlagBits::eTransferSrc),
                                               "GlobalInfo_TransferSRC")
                                .setInstanceCount(1)
                                .setInstanceSize(sizeof(GlobalUniformBufferObject))
                                .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create staging buffer for global info: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::GlobalInfo::createFinal(
    core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const
{
    std::vector<uint32_t> indices;
    indices.reserve(transferQueueFamilyIndex.size() + this->m_queueFamilyIndices.size());

    for (const auto i : m_queueFamilyIndices)
        indices.push_back(i);

    for (auto &i : transferQueueFamilyIndex)
        indices.push_back(i);

    const auto bCreate = vk::BufferCreateInfo()
                             .setSharingMode(vk::SharingMode::eConcurrent)
                             .setSize(sizeof(GlobalUniformBufferObject))
                             .setUsage(vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eUniformBuffer)
                             .setQueueFamilyIndexCount(static_cast<uint32_t>(indices.size()))
                             .setPQueueFamilyIndices(indices.data());
    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult = star::maker::buffer::MakeBuffer(device)
                                .setCreateInfo(Allocator::AllocationBuilder()
                                                   .setFlags(VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT)
                                                   .setUsage(VMA_MEMORY_USAGE_AUTO)
                                                   .build(),
                                               bCreate, "GlobalInfo")
                                .setInstanceCount(1)
                                .setInstanceSize(sizeof(GlobalUniformBufferObject))
                                .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create final buffer for global info: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

void star::TransferRequest::GlobalInfo::writeDataToStageBuffer(star::StarBuffers::Buffer &buffer) const
{
    void *mapped = nullptr;
    buffer.map(&mapped);

    // update global ubo
    GlobalUniformBufferObject globalUbo;
    globalUbo.proj = this->m_camera.getProjectionMatrix();
    // glm designed for openGL where the Y coordinate of the flip coordinates is inverted. Fix this by flipping the sign
    // on the scaling factor of the Y axis in the projection matrix.
    globalUbo.view = this->m_camera.getViewMatrix();
    globalUbo.inverseView = glm::inverse(this->m_camera.getViewMatrix());

    buffer.writeToBuffer(&globalUbo, mapped, sizeof(globalUbo));

    buffer.unmap();
}