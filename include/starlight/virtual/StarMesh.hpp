#pragma once

#include "StarCommandBuffer.hpp"
#include "StarDescriptorBuilders.hpp"
#include "StarMaterial.hpp"
#include "Vertex.hpp"

#include <star_common/Handle.hpp>
#include <star_common/helper/CastHelpers.hpp>

#include <vulkan/vulkan.hpp>

#include <array>
#include <cassert>

namespace star::core::device
{
class DeviceContext;
}

namespace star
{
class StarMesh
{
  public:
    StarMesh(Handle vertBuffer, Handle indBuffer, const std::vector<Vertex> &vertices,
             const std::vector<uint32_t> &indices, Handle material, bool hasAdjacenciesPacked);

    StarMesh(Handle vertBuffer, Handle indBuffer, const std::vector<Vertex> &vertices,
             const std::vector<uint32_t> &indices, Handle material, glm::vec3 boundBoxMinCoord,
             glm::vec3 boundBoxMaxCoord, bool packAdjacencies = false);

    /// Construct with a precomputed bounding box and explicit vertex/index counts,
    /// without needing the host vertex data. Use when vertices are uploaded as a
    /// compact, non-Vertex host type (e.g. a terrain-specific vertex format) and the
    /// bounding box has already been computed by the caller.
    StarMesh(Handle vertBuffer, Handle indBuffer, uint32_t vertexCount, uint32_t indexCount, Handle material,
             glm::vec3 boundBoxMinCoord, glm::vec3 boundBoxMaxCoord, bool hasAdjacenciesPacked = false);

    virtual ~StarMesh() = default;

    virtual void prepRender(core::device::DeviceContext &device);

    virtual void recordRenderPassCommands(vk::CommandBuffer commandBuffer, vk::PipelineLayout pipelineLayout,
                                          uint8_t frameInFlightIndex, uint32_t instanceCount,
                                          uint32_t descriptorSetStartIndex = 0, uint32_t firstInstance = 0);

    bool isKnownToBeReady(uint8_t frameInFlightIndex);

    void registerTransferWaits(core::device::DeviceContext &context, Handle commandBuffer);

    StarMaterial &getMaterial()
    {
        assert(m_material != nullptr && "StarMesh::prepRender must run before getMaterial()");
        return *m_material;
    }
    bool hasAdjacentVertsPacked() const
    {
        return this->m_hasAdjacenciesPacked;
    }
    bool isTriangular() const
    {
        return this->m_triangular;
    }
    std::array<glm::vec3, 2> getBoundingBoxCoords() const
    {
        return std::array<glm::vec3, 2>{this->m_aaboundingBoxBounds[0], this->m_aaboundingBoxBounds[1]};
    }

    uint32_t getNumVerts() const
    {
        return this->m_numVerts;
    }
    uint32_t getNumIndices() const
    {
        return this->m_numInds;
    }

  protected:
    Handle m_deviceID;
    Handle m_vertBuffer, m_indBuffer;
    glm::vec3 m_aaboundingBoxBounds[2];
    Handle m_materialHandle;
    /// @brief Resolved in prepRender from the device context; the material object is manager-owned.
    StarMaterial *m_material = nullptr;
    uint32_t m_numVerts = 0, m_numInds = 0;
    bool m_hasAdjacenciesPacked = false;
    bool m_triangular = false;
    bool m_isReady = false;
};
} // namespace star