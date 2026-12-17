#include "TransferRequest_InstanceNormalInfo.hpp"

#include "starlight/core/Exceptions.hpp"
#include "starlight/factory/BufferFactory.hpp"
#include "starlight/maker/buffer/MakeBuffer.hpp"

#include <star_common/helper/CastHelpers.hpp>

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::InstanceNormalInfo::createStagingBuffer(
    core::device::StarDevice &device) const
{
    const vk::DeviceSize alignmentSize =
        StarBuffers::BufferFactory::GetAlignment(sizeof(glm::mat4), this->m_minUniformBufferOffsetAlignment);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult =
        star::maker::buffer::MakeBuffer(device)
            .setCreateInfo(
                Allocator::AllocationBuilder()
                    .setFlags(VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT)
                    .setUsage(VMA_MEMORY_USAGE_AUTO)
                    .build(),
                vk::BufferCreateInfo()
                    .setSharingMode(vk::SharingMode::eExclusive)
                    .setSize(star::common::casts::size_t_to_unsigned_int(this->m_normalMatrixInfo.size() * alignmentSize))
                    .setUsage(vk::BufferUsageFlagBits::eTransferSrc),
                "InstanceNormalInfo_SRC")
            .setInstanceCount(star::common::casts::size_t_to_unsigned_int(this->m_normalMatrixInfo.size()))
            .setInstanceSize(sizeof(glm::mat4))
            .setMinOffsetAlignment(this->m_minUniformBufferOffsetAlignment)
            .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create staging buffer for instance normal info: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

std::unique_ptr<star::StarBuffers::Buffer> star::TransferRequest::InstanceNormalInfo::createFinal(
    core::device::StarDevice &device, const std::vector<uint32_t> &transferQueueFamilyIndex) const
{
    std::vector<uint32_t> indices = {this->m_graphicsQueueFamilyIndex};
    indices.reserve(transferQueueFamilyIndex.size() + 1);

    for (const auto &queueFamilyIndex : transferQueueFamilyIndex)
        indices.push_back(queueFamilyIndex);

    const vk::DeviceSize alignmentSize =
        StarBuffers::BufferFactory::GetAlignment(sizeof(glm::mat4), this->m_minUniformBufferOffsetAlignment);

    star::StarBuffers::Buffer builtBuffer;
    const auto makeResult =
        star::maker::buffer::MakeBuffer(device)
            .setCreateInfo(
                Allocator::AllocationBuilder()
                    .setFlags(VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT)
                    .setUsage(VMA_MEMORY_USAGE_AUTO)
                    .build(),
                vk::BufferCreateInfo()
                    .setSharingMode(vk::SharingMode::eConcurrent)
                    .setQueueFamilyIndexCount(static_cast<uint32_t>(indices.size()))
                    .setQueueFamilyIndices(indices)
                    .setSize(star::common::casts::size_t_to_unsigned_int(this->m_normalMatrixInfo.size() * alignmentSize))
                    .setUsage(vk::BufferUsageFlagBits::eTransferDst | vk::BufferUsageFlagBits::eUniformBuffer),
                "InstanceNormalInfo")
            .setInstanceCount(star::common::casts::size_t_to_unsigned_int(this->m_normalMatrixInfo.size()))
            .setInstanceSize(sizeof(glm::mat4))
            .setMinOffsetAlignment(this->m_minUniformBufferOffsetAlignment)
            .make(&builtBuffer, 1);
    if (!makeResult)
    {
        STAR_THROW("Failed to create final buffer for instance normal info: " + makeResult.error().detail);
    }

    return std::make_unique<star::StarBuffers::Buffer>(std::move(builtBuffer));
}

void star::TransferRequest::InstanceNormalInfo::writeDataToStageBuffer(star::StarBuffers::Buffer &buffer) const
{
    void *mapped = nullptr;
    buffer.map(&mapped);

    for (size_t i = 0; i < this->m_normalMatrixInfo.size(); i++)
    {
        glm::mat4 inverseTranspose = glm::inverse(glm::transpose(this->m_normalMatrixInfo[i]));
        buffer.writeToIndex(&inverseTranspose, mapped, i);
    }

    buffer.unmap();
}