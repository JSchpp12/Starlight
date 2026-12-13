#include "starlight/maker/texture/MakeTextureView.hpp"

#include "starlight/core/device/StarDevice.hpp"
#include "starlight/factory/TextureFactory.hpp"

#include <exception>
#include <expected>
#include <utility>

namespace star::maker::texture
{
static TextureViewMakeError::Cause ToCause(star::StarTextures::TextureFactory::TextureFactoryError::Kind kind)
{
    using Kind = star::StarTextures::TextureFactory::TextureFactoryError::Kind;

    switch (kind)
    {
    case Kind::out_of_memory:
        return TextureViewMakeError::Cause::out_of_memory;
    case Kind::device_lost:
        return TextureViewMakeError::Cause::device_lost;
    case Kind::invalid_config:
    case Kind::unsupported_format:
    case Kind::unknown:
    default:
        return TextureViewMakeError::Cause::invalid_config;
    }
}

static const char *Detail(star::StarTextures::TextureFactory::TextureFactoryError::Kind kind)
{
    using Kind = star::StarTextures::TextureFactory::TextureFactoryError::Kind;

    switch (kind)
    {
    case Kind::out_of_memory:
        return "Failed to allocate memory for texture view";
    case Kind::device_lost:
        return "The device was lost while creating the texture view";
    case Kind::invalid_config:
    case Kind::unsupported_format:
    case Kind::unknown:
    default:
        return "Unknown error while creating texture view";
    }
}

MakeTextureView::MakeTextureView(core::device::StarDevice &device) : m_device(device)
{
}

MakeTextureView &MakeTextureView::addViewInfo(const vk::ImageViewCreateInfo &info)
{
    m_views.push_back(info);
    return *this;
}

MakeTextureView &MakeTextureView::setImage(vk::Image image)
{
    m_image = image;
    return *this;
}

MakeTextureView &MakeTextureView::setMipmapLevels(uint32_t mipmapLevels)
{
    m_mipmapLevels = mipmapLevels;
    return *this;
}

MakeTextureView &MakeTextureView::setDebugName(std::string debugName)
{
    m_debugName = std::move(debugName);
    return *this;
}

std::expected<star::StarTextures::TextureView, TextureViewMakeError> MakeTextureView::produce()
{
    if (m_image == VK_NULL_HANDLE)
    {
        return std::unexpected(TextureViewMakeError{TextureViewMakeError::Cause::invalid_config,
                                                    "Image must be set before building a texture view"});
    }

    std::expected<star::StarTextures::TextureView, star::StarTextures::TextureFactory::TextureFactoryError> view =
        createView();
    if (!view)
    {
        return std::unexpected(TextureViewMakeError{ToCause(view.error().kind), Detail(view.error().kind)});
    }

    return std::move(*view);
}

TextureViewMakeError MakeTextureView::mapException(std::exception_ptr exception)
{
    try
    {
        std::rethrow_exception(std::move(exception));
    }
    catch (const vk::OutOfHostMemoryError &e)
    {
        return {TextureViewMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::OutOfDeviceMemoryError &e)
    {
        return {TextureViewMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::OutOfPoolMemoryError &e)
    {
        return {TextureViewMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::MemoryMapFailedError &e)
    {
        return {TextureViewMakeError::Cause::out_of_memory, e.what()};
    }
    catch (const vk::DeviceLostError &e)
    {
        return {TextureViewMakeError::Cause::device_lost, e.what()};
    }
    catch (const std::bad_alloc &)
    {
        return {TextureViewMakeError::Cause::out_of_memory, "Failed to allocate memory for texture view"};
    }
    catch (const std::exception &e)
    {
        return {TextureViewMakeError::Cause::invalid_config, e.what()};
    }
    catch (...)
    {
        return {TextureViewMakeError::Cause::invalid_config, "Unknown error while creating texture view"};
    }
}

std::expected<star::StarTextures::TextureView, star::StarTextures::TextureFactory::TextureFactoryError>
MakeTextureView::createView() noexcept
{
    return star::StarTextures::TextureFactory::CreateViews(m_device, m_image, m_views, m_mipmapLevels, m_debugName);
}
} // namespace star::maker::texture
