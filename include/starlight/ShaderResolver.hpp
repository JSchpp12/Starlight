#pragma once

#include <Enums.hpp>
#include <star_common/Handle.hpp>

#include <absl/container/flat_hash_map.h>

#include <string>

namespace star
{
namespace core
{
class CommandBus;
}

class ShaderResolver
{
  public:
    class Builder
    {
      public:
        explicit Builder(core::CommandBus &bus) : m_bus(bus)
        {
        }

        Builder &setShader(Shader_Stage stage, std::string path)
        {
            m_paths[stage] = std::move(path);
            return *this;
        }

        ShaderResolver build();

      private:
        core::CommandBus &m_bus;
        absl::flat_hash_map<Shader_Stage, std::string> m_paths;
    };

    ShaderResolver() = default;

    explicit ShaderResolver(absl::flat_hash_map<Shader_Stage, Handle> handles) : m_handles(std::move(handles))
    {
    }

    Handle resolve(Shader_Stage stage) const;

  private:
    absl::flat_hash_map<Shader_Stage, Handle> m_handles;
};

} // namespace star