#include "starlight/object/BasicObject.hpp"

#include "core/device/managers/GraphicsContainer.hpp"
#include "managers/ManagerRenderResource.hpp"
#include "starlight/common/materials/BumpMaterial.hpp"
#include "starlight/common/materials/TextureMaterial.hpp"
#include "starlight/common/materials/VertColorMaterial.hpp"
#include "starlight/material/MaterialProvider.hpp"

#include "device/managers/Material.hpp"

#include "BumpMaterial.hpp"
#include "FileHelpers.hpp"
#include "StarMesh.hpp"
#include "TransferRequest_IndicesInfo.hpp"
#include "TransferRequest_VertInfo.hpp"
#include "VertColorMaterial.hpp"
#include "core/helper/queue/QueueHelpers.hpp"
#include "core/logging/LoggingFactory.hpp"

#include <star_common/helper/CastHelpers.hpp>

static std::optional<std::filesystem::path> LookForTextureFile(const std::filesystem::path &searchDir,
                                                               const std::string &textureFileName)
{
    std::optional<std::filesystem::path> found = std::nullopt;

    const auto files =
        star::file_helpers::FindFilesInDirectoryWithSameNameIgnoreFileType(searchDir.string(), textureFileName);
    if (files.size() > 0)
    {
        found = files[0];
    }

    return found;
}

static std::vector<std::unique_ptr<star::StarMaterial>> LoadMaterials(
    const std::filesystem::path &filePath, std::optional<std::filesystem::path> mediaSearchPath = std::nullopt)
{
    auto searchDir = mediaSearchPath.has_value() ? mediaSearchPath.value() : filePath.parent_path();

    if (!std::filesystem::exists(filePath))
    {
        std::ostringstream oss;
        oss << "Attempted to load object file which does not exist: " << filePath.string();
        STAR_THROW(oss.str());
    }

    /* Load Object From File */
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> fileMaterials;
    std::string warn, err;

    if (!tinyobj::LoadObj(&attrib, &shapes, &fileMaterials, &warn, &err, filePath.string().c_str(),
                          searchDir.string().c_str()))
    {
        std::ostringstream oss;
        oss << "An error occurred while loading obj file: " << filePath << "\n";
        oss << "Msg: " << warn + err;
        STAR_THROW(oss.str());
    }
    if (warn != "")
    {
        std::ostringstream oss;
        oss << "An error occurred while loading obj file" << std::endl;
        oss << warn << std::endl;
        oss << "Loading will continue..." << std::endl;
        star::core::logging::warning(oss.str());
    }

    std::vector<std::unique_ptr<star::StarMaterial>> materials;

    for (auto &fMaterial : fileMaterials)
    {
        const bool isTextureMaterial = !fMaterial.diffuse_texname.empty();
        const bool isBumpMaterial = isTextureMaterial && !fMaterial.bump_texname.empty();

        if (fMaterial.ambient[0] == 0)
        {
            fMaterial.ambient[0] = 1.0;
            fMaterial.ambient[1] = 1.0;
            fMaterial.ambient[2] = 1.0;
        }

        if (isBumpMaterial)
        {
            const auto bumpFile = LookForTextureFile(searchDir, fMaterial.bump_texname);
            const auto texFile = LookForTextureFile(searchDir, fMaterial.diffuse_texname);

            if (!bumpFile.has_value())
            {
                STAR_THROW("Unable to find corresponding bump file for material with bump name: " +
                           fMaterial.bump_texname);
            }
            if (!texFile.has_value())
            {
                STAR_THROW("Unable to find coresponding texture file for material with texture name: " +
                           fMaterial.diffuse_texname);
            }
            materials.emplace_back(std::make_unique<star::BumpMaterial>(
                bumpFile.value().string(), texFile.value().string(), glm::vec4(1.0), glm::vec4(1.0), glm::vec4(1.0),
                glm::vec4{fMaterial.diffuse[0], fMaterial.diffuse[1], fMaterial.diffuse[2], 1.0f},
                glm::vec4{fMaterial.specular[0], fMaterial.specular[1], fMaterial.specular[2], 1.0f},
                fMaterial.shininess));
        }
        else if (isTextureMaterial)
        {
            const auto texFile = LookForTextureFile(searchDir, fMaterial.diffuse_texname);
            if (!texFile.has_value())
            {
                STAR_THROW("Unable to find corresponding texture file for material with texture name: " +
                           fMaterial.diffuse_texname);
            }

            materials.emplace_back(std::make_unique<star::TextureMaterial>(
                texFile.value().string(), glm::vec4(1.0), glm::vec4(1.0), glm::vec4(1.0),
                glm::vec4{fMaterial.diffuse[0], fMaterial.diffuse[1], fMaterial.diffuse[2], 1.0f},
                glm::vec4{fMaterial.specular[0], fMaterial.specular[1], fMaterial.specular[2], 1.0f},
                fMaterial.shininess));
        }
        else
        {
            // fall back to vert color material
            materials.emplace_back(std::make_unique<star::VertColorMaterial>(
                glm::vec4(1.0), glm::vec4(1.0), glm::vec4(1.0),
                glm::vec4{fMaterial.diffuse[0], fMaterial.diffuse[1], fMaterial.diffuse[2], 1.0f},
                glm::vec4{fMaterial.specular[0], fMaterial.specular[1], fMaterial.specular[2], 1.0f},
                fMaterial.shininess));
        }
    }

    return materials;
}

std::vector<std::unique_ptr<star::IMaterialProvider>> star::BasicObject::MakeMaterialProviders(
    core::device::DeviceContext &context, const std::string &objFilePath,
    std::optional<std::filesystem::path> materialDir)
{
    (void)context;

    auto materials =
        materialDir.has_value() ? LoadMaterials(objFilePath, materialDir.value()) : LoadMaterials(objFilePath);

    std::vector<std::unique_ptr<star::IMaterialProvider>> providers;
    providers.reserve(materials.size());
    for (auto &material : materials)
    {
        providers.push_back(std::make_unique<star::MaterialProvider>(std::move(material)));
    }

    return providers;
}

star::BasicObject::BasicObject(std::string objFilePath,
                               std::vector<std::unique_ptr<star::IMaterialProvider>> materialProviders,
                               ShaderResolver &shaderResolver)
    : StarObject(std::move(materialProviders)), m_objFilePath(std::move(objFilePath))
{
    m_vertexShaderHandle = shaderResolver.resolve(Shader_Stage::vertex);
    m_fragmentShaderHandle = shaderResolver.resolve(Shader_Stage::fragment);
}

star::BasicObject::BasicObject(std::string objFilePath, const std::filesystem::path &materialDir,
                               std::vector<std::unique_ptr<star::IMaterialProvider>> materialProviders,
                               ShaderResolver &shaderResolver)
    : StarObject(std::move(materialProviders)), m_objFilePath(std::move(objFilePath))
{
    m_vertexShaderHandle = shaderResolver.resolve(Shader_Stage::vertex);
    m_fragmentShaderHandle = shaderResolver.resolve(Shader_Stage::fragment);
}

static std::pair<std::string, std::string> selectShaderPaths(
    const std::vector<std::unique_ptr<star::StarMaterial>> &materials)
{
    assert(!materials.empty() && "Mesh materials should always exist");

    bool isBumpyMaterial = false;
    bool isTextureMaterial = false;

    if (dynamic_cast<star::BumpMaterial *>(materials.front().get()) != nullptr)
    {
        isBumpyMaterial = true;
    }
    else if (dynamic_cast<star::TextureMaterial *>(materials.front().get()) != nullptr)
    {
        isTextureMaterial = true;
    }

    std::string vertShaderPath;
    std::string fragShaderPath;

    // Plain media-relative candidates: the shader compile worker resolves these
    // (probe as-is -> media-relative -> exe-relative) before compiling.
    if (isBumpyMaterial)
    {
        vertShaderPath = "shaders/bump.vert";
        fragShaderPath = "shaders/bump.frag";
    }
    else if (isTextureMaterial)
    {
        vertShaderPath = "shaders/default.vert";
        fragShaderPath = "shaders/default.frag";
    }
    else
    {
        vertShaderPath = "shaders/vertColor.vert";
        fragShaderPath = "shaders/vertColor.frag";
    }

    return {vertShaderPath, fragShaderPath};
}

star::ShaderResolver star::BasicObject::PrepareResolver(const std::string &objFilePath, core::CommandBus &bus)
{
    auto materials = LoadMaterials(objFilePath);
    auto [vertPath, fragPath] = selectShaderPaths(materials);
    return ShaderResolver::Builder{bus}
        .setShader(Shader_Stage::vertex, vertPath)
        .setShader(Shader_Stage::fragment, fragPath)
        .build();
}

star::ShaderResolver star::BasicObject::PrepareResolver(const std::string &objFilePath,
                                                        const std::filesystem::path &materialDir, core::CommandBus &bus)
{
    auto materials = LoadMaterials(objFilePath, materialDir);
    auto [vertPath, fragPath] = selectShaderPaths(materials);
    return ShaderResolver::Builder{bus}
        .setShader(Shader_Stage::vertex, vertPath)
        .setShader(Shader_Stage::fragment, fragPath)
        .build();
}

std::vector<star::StarMesh> star::BasicObject::loadMeshes(core::device::DeviceContext &context)
{
    auto parent = file_helpers::GetParentDirectory(m_objFilePath).value().string();

    std::cout << "Loading object file: " << m_objFilePath << std::endl;

    /* Load Object From File */
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    if (!tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, m_objFilePath.c_str(), parent.c_str(), true))
    {
        throw std::runtime_error(warn + err);
    }
    if (warn != "")
    {
        std::ostringstream oss;
        oss << "An error occurred while loading obj file" << std::endl;
        oss << "TinyObjLoaderMessage: " << warn << std::endl;
        oss << "Loading will contine..." << std::endl;
        star::core::logging::warning(oss.str());
    }

    size_t shapeCounter = 0;
    Handle loadMaterialTexture;
    std::unique_ptr<std::vector<Vertex>> verticies;
    std::unique_ptr<std::vector<uint32_t>> indicies;
    std::unique_ptr<std::vector<std::pair<unsigned int, unsigned int>>> sortedIds;
    std::vector<StarMesh> meshes;
    meshes.reserve(shapes.size());

    tinyobj::material_t *currMaterial = nullptr;
    std::unique_ptr<StarMaterial> objectMaterial;

    const auto graphicsQueueFamilyIndex =
        core::helper::GetEngineDefaultQueue(context.getEventBus(), context.getGraphicsManagers().queueManager,
                                            star::Queue_Type::Tgraphics)
            ->getParentQueueFamilyIndex();

    // need to scale object so that it fits on screen
    // combine all attributes into a single object
    int dIndex = 0;
    for (const auto &shape : shapes)
    {
        // tinyobj ensures three verticies per triangle  -- assuming unique vertices
        const std::vector<tinyobj::index_t> &indicies = shape.mesh.indices;
        std::vector<uint32_t> fullInd;
        fullInd.reserve(fullInd.size());
        std::vector<Vertex> vertices;
        vertices.reserve(shape.mesh.indices.size());

        for (size_t faceIndex = 0; faceIndex < shape.mesh.material_ids.size(); faceIndex++)
        {
            for (int i = 0; i < 3; i++)
            {
                dIndex = (3 * faceIndex) + i;
                auto newVertex = Vertex();
                newVertex.pos = glm::vec3{attrib.vertices[3 * indicies[dIndex].vertex_index + 0],
                                          attrib.vertices[3 * indicies[dIndex].vertex_index + 1],
                                          attrib.vertices[3 * indicies[dIndex].vertex_index + 2]};
                newVertex.color = glm::vec3{
                    attrib.colors[3 * indicies[dIndex].vertex_index + 0],
                    attrib.colors[3 * indicies[dIndex].vertex_index + 1],
                    attrib.colors[3 * indicies[dIndex].vertex_index + 2],
                };

                if (attrib.normals.size() > 0)
                {
                    newVertex.normal = {
                        attrib.normals[3 * indicies[dIndex].normal_index + 0],
                        attrib.normals[3 * indicies[dIndex].normal_index + 1],
                        attrib.normals[3 * indicies[dIndex].normal_index + 2],
                    };
                }

                newVertex.texCoord = {attrib.texcoords[2 * indicies[dIndex].texcoord_index + 0],
                                      1.0f - attrib.texcoords[2 * indicies[dIndex].texcoord_index + 1]};

                vertices.emplace_back(std::move(newVertex));
                fullInd.emplace_back(star::common::casts::size_t_to_unsigned_int(vertices.size() - 1));
            }
        }

        if (shape.mesh.material_ids.at(shapeCounter) != -1)
        {
            const Handle meshVertBuffer = ManagerRenderResource::addRequest(
                context.getDeviceID(),
                std::make_unique<TransferRequest::VertInfo<>>(graphicsQueueFamilyIndex, vertices));

            const Handle meshIndBuffer = ManagerRenderResource::addRequest(
                context.getDeviceID(),
                std::make_unique<TransferRequest::IndicesInfo>(graphicsQueueFamilyIndex, fullInd));

            // apply material from files to mesh -- will ignore passed values
            meshes.emplace_back(meshVertBuffer, meshIndBuffer, vertices, fullInd,
                                m_materialHandles.at(shape.mesh.material_ids[0]), false);
        }
        shapeCounter++;
    }

    if (materials.size() != meshes.size() || materials.size() != m_materialHandles.size())
    {
        STAR_THROW("All properties should match with the number of meshes contained in obj file");
    }

    return meshes;
}
