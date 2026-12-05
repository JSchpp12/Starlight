#include "StarMesh.hpp"

#include "core/device/DeviceContext.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "device/managers/Material.hpp"
#include "managers/ManagerRenderResource.hpp"
#include "starlight/core/transfer/RegisterTransferWait.hpp"

namespace star
{
static void CalcBoundingBox(const std::vector<star::Vertex> &verts, glm::vec3 &upperBoundingBoxCoord,
                            glm::vec3 &lowerBoundingBoxCoord)
{
    glm::vec3 max{}, min{};

    // calcualte bounding box info
    for (size_t i = 1; i < verts.size(); i++)
    {
        if (verts.at(i).pos.x < min.x)
            min.x = verts.at(i).pos.x;
        if (verts.at(i).pos.y < min.y)
            min.y = verts.at(i).pos.y;
        if (verts.at(i).pos.z < min.z)
            min.z = verts.at(i).pos.z;

        if (verts.at(i).pos.x > max.x)
            max.x = verts.at(i).pos.x;
        if (verts.at(i).pos.y > max.y)
            max.y = verts.at(i).pos.y;
        if (verts.at(i).pos.z > max.z)
            max.z = verts.at(i).pos.z;
    }

    lowerBoundingBoxCoord = min;
    upperBoundingBoxCoord = max;
}

StarMesh::StarMesh(Handle vertBuffer, Handle indBuffer, const std::vector<Vertex> &vertices,
                   const std::vector<uint32_t> &indices, Handle material, bool hasAdjacenciesPacked)
    : m_materialHandle(std::move(material)), hasAdjacenciesPacked(hasAdjacenciesPacked),
      triangular(indices.size() % 3 == 0), numVerts(star::common::casts::size_t_to_unsigned_int(vertices.size())),
      numInds(star::common::casts::size_t_to_unsigned_int(indices.size())), vertBuffer(vertBuffer), indBuffer(indBuffer)
{
    CalcBoundingBox(vertices, this->aaboundingBoxBounds[1], this->aaboundingBoxBounds[0]);
}

StarMesh::StarMesh(Handle vertBuffer, Handle indBuffer, const std::vector<Vertex> &vertices,
                   const std::vector<uint32_t> &indices, Handle material, glm::vec3 boundBoxMinCoord,
                   glm::vec3 boundBoxMaxCoord, bool packAdjacencies)
    : m_materialHandle(std::move(material)), hasAdjacenciesPacked(packAdjacencies), triangular(indices.size() % 3 == 0),
      aaboundingBoxBounds{boundBoxMinCoord, boundBoxMaxCoord},
      numVerts(star::common::casts::size_t_to_unsigned_int(vertices.size())),
      numInds(star::common::casts::size_t_to_unsigned_int(indices.size())), vertBuffer(vertBuffer), indBuffer(indBuffer)
{
    CalcBoundingBox(vertices, this->aaboundingBoxBounds[1], this->aaboundingBoxBounds[0]);
}

StarMesh::StarMesh(Handle vertBuffer, Handle indBuffer, uint32_t vertexCount, uint32_t indexCount, Handle material,
                   glm::vec3 boundBoxMinCoord, glm::vec3 boundBoxMaxCoord, bool hasAdjacenciesPacked)
    : m_materialHandle(std::move(material)), hasAdjacenciesPacked(hasAdjacenciesPacked),
      triangular(indexCount % 3 == 0), aaboundingBoxBounds{std::move(boundBoxMinCoord), std::move(boundBoxMaxCoord)},
      numVerts(vertexCount), numInds(indexCount), vertBuffer(vertBuffer), indBuffer(indBuffer)
{
}

void star::StarMesh::prepRender(star::core::device::DeviceContext &context)
{
    m_deviceID = context.getDeviceID();
    m_material = context.getGraphicsManagers().materialManager.getMaterial(m_materialHandle);
}

bool star::StarMesh::isKnownToBeReady(uint8_t frameInFlightIndex)
{
    if (this->isReady)
        return true;

    // need to also check if vert + ind buffers are ready
    if (ManagerRenderResource::isReady(m_deviceID, this->vertBuffer) &&
        ManagerRenderResource::isReady(m_deviceID, this->indBuffer) && m_material != nullptr &&
        m_material->isKnownToBeReady(frameInFlightIndex))
    {
        this->isReady = true;
        return true;
    }

    return false;
}

void star::StarMesh::recordRenderPassCommands(vk::CommandBuffer commandBuffer, vk::PipelineLayout pipelineLayout,
                                              uint8_t frameInFlightIndex, uint32_t instanceCount,
                                              uint32_t descriptorSetStartIndex, uint32_t firstInstance)
{

    if (m_material != nullptr)
        m_material->bind(commandBuffer, pipelineLayout, frameInFlightIndex, descriptorSetStartIndex);

    const vk::DeviceSize offset{0};
    auto &vBuff = ManagerRenderResource::getBuffer(m_deviceID, this->vertBuffer);
    auto &iBuff = ManagerRenderResource::getBuffer(m_deviceID, this->indBuffer);
    commandBuffer.bindVertexBuffers(0, vBuff.getVulkanBuffer(), offset);
    commandBuffer.bindIndexBuffer(iBuff.getVulkanBuffer(), offset, vk::IndexType::eUint32);
    commandBuffer.drawIndexed(this->numInds, instanceCount, 0, 0, firstInstance);
}

void star::StarMesh::registerTransferWaits(core::device::DeviceContext &context, Handle commandBuffer)
{
    const Handle deviceID = context.getDeviceID();

    if (vertBuffer.isInitialized())
    {
        const auto &signal =
            context.getManagerRenderResource().get<StarBuffers::Buffer>(deviceID, vertBuffer)->gpuWorkDoneSignal;
        if (signal.has_value())
            core::transfer::RegisterTransferWait(context, commandBuffer, vertBuffer, signal->record,
                                                 vk::PipelineStageFlagBits::eVertexInput);
    }

    if (indBuffer.isInitialized())
    {
        const auto &signal =
            context.getManagerRenderResource().get<StarBuffers::Buffer>(deviceID, indBuffer)->gpuWorkDoneSignal;
        if (signal.has_value())
            core::transfer::RegisterTransferWait(context, commandBuffer, indBuffer, signal->record,
                                                 vk::PipelineStageFlagBits::eVertexInput);
    }
}
} // namespace star