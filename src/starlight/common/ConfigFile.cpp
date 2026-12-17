#include "ConfigFile.hpp"

#include "common/ConfigReader.hpp"
#include "common/helpers/FileHelpers.hpp"
#include "core/Exceptions.hpp"
#include "logging/LoggingFactory.hpp"
#include "starlight/util/io/SearchPolicy.hpp"

#include <star_common/helper/CastHelpers.hpp>

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <system_error>

using json = nlohmann::json;

std::map<star::Config_Settings, std::string> star::ConfigFile::m_settings = {};

std::map<std::string, star::Config_Settings> star::ConfigFile::m_availableSettings = {
    std::pair<std::string, star::Config_Settings>("app_name", star::Config_Settings::app_name),
    std::pair<std::string, star::Config_Settings>("media_directory", star::Config_Settings::mediadirectory),
    std::pair<std::string, star::Config_Settings>("texture_filtering", star::Config_Settings::texture_filtering),
    std::pair<std::string, star::Config_Settings>("texture_anisotropy", star::Config_Settings::texture_anisotropy),
    std::pair<std::string, star::Config_Settings>("frames_in_flight", star::Config_Settings::frames_in_flight),
    std::make_pair("required_device_feature_gpu_index", star::Config_Settings::required_device_feature_gpu_index),
    std::make_pair("required_device_feature_shader_float64",
                   star::Config_Settings::required_device_feature_shader_float_64),
    std::make_pair("resolution_x", star::Config_Settings::resolution_x),
    std::make_pair("resolution_y", star::Config_Settings::resolution_y),
    std::make_pair("tmp_dir", star::Config_Settings::tmp_directory),
    std::make_pair("scene_file", star::Config_Settings::scene_file),
    std::make_pair("max_image_worker_count", star::Config_Settings::max_image_worker_count),
    std::make_pair("transfer_high_priority_queue_size", star::Config_Settings::transfer_high_priority_queue_size),
    std::make_pair("transfer_standard_priority_queue_size",
                   star::Config_Settings::transfer_standard_priority_queue_size),
    std::make_pair("transfer_standard_priority_worker_count",
                   star::Config_Settings::transfer_standard_priority_worker_count)};

void star::ConfigFile::load(const std::filesystem::path &configPath)
{
    // The requested location is authoritative: use it directly when it exists,
    // so a same-named file in another search location can never silently take
    // its place. Only when it is missing do the fallback probes (media
    // directory, then executable directory) run -- and then loudly.
    std::filesystem::path effectivePath = configPath;
    std::optional<star::io::IOError> resolutionError;

    std::error_code existsEc;
    if (!std::filesystem::exists(configPath, existsEc))
    {
        auto resolved = star::io::resolvePath(configPath, star::io::PathKind::file);
        if (resolved)
        {
            std::ostringstream oss;
            oss << "Config file '" << configPath.string() << "' was not found at the requested location; loading '"
                << resolved.value().string() << "' instead";
            core::logging::warning(oss.str());

            effectivePath = std::move(resolved.value());
        }
        else
        {
            // Keep the original candidate so the existing error reporting
            // fires, enriched with the attempted locations.
            resolutionError = std::move(resolved).error();
        }
    }

    auto raw = config::ConfigReader{}(effectivePath);
    if (!raw.has_value())
    {
        std::ostringstream oss;
        oss << "Provided config file was not found or could not be read: " << configPath.string() << std::endl;
        if (resolutionError.has_value())
        {
            oss << resolutionError->toString() << std::endl;
        }
        oss << "A default config file should have been created with the starlight app builder project" << std::endl;

        STAR_THROW(oss.str());
    }

    applyDefaults(raw.value());
}

void star::ConfigFile::load(const std::map<std::string, std::string> &rawValues)
{
    applyDefaults(rawValues);
}

void star::ConfigFile::applyDefaults(std::map<std::string, std::string> values)
{
    // The media directory is assumed to live next to the executable; this is
    // the single value used for the setting regardless of file contents.
    const auto effectiveMediaDir = file_helpers::GetMediaDirectory();

    for (auto &[jsonKey, configKey] : m_availableSettings)
    {
        if (auto it = values.find(jsonKey); it != values.end())
        {
            if (configKey == Config_Settings::mediadirectory)
            {
                // The media_directory value is always ignored in favor of the
                // exe-relative location; warn once when a differing value is
                // discarded so stale configs are visible.
                if (std::filesystem::path{it->second}.lexically_normal() != effectiveMediaDir.lexically_normal())
                {
                    std::ostringstream oss;
                    oss << "Ignoring config-provided media_directory '" << it->second
                        << "'; media assets are assumed to live next to the executable: " << effectiveMediaDir.string();
                    core::logging::warning(oss.str());
                }
                m_settings[configKey] = effectiveMediaDir.string();
            }
            else
            {
                m_settings[configKey] = it->second;
            }
            values.erase(it);
        }
        else
        {
            switch (configKey)
            {
            case Config_Settings::mediadirectory:
                m_settings[configKey] = effectiveMediaDir.string();
                break;
            case Config_Settings::texture_filtering:
                m_settings[configKey] = "linear";
                break;
            case Config_Settings::texture_anisotropy:
                m_settings[configKey] = "0";
                break;
            case Config_Settings::frames_in_flight:
                m_settings[configKey] = "2";
                break;
            case Config_Settings::tmp_directory: {
                const auto path = file_helpers::GetExecutableDirectory() / "tmp";
                m_settings[configKey] = path.string();

                if (!std::filesystem::exists(path))
                {
                    core::logging::info("Creating temporary data directory: " + path.string());
                    std::filesystem::create_directories(path);
                }
                break;
            }
            case Config_Settings::scene_file:
                m_settings[configKey] = "StarScene.json";
                break;
            case Config_Settings::max_image_worker_count:
                m_settings[configKey] = "2";
                break;
            case Config_Settings::resolution_x:
                m_settings[configKey] = "1920";
                break;
            case Config_Settings::resolution_y:
                m_settings[configKey] = "1080";
                break;
            case Config_Settings::app_name:
                m_settings[configKey] = "Starlight App";
                break;
            case Config_Settings::required_device_feature_gpu_index:
                m_settings[configKey] = "-1";
                break;
            case Config_Settings::required_device_feature_shader_float_64:
                m_settings[configKey] = "false";
                break;
            case Config_Settings::transfer_high_priority_queue_size:
                m_settings[configKey] = "low";
                break;
            case Config_Settings::transfer_standard_priority_queue_size:
                m_settings[configKey] = "low";
                break;
            case Config_Settings::transfer_standard_priority_worker_count:
                m_settings[configKey] = "0";
                break;
            default:
                STAR_THROW("Setting not found and has no available default: " + jsonKey);
            }
        }
    }
}

static std::string GetSettingName(star::Config_Settings setting)
{
    switch (setting)
    {
    case (star::Config_Settings::app_name):
        return "app_name";
    case (star::Config_Settings::frames_in_flight):
        return "frames_in_flight";
    case (star::Config_Settings::mediadirectory):
        return "media_directory";
    case (star::Config_Settings::required_device_feature_gpu_index):
        return "required_device_feature_gpu_index";
    case (star::Config_Settings::required_device_feature_shader_float_64):
        return "required_device_feature_shader_float64";
    case (star::Config_Settings::resolution_x):
        return "resolution_x";
    case (star::Config_Settings::resolution_y):
        return "resolution_y";
    case (star::Config_Settings::texture_anisotropy):
        return "texture_anisotropy";
    case (star::Config_Settings::texture_filtering):
        return "texture_filtering";
    case (star::Config_Settings::tmp_directory):
        return "tmp_directory";
    case (star::Config_Settings::scene_file):
        return "scene_file";
    case (star::Config_Settings::max_image_worker_count):
        return "max_image_worker_count";
    case (star::Config_Settings::transfer_high_priority_queue_size):
        return "transfer_high_priority_queue_size";
    case (star::Config_Settings::transfer_standard_priority_queue_size):
        return "transfer_standard_priority_queue_size";
    case (star::Config_Settings::transfer_standard_priority_worker_count):
        return "transfer_standard_priority_worker_count";
    default:
        return "UNKNOWN";
    }
}

std::string star::ConfigFile::getSetting(Config_Settings setting)
{
    auto it = m_settings.find(setting);
    if (it != m_settings.end())
    {
        return it->second;
    }

    std::ostringstream oss;
    oss << "Setting not found: " << GetSettingName(setting) << std::endl;
    STAR_THROW(oss.str());
}

static uint32_t parseUint32(std::string_view value)
{
    auto v = std::string(value);
    int parsed = std::stoi(v);
    if (parsed < 0)
    {
        return 0;
    }
    uint32_t result;
    if (!star::common::casts::SafeCast(parsed, result))
    {
        return 0;
    }
    return result;
}

static int parseInt(std::string_view value)
{
    return std::stoi(std::string(value));
}

static double parseDouble(std::string_view value)
{
    return std::stod(std::string(value));
}

static bool parseBool(std::string_view value)
{
    std::string lowered(value);
    std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lowered == "true" || lowered == "1")
    {
        return true;
    }
    if (lowered == "false" || lowered == "0")
    {
        return false;
    }

    throw std::invalid_argument("Unable to parse boolean value: " + std::string(value));
}

static void LogSettingFallback(const char *expectedType, star::Config_Settings setting, const std::string &rawValue,
                               const std::exception &ex, const std::string &defaultValue)
{
    std::ostringstream oss;
    oss << "Failed to parse config setting '" << GetSettingName(setting) << "'";
    if (!rawValue.empty())
    {
        oss << " with value '" << rawValue << "'";
    }
    oss << " as " << expectedType << " (" << ex.what() << "); using default value: " << defaultValue;
    star::core::logging::warning(oss.str());
}

uint32_t star::ConfigFile::getUint32(Config_Settings setting, uint32_t defaultVal)
{
    std::string rawValue;
    try
    {
        rawValue = getSetting(setting);
        return parseUint32(rawValue);
    }
    catch (const std::exception &ex)
    {
        LogSettingFallback("an unsigned integer", setting, rawValue, ex, std::to_string(defaultVal));
        return defaultVal;
    }
}

int star::ConfigFile::getInt(Config_Settings setting, int defaultVal)
{
    std::string rawValue;
    try
    {
        rawValue = getSetting(setting);
        return parseInt(rawValue);
    }
    catch (const std::exception &ex)
    {
        LogSettingFallback("an integer", setting, rawValue, ex, std::to_string(defaultVal));
        return defaultVal;
    }
}

double star::ConfigFile::getDouble(Config_Settings setting, double defaultVal)
{
    std::string rawValue;
    try
    {
        rawValue = getSetting(setting);
        return parseDouble(rawValue);
    }
    catch (const std::exception &ex)
    {
        LogSettingFallback("a number", setting, rawValue, ex, std::to_string(defaultVal));
        return defaultVal;
    }
}

bool star::ConfigFile::getBool(Config_Settings setting, bool defaultVal)
{
    std::string rawValue;
    try
    {
        rawValue = getSetting(setting);
        return parseBool(rawValue);
    }
    catch (const std::exception &ex)
    {
        LogSettingFallback("a boolean", setting, rawValue, ex, defaultVal ? "true" : "false");
        return defaultVal;
    }
}

std::string star::ConfigFile::getString(Config_Settings setting, std::string_view defaultVal)
{
    std::string rawValue;
    try
    {
        rawValue = getSetting(setting);
        return rawValue;
    }
    catch (const std::exception &ex)
    {
        LogSettingFallback("a string", setting, rawValue, ex, std::string(defaultVal));
        return std::string(defaultVal);
    }
}
