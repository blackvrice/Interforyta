#include <graphics-ui/core/unified_dialog.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace graphics_ui::core {
namespace {

std::string toLowerCopy(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

bool endsWithInsensitive(std::string_view value, std::string_view suffix) {
    if (suffix.size() > value.size()) return false;
    const std::string tail = toLowerCopy(value.substr(value.size() - suffix.size()));
    return tail == toLowerCopy(suffix);
}

bool isFileDialogKind(UnifiedDialogKind kind) noexcept {
    return kind == UnifiedDialogKind::open_file ||
           kind == UnifiedDialogKind::open_multiple_files ||
           kind == UnifiedDialogKind::save_file ||
           kind == UnifiedDialogKind::select_folder;
}

FileDialogKind toFileDialogKind(UnifiedDialogKind kind) noexcept {
    switch (kind) {
    case UnifiedDialogKind::open_multiple_files: return FileDialogKind::open_multiple_files;
    case UnifiedDialogKind::save_file: return FileDialogKind::save_file;
    case UnifiedDialogKind::select_folder: return FileDialogKind::select_folder;
    default: return FileDialogKind::open_file;
    }
}

} // namespace

void CustomFileBrowserModel::setCurrentDirectory(std::string directory) {
    if (!directory.empty()) {
        recordRecentPath(directory);
    }
    current_dir_ = std::move(directory);
    selected_paths_.clear();
}

void CustomFileBrowserModel::setEntries(std::vector<CustomFileBrowserEntry> entries) {
    entries_ = std::move(entries);
    selected_paths_.clear();
}

void CustomFileBrowserModel::setSearchQuery(std::string query) {
    search_query_ = std::move(query);
}

void CustomFileBrowserModel::setExtensionFilter(std::vector<std::string> extensions) {
    extension_filter_ = std::move(extensions);
}

void CustomFileBrowserModel::addFavorite(std::string path) {
    if (path.empty()) return;
    if (std::find(favorites_.begin(), favorites_.end(), path) == favorites_.end()) {
        favorites_.push_back(std::move(path));
    }
}

void CustomFileBrowserModel::recordRecentPath(std::string path, std::size_t max_recent) {
    if (path.empty() || max_recent == 0) return;
    recent_paths_.erase(std::remove(recent_paths_.begin(), recent_paths_.end(), path), recent_paths_.end());
    recent_paths_.insert(recent_paths_.begin(), std::move(path));
    if (recent_paths_.size() > max_recent) {
        recent_paths_.resize(max_recent);
    }
}

std::vector<CustomFileBrowserEntry> CustomFileBrowserModel::visibleEntries() const {
    const std::string query_lower = toLowerCopy(search_query_);
    std::vector<CustomFileBrowserEntry> out;
    out.reserve(entries_.size());
    for (const auto& entry : entries_) {
        if (!show_hidden_ && entry.is_hidden) {
            continue;
        }
        if (!query_lower.empty() && toLowerCopy(entry.name).find(query_lower) == std::string::npos) {
            continue;
        }
        if (!entry.is_directory && !extension_filter_.empty()) {
            const bool matched = std::any_of(
                extension_filter_.begin(), extension_filter_.end(),
                [&](const std::string& ext) { return endsWithInsensitive(entry.name, ext); });
            if (!matched) {
                continue;
            }
        }
        out.push_back(entry);
    }

    std::sort(out.begin(), out.end(), [&](const CustomFileBrowserEntry& a, const CustomFileBrowserEntry& b) {
        if (a.is_directory != b.is_directory) {
            return a.is_directory > b.is_directory;
        }
        switch (sort_key_) {
        case FileBrowserSortKey::name_desc:
            return toLowerCopy(a.name) > toLowerCopy(b.name);
        case FileBrowserSortKey::size_desc:
            return a.size_bytes > b.size_bytes;
        case FileBrowserSortKey::modified_desc:
            return a.modified_epoch_sec > b.modified_epoch_sec;
        case FileBrowserSortKey::name_asc:
        default:
            return toLowerCopy(a.name) < toLowerCopy(b.name);
        }
    });
    return out;
}

Result<void> CustomFileBrowserModel::selectIndex(std::size_t visible_index, bool additive) {
    const auto visible = visibleEntries();
    if (visible_index >= visible.size()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    const auto& item = visible[visible_index];
    if (!item.accessible) {
        return std::unexpected(ErrorCode::evaluation_failed);
    }
    if (!additive) {
        selected_paths_.clear();
    }
    if (std::find(selected_paths_.begin(), selected_paths_.end(), item.full_path) == selected_paths_.end()) {
        selected_paths_.push_back(item.full_path);
    }
    return {};
}

UnifiedDialogService::UnifiedDialogService(
    DialogCapabilities native_capabilities,
    std::shared_ptr<NativeFileDialogHost> native_file_host,
    CustomDialogExecutor custom_executor)
    : capabilities_(native_capabilities),
      native_file_host_(std::move(native_file_host)),
      custom_executor_(std::move(custom_executor)) {}

bool UnifiedDialogService::supportsNative(UnifiedDialogKind kind) const noexcept {
    switch (kind) {
    case UnifiedDialogKind::open_file:
    case UnifiedDialogKind::open_multiple_files:
        return capabilities_.native_open_file && static_cast<bool>(native_file_host_);
    case UnifiedDialogKind::save_file:
        return capabilities_.native_save_file && static_cast<bool>(native_file_host_);
    case UnifiedDialogKind::select_folder:
        return capabilities_.native_select_folder && static_cast<bool>(native_file_host_);
    case UnifiedDialogKind::message:
    case UnifiedDialogKind::confirmation:
    case UnifiedDialogKind::error:
        return capabilities_.native_message_box;
    case UnifiedDialogKind::color_picker:
        return capabilities_.native_color_picker;
    case UnifiedDialogKind::font_picker:
        return capabilities_.native_font_picker;
    default:
        return false;
    }
}

Result<DialogMode> UnifiedDialogService::resolveMode(
    UnifiedDialogKind kind,
    DialogMode requested_mode,
    DialogFallbackPolicy fallback_policy) const noexcept {
    if (requested_mode == DialogMode::custom_only) {
        return DialogMode::custom_only;
    }
    const bool native_ok = supportsNative(kind);
    if (native_ok) {
        return DialogMode::native_only;
    }
    if (requested_mode == DialogMode::native_only &&
        fallback_policy == DialogFallbackPolicy::fail_on_unsupported) {
        return std::unexpected(ErrorCode::evaluation_failed);
    }
    return DialogMode::custom_only;
}

void UnifiedDialogService::syncThemeContext(std::string theme_id, std::uint64_t theme_revision) {
    if (!theme_id.empty()) {
        theme_id_ = std::move(theme_id);
    }
    theme_revision_ = theme_revision;
}

Result<UnifiedDialogResponse> UnifiedDialogService::execute(const UnifiedDialogRequest& request) {
    auto mode_res = resolveMode(request.kind, request.mode, request.fallback_policy);
    if (!mode_res) {
        return std::unexpected(mode_res.error());
    }
    const DialogMode resolved = mode_res.value();

    if (resolved == DialogMode::native_only && isFileDialogKind(request.kind)) {
        NativeFileDialogSpec spec = request.file_spec;
        spec.kind = toFileDialogKind(request.kind);
        if (spec.title.empty()) {
            spec.title = request.title;
        }
        if (spec.owner_window_token == 0) {
            spec.owner_window_token = request.owner_window_token;
        }
        NativeFileDialogService file_service(native_file_host_);
        auto file_res = file_service.show(spec);
        if (!file_res) {
            return std::unexpected(file_res.error());
        }
        UnifiedDialogResponse resp{};
        resp.resolved_mode = DialogMode::native_only;
        resp.cancelled = (file_res.value().status == NativeFileDialogStatus::cancelled);
        resp.accepted = !resp.cancelled;
        resp.paths = std::move(file_res.value().paths);
        return resp;
    }

    if (custom_executor_) {
        auto custom_res = custom_executor_(request, theme_id_, theme_revision_);
        if (!custom_res) {
            return std::unexpected(custom_res.error());
        }
        auto out = std::move(custom_res.value());
        out.resolved_mode = DialogMode::custom_only;
        out.inherited_theme_id = theme_id_;
        out.inherited_theme_revision = theme_revision_;
        return out;
    }

    // 기본 결정적 헤드리스 Custom 응답(초기값 보존 + 현재 테마 자동 상속).
    UnifiedDialogResponse fallback{};
    fallback.resolved_mode = DialogMode::custom_only;
    fallback.accepted = true;
    fallback.cancelled = false;
    fallback.text_value = request.initial_text;
    fallback.color_value = request.initial_color;
    fallback.font_value = request.initial_font;
    fallback.inherited_theme_id = theme_id_;
    fallback.inherited_theme_revision = theme_revision_;
    return fallback;
}

} // namespace graphics_ui::core
