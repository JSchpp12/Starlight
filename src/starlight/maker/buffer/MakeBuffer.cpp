#include "starlight/maker/buffer/MakeBuffer.hpp"

#include "starlight/factory/BufferFactory.hpp"

#include <cassert>
#include <exception>

namespace star::maker::buffer
{
MakeBuffer::MakeBuffer(core::device::StarDevice &device) : m_device(device)
{
}

MakeBuffer &MakeBuffer::setCreateInfo(VmaAllocationCreateInfo nAllocInfo, vk::BufferCreateInfo nCreateInfo,
                                      std::string nAllocationName)
{
    m_createNewAllocationInfo = std::make_optional<StarBuffers::Buffer::Creators>(
        StarBuffers::Buffer::Creators(std::move(nCreateInfo), std::move(nAllocInfo), std::move(nAllocationName)));
    return *this;
}

MakeBuffer &MakeBuffer::setInstanceCount(uint32_t nInstanceCount)
{
    m_instanceCount = nInstanceCount;
    return *this;
}

MakeBuffer &MakeBuffer::setInstanceSize(vk::DeviceSize nInstanceSize)
{
    m_instanceSize = nInstanceSize;
    return *this;
}

MakeBuffer &MakeBuffer::setMinOffsetAlignment(vk::DeviceSize nMinOffsetAlignment)
{
    m_minOffsetAlignment = nMinOffsetAlignment;
    return *this;
}

std::expected<StarBuffers::Buffer, BufferMakeError> MakeBuffer::produce()
{
    if (!m_createNewAllocationInfo.has_value())
    {
        return std::unexpected(BufferMakeError{BufferMakeError::Cause::invalid_config,
                                               "Buffer create info must be set before building a buffer"});
    }

    if (m_instanceCount == 0)
    {
        return std::unexpected(BufferMakeError{BufferMakeError::Cause::invalid_config,
                                               "Instance count must be set before building a buffer"});
    }

    if (m_instanceSize == 0)
    {
        return std::unexpected(BufferMakeError{BufferMakeError::Cause::invalid_config,
                                               "Instance size must be set before building a buffer"});
    }

    return createBuffer();
}

BufferMakeError MakeBuffer::mapException(std::exception_ptr exception)
{
    try
    {
        std::rethrow_exception(std::move(exception));
    }
    catch (const vk::OutOfHostMemoryError &e)
    {
        return {BufferMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::OutOfDeviceMemoryError &e)
    {
        return {BufferMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::OutOfPoolMemoryError &e)
    {
        return {BufferMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::MemoryMapFailedError &e)
    {
        return {BufferMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::DeviceLostError &e)
    {
        return {BufferMakeError::Cause::device_lost, e.what()};
    }
    catch (const std::bad_alloc &)
    {
        return {BufferMakeError::Cause::out_of_memory, "Failed to allocate memory for buffer"};
    }
    catch (const std::exception &e)
    {
        return {BufferMakeError::Cause::invalid_config, e.what()};
    }
    catch (...)
    {
        return {BufferMakeError::Cause::invalid_config, "Unknown error while creating buffer"};
    }
}

StarBuffers::Buffer MakeBuffer::createBuffer()
{
    assert(m_createNewAllocationInfo.has_value());
    const StarBuffers::Buffer::Creators &creators = m_createNewAllocationInfo.value();

    return StarBuffers::BufferFactory::CreateBuffer(m_device, creators, m_instanceCount, m_instanceSize,
                                                    m_minOffsetAlignment);
}
} // namespace star::maker::buffer
