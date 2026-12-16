#pragma once

#include <star_common/Handle.hpp>

#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace star::service
{
/// @brief One library entry (pending or resolved) stored in a LibraryStore.
template <typename T>
concept LibraryEntry = std::movable<T> && requires(T &entry, const T &constEntry, star::Handle handle) {
    requires std::same_as<std::remove_cvref_t<decltype(entry.handle)>, star::Handle>;
    { entry.handle = handle } -> std::same_as<star::Handle &>;
    { constEntry.getDisplayName() } -> std::convertible_to<std::string_view>;
};

/// @brief A pending entry that can produce the resolved record for the same library entry.
template <typename Pending, typename Record>
concept PendingLibraryEntry = LibraryEntry<Pending> && LibraryEntry<Record> && requires(Pending &pending) {
    { pending.real() } -> std::same_as<Record>;
};

/// @brief Stable, handle-addressed storage for one scanned library.
template <LibraryEntry Record, typename Pending>
    requires PendingLibraryEntry<Pending, Record>
class LibraryStore
{
  public:
    using Cell = std::variant<Pending, Record>;

    /// @brief Half-open index range of matched entries.
    struct Range
    {
        std::size_t begin{0};
        std::size_t count{0};

        [[nodiscard]] bool empty() const noexcept
        {
            return count == 0;
        }

        [[nodiscard]] std::size_t size() const noexcept
        {
            return count;
        }
    };

    explicit LibraryStore(std::uint16_t handleType) : m_handleType(handleType)
    {
    }
    LibraryStore(const LibraryStore &) = delete;
    LibraryStore &operator=(const LibraryStore &) = delete;
    LibraryStore(LibraryStore &&) noexcept = default;
    LibraryStore &operator=(LibraryStore &&) noexcept = default;
    ~LibraryStore() = default;

    void reserve(const std::size_t count)
    {
        m_entries.reserve(count);
    }

    /// @brief Append a pending entry at the next position and hand out its handle.
    star::Handle add(Pending pending)
    {
        const star::Handle handle{.type = m_handleType, .id = static_cast<std::uint32_t>(m_entries.size())};
        pending.handle = handle;
        m_entries.emplace_back(std::in_place_type<Pending>, std::move(pending));
        return handle;
    }

    [[nodiscard]] std::size_t size() const noexcept
    {
        return m_entries.size();
    }

    /// @brief Swap the entry at @p index from pending to its resolved record if needed, and return the record.
    Record &resolveAt(const std::size_t index)
    {
        Cell &cell = m_entries[index];
        if (auto *pending = std::get_if<Pending>(&cell))
        {
            Record record = pending->real();
            cell.template emplace<Record>(std::move(record));
        }
        return std::get<Record>(cell);
    }

    /// @brief Resolved record at @p index; the caller must have resolved it first.
    [[nodiscard]] const Record &resolvedAt(const std::size_t index) const noexcept
    {
        const auto *record = std::get_if<Record>(&m_entries[index]);
        assert(record != nullptr && "LibraryStore entry must be resolved before access");
        return *record;
    }

    /// @brief Position of @p handle in the store, or nullopt when the handle is unknown or of another type.
    [[nodiscard]] std::optional<std::size_t> indexOf(const star::Handle &handle) const noexcept
    {
        if (handle.type != m_handleType || handle.id >= m_entries.size())
            return std::nullopt;

        const star::Handle &stored =
            std::visit([](const auto &entry) -> const star::Handle & { return entry.handle; }, m_entries[handle.id]);
        if (!(stored == handle))
            return std::nullopt;

        return static_cast<std::size_t>(handle.id);
    }

    /// @brief Resolve the entry for @p handle (swapping pending to record) and return it, or nullptr when unknown.
    [[nodiscard]] Record *resolveHandle(star::Handle handle)
    {
        const auto index = indexOf(handle);
        if (!index.has_value())
            return nullptr;
        return &resolveAt(*index);
    }

    [[nodiscard]] std::string_view displayNameAt(const std::size_t index) const
    {
        return std::visit([](const auto &entry) { return std::string_view{entry.getDisplayName()}; }, m_entries[index]);
    }

    /// @brief All entries with @p displayName; requires entries sorted by display name.
    [[nodiscard]] Range equalRange(std::string_view displayName) const
    {
        std::size_t low = 0;
        std::size_t high = m_entries.size();
        while (low < high)
        {
            const std::size_t mid = low + (high - low) / 2;
            if (displayNameAt(mid) < displayName)
                low = mid + 1;
            else
                high = mid;
        }
        const std::size_t first = low;

        high = m_entries.size();
        while (low < high)
        {
            const std::size_t mid = low + (high - low) / 2;
            if (displayNameAt(mid) <= displayName)
                low = mid + 1;
            else
                high = mid;
        }

        return Range{.begin = first, .count = low - first};
    }

    /// @brief Raw variant cell (pending or resolved) at @p index.
    [[nodiscard]] const Cell &cellAt(const std::size_t index) const noexcept
    {
        return m_entries[index];
    }

  private:
    std::uint16_t m_handleType{0};
    std::vector<Cell> m_entries;
};
} // namespace star::service
