#include "starlight/ShaderResolver.hpp"

#include <starlight/command/shader/CreateShader.hpp>
#include <starlight/core/CommandBus.hpp>

#include <absl/container/flat_hash_map.h>

#include <cassert>

namespace star
{
Handle ShaderResolver::resolve(Shader_Stage stage) const
{
    assert(m_handles.contains(stage) && "ShaderResolver does not hold a handle for the requested stage");
    return m_handles.at(stage);
}

ShaderResolver ShaderResolver::Builder::build()
{
    absl::flat_hash_map<Shader_Stage, Handle> handles;
    for (const auto &[stage, path] : m_paths)
    {
        command::shader::CreateShader cmd;
        cmd.setStage(stage).setPath(path);
        m_bus.submit(cmd);
        handles[stage] = cmd.getReply().get();
    }

    return ShaderResolver(std::move(handles));
}
} // namespace star
