#include "core/logging/LoggingFactory.hpp"

#include "starlight/common/helpers/FileHelpers.hpp"
#include "starlight/core/logging/LoggerFileBackend.hpp"

#include <star_common/helper/PathHelpers.hpp>
#include <star_common/helper/StringHelpers.hpp>

#include <boost/log/core.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#include <boost/log/utility/setup/console.hpp>
#include <boost/log/utility/setup/file.hpp>

#include <chrono>
#include <filesystem>
#include <mutex>
#include <string_view>

namespace star::core::logging
{
namespace logging = boost::log;
namespace keywords = boost::log::keywords;

static void InitializeLogging(const std::string &)
{
    const auto runName = star::common::strings::GetStartTime() + "_pid" + star::common::strings::GetPID();
    const auto baseDir = star::common::paths::GetRuntimePath().parent_path() / runName;
    auto backend = boost::make_shared<LoggerFileBackend>(baseDir);
    auto sink = boost::make_shared<sinks::synchronous_sink<LoggerFileBackend>>(backend);
    logging::core::get()->add_sink(sink);

    auto consoleSink =
        logging::add_console_log(std::cout, keywords::format = "[%TimeStamp%] [%ThreadID%] [%Severity%]: %Message%");
#ifdef NDEBUG
    consoleSink->set_filter(logging::trivial::severity != logging::trivial::debug);
#endif
    boost::log::add_common_attributes();
}

void init(const std::string logName)
{
    static std::once_flag initializationFlag;
    std::call_once(initializationFlag, [&logName] { InitializeLogging(logName); });
}

boost::log::sources::severity_logger<boost::log::trivial::severity_level> &getLoggerForThread()
{
    thread_local boost::log::sources::severity_logger<boost::log::trivial::severity_level> logger;
    return logger;
}

void log_error_message(std::string_view message)
{
    log(LogLevel::error, message);
}

} // namespace star::core::logging