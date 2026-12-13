#include "helpers/FileHelpers.hpp"

#include "core/Exceptions.hpp"
#include "logging/LoggingFactory.hpp"

#include <star_common/helper/PathHelpers.hpp>

#include <iostream>
#include <sstream>
#include <sys/stat.h>

namespace star::file_helpers
{
bool FileExists(std::string_view filePath)
{
    if (std::filesystem::exists(filePath))
    {
        if (std::filesystem::is_regular_file(filePath))
        {
            return true;
        }
    }
    return false;
}

std::vector<std::filesystem::path> FindFilesInDirectoryWithSameNameIgnoreFileType(const std::string &directoryPath,
                                                                                  const std::string &name)
{
    std::vector<std::filesystem::path> found;

    std::filesystem::path path = std::filesystem::path(directoryPath);
    std::filesystem::path target = std::filesystem::path(name);

    if (std::filesystem::exists(path) && std::filesystem::is_directory(path))
    {
        for (auto &&x : std::filesystem::directory_iterator(path))
        {
            std::filesystem::path xP = std::filesystem::path(x);

            if (xP.stem() == target.stem())
            {
                found.emplace_back(xP);
            }
        }
    }

    return found;
}

std::string ReadFile(const std::string &pathToFile, bool includeCarriageReturns)
{
    if (!FileExists(pathToFile))
    {
        std::ostringstream oss;
        oss << "Provided file for reading does not exist: " << pathToFile;
        STAR_THROW(oss.str());
    }

    std::string line, text;
    std::ifstream fileReader(pathToFile);

    while (std::getline(fileReader, line))
    {
        text += line + (includeCarriageReturns ? "\n" : "");
    }

    return (text);
}

std::string ReadFileBinary(const std::string &pathToFile)
{
    if (!FileExists(pathToFile))
    {
        std::ostringstream oss;
        oss << "Provided file for reading does not exist: " << pathToFile;
        STAR_THROW(oss.str());
    }

    std::ifstream file(pathToFile, std::ios::binary | std::ios::ate);

    if (!file.is_open())
    {
        std::ostringstream oss;
        oss << "Error: Could not open file " << pathToFile << std::endl;
        STAR_THROW(oss.str());
    }

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    std::vector<char> buffer(static_cast<size_t>(size));
    if (!file.read(buffer.data(), size))
    {
        std::ostringstream oss;
        oss << "Error: Could not read from file " << pathToFile << std::endl;
        core::logging::error(oss.str());
        return "";
    }

    return std::string(buffer.begin(), buffer.end());
}

std::string GetFileExtension(std::string_view pathToFile)
{
    std::filesystem::path path = std::filesystem::path(pathToFile);

    return path.extension().string();
}

std::string GetFullPath(const std::string &pathToFile)
{
    try
    {
        return std::filesystem::canonical(std::filesystem::path(pathToFile)).string();
    }
    catch (const std::runtime_error &e)
    {
        std::ostringstream oss;
        oss << "An error ocurred while compiling full path for file. The following message was provided: " << e.what();
        STAR_THROW(oss.str());
    }

    return "";
}

std::string GetFileNameWithoutExtension(const std::string &pathToFile)
{
    const auto path = std::filesystem::path(pathToFile);
    if (!path.has_filename())
    {
        STAR_THROW("No filename provided in path");
    }

    const std::string mainFileName = path.filename().string();
    auto posOfExt = mainFileName.find_last_of('.');
    return mainFileName.substr(0, posOfExt);
}

std::optional<std::filesystem::path> GetParentDirectory(const std::string &pathToFile)
{
    auto path = std::filesystem::path(pathToFile);
    if (!path.has_parent_path())
    {
        return std::nullopt;
    }
    else
    {
        return path.parent_path();
    }
}

star::Shader_Stage GetStageOfShader(std::string_view pathToFile)
{
    auto posOfExt = pathToFile.find_last_of('.');

    auto fileExt = pathToFile.substr(posOfExt);

    if (fileExt == ".vert")
    {
        return Shader_Stage::vertex;
    }
    else if (fileExt == ".frag")
    {
        return Shader_Stage::fragment;
    }

    STAR_THROW("Unsupported stage type for shader");
}

void CreateDirectoryIfDoesNotExist(const std::filesystem::path &pathToDirectory)
{
    try
    {
        std::filesystem::create_directories(pathToDirectory);
    }
    catch (const std::filesystem::filesystem_error &e)
    {
        std::ostringstream oss;
        oss << "Filesystem error: " << e.what();

        STAR_THROW(oss.str());
    }
}

const std::filesystem::path &GetExecutableDirectory()
{
    static const std::filesystem::path exeDirectory = star::common::paths::GetRuntimePath().parent_path();
    return exeDirectory;
}

std::filesystem::path GetMediaDirectory()
{
    return GetExecutableDirectory() / "media";
}
} // namespace star::file_helpers
