#include "ui_theme.hpp"

#include "logger.hpp"

#include <objbase.h>
#include <shellapi.h>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace {

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

ComPtr<ID3D11Device> g_device;
ComPtr<IWICImagingFactory> g_wic;
bool g_com_initialized = false;

std::vector<ui_theme::Entry> g_entries;
ui_theme::Settings g_settings;
std::string g_loaded_theme;
int g_loaded_blur = -1;

ComPtr<ID3D11ShaderResourceView> g_sharp;
ComPtr<ID3D11ShaderResourceView> g_frosted;
int g_image_width = 0;
int g_image_height = 0;

std::vector<std::uint8_t> g_base_pixels;  // 小尺寸原图，用于重建模糊副本
int g_base_width = 0;
int g_base_height = 0;

std::wstring g_root;         // %LOCALAPPDATA%\gta6master
std::wstring g_folder;       // root\themes
std::wstring g_extra_folder; // 模块所在目录\themes
std::wstring g_config_path;  // root\ui_theme.ini

struct Bitmap {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels; // RGBA 8bit
};

std::string to_utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, result.data(), size, nullptr, nullptr);
    result.resize(static_cast<std::size_t>(size - 1));
    return result;
}

std::wstring module_directory() {
    HMODULE module{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&module_directory), &module);
    if (!module) return {};
    std::wstring path(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    while (length == path.size()) {
        path.resize(path.size() * 2);
        length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    }
    if (!length) return {};
    path.resize(length);
    const auto slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
}

std::wstring local_appdata() {
    DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (!size || size > 32768) return {};
    std::wstring value(size, L'\0');
    size = GetEnvironmentVariableW(L"LOCALAPPDATA", value.data(), size);
    if (!size) return {};
    value.resize(size);
    return value;
}

bool ensure_directory(const std::wstring& path) {
    if (path.empty()) return false;
    const auto result = CreateDirectoryW(path.c_str(), nullptr);
    return result != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool supported_image(const fs::path& path) {
    const std::string extension = lowercase(path.extension().string());
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
        extension == ".bmp" || extension == ".webp";
}

bool light_tone() {
    return g_settings.tone == static_cast<int>(ui_theme::Tone::Light);
}

float clampf(float value, float minimum, float maximum) {
    if (!std::isfinite(value)) return minimum;
    return std::clamp(value, minimum, maximum);
}

void clamp_settings() {
    auto& settings = g_settings;
    settings.fill = std::clamp(settings.fill, 0, 2);
    settings.tone = std::clamp(settings.tone, 0, 1);
    settings.blur = std::clamp(settings.blur, 0, 3);
    settings.background = clampf(settings.background, 0.f, 100.f);
    settings.card = clampf(settings.card, 0.f, 100.f);
    settings.window = clampf(settings.window, 0.f, 100.f);
    settings.radius = clampf(settings.radius, 4.f, 24.f);
    settings.accent_r = clampf(settings.accent_r, 0.f, 255.f);
    settings.accent_g = clampf(settings.accent_g, 0.f, 255.f);
    settings.accent_b = clampf(settings.accent_b, 0.f, 255.f);
}

bool init_com() {
    const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(result)) {
        g_com_initialized = true;
        return true;
    }
    return result == RPC_E_CHANGED_MODE;
}

bool decode_image(const std::wstring& path, int maximum_width, Bitmap& bitmap) {
    if (!g_wic) return false;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf()))) {
        return false;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return false;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(g_wic->CreateFormatConverter(converter.GetAddressOf()))) return false;
    if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
            nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }

    UINT width = 0;
    UINT height = 0;
    if (FAILED(converter->GetSize(&width, &height)) || width == 0 || height == 0) return false;

    ComPtr<IWICBitmapSource> source = converter;
    if (maximum_width > 0 && static_cast<int>(width) > maximum_width) {
        const UINT target_width = static_cast<UINT>(maximum_width);
        const UINT target_height = std::max<UINT>(1, static_cast<UINT>(
            static_cast<double>(height) * static_cast<double>(target_width) / static_cast<double>(width)));
        ComPtr<IWICBitmapScaler> scaler;
        if (SUCCEEDED(g_wic->CreateBitmapScaler(scaler.GetAddressOf())) &&
            SUCCEEDED(scaler->Initialize(converter.Get(), target_width, target_height, WICBitmapInterpolationModeFant))) {
            source = scaler;
            width = target_width;
            height = target_height;
        }
    }

    const UINT stride = width * 4;
    bitmap.pixels.assign(static_cast<std::size_t>(stride) * height, 0);
    if (FAILED(source->CopyPixels(nullptr, stride, static_cast<UINT>(bitmap.pixels.size()), bitmap.pixels.data()))) {
        bitmap.pixels.clear();
        return false;
    }
    bitmap.width = static_cast<int>(width);
    bitmap.height = static_cast<int>(height);
    return true;
}

ComPtr<ID3D11ShaderResourceView> upload_bitmap(const Bitmap& bitmap) {
    if (!g_device || bitmap.width <= 0 || bitmap.height <= 0 || bitmap.pixels.empty()) return {};
    D3D11_TEXTURE2D_DESC description{};
    description.Width = static_cast<UINT>(bitmap.width);
    description.Height = static_cast<UINT>(bitmap.height);
    description.MipLevels = 1;
    description.ArraySize = 1;
    description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_IMMUTABLE;
    description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = bitmap.pixels.data();
    data.SysMemPitch = static_cast<UINT>(bitmap.width) * 4;
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(g_device->CreateTexture2D(&description, &data, texture.GetAddressOf()))) return {};
    D3D11_SHADER_RESOURCE_VIEW_DESC view_description{};
    view_description.Format = description.Format;
    view_description.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view_description.Texture2D.MipLevels = 1;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(g_device->CreateShaderResourceView(texture.Get(), &view_description, view.GetAddressOf()))) return {};
    return view;
}

// 盒式平均缩放到目标宽度，结果作为模糊基底，避免每改一次模糊强度就重新解码大图。
void downscale_box(const Bitmap& source, int target_width, Bitmap& output) {
    if (source.width <= 0 || source.height <= 0 || target_width <= 0) return;
    const int width = std::min(target_width, source.width);
    const int height = std::max(1, static_cast<int>(std::round(
        static_cast<double>(source.height) * static_cast<double>(width) / static_cast<double>(source.width))));
    output.width = width;
    output.height = height;
    output.pixels.assign(static_cast<std::size_t>(width) * height * 4, 0);
    for (int y = 0; y < height; ++y) {
        const int y0 = static_cast<int>(static_cast<double>(y) * source.height / height);
        const int y1 = std::max(y0 + 1, static_cast<int>(static_cast<double>(y + 1) * source.height / height));
        for (int x = 0; x < width; ++x) {
            const int x0 = static_cast<int>(static_cast<double>(x) * source.width / width);
            const int x1 = std::max(x0 + 1, static_cast<int>(static_cast<double>(x + 1) * source.width / width));
            unsigned total[4] = {0, 0, 0, 0};
            unsigned count = 0;
            for (int sy = y0; sy < y1; ++sy) {
                const std::uint8_t* row = source.pixels.data() +
                    (static_cast<std::size_t>(sy) * source.width + x0) * 4;
                for (int sx = x0; sx < x1; ++sx) {
                    for (int channel = 0; channel < 4; ++channel) total[channel] += row[channel];
                    row += 4;
                    ++count;
                }
            }
            if (!count) continue;
            std::uint8_t* target = output.pixels.data() + (static_cast<std::size_t>(y) * width + x) * 4;
            for (int channel = 0; channel < 4; ++channel) {
                target[channel] = static_cast<std::uint8_t>(total[channel] / count);
            }
        }
    }
}

void blur_horizontal(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
    int width, int height, int radius) {
    std::vector<int> prefix(static_cast<std::size_t>(width + 1) * 4, 0);
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* row = input.data() + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < 4; ++x) prefix[x] = 0;
        for (int x = 0; x < width; ++x) {
            for (int channel = 0; channel < 4; ++channel) {
                prefix[static_cast<std::size_t>(x + 1) * 4 + channel] =
                    prefix[static_cast<std::size_t>(x) * 4 + channel] + row[static_cast<std::size_t>(x) * 4 + channel];
            }
        }
        std::uint8_t* target = output.data() + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < width; ++x) {
            const int x0 = std::max(0, x - radius);
            const int x1 = std::min(width - 1, x + radius);
            const int count = x1 - x0 + 1;
            for (int channel = 0; channel < 4; ++channel) {
                const int sum = prefix[static_cast<std::size_t>(x1 + 1) * 4 + channel] -
                    prefix[static_cast<std::size_t>(x0) * 4 + channel];
                target[static_cast<std::size_t>(x) * 4 + channel] =
                    static_cast<std::uint8_t>(std::clamp(sum / count, 0, 255));
            }
        }
    }
}

void blur_vertical(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output,
    int width, int height, int radius) {
    std::vector<int> prefix(static_cast<std::size_t>(height + 1) * 4, 0);
    for (int x = 0; x < width; ++x) {
        for (int channel = 0; channel < 4; ++channel) prefix[channel] = 0;
        for (int y = 0; y < height; ++y) {
            for (int channel = 0; channel < 4; ++channel) {
                prefix[static_cast<std::size_t>(y + 1) * 4 + channel] =
                    prefix[static_cast<std::size_t>(y) * 4 + channel] +
                    input[(static_cast<std::size_t>(y) * width + x) * 4 + channel];
            }
        }
        for (int y = 0; y < height; ++y) {
            const int y0 = std::max(0, y - radius);
            const int y1 = std::min(height - 1, y + radius);
            const int count = y1 - y0 + 1;
            for (int channel = 0; channel < 4; ++channel) {
                const int sum = prefix[static_cast<std::size_t>(y1 + 1) * 4 + channel] -
                    prefix[static_cast<std::size_t>(y0) * 4 + channel];
                output[(static_cast<std::size_t>(y) * width + x) * 4 + channel] =
                    static_cast<std::uint8_t>(std::clamp(sum / count, 0, 255));
            }
        }
    }
}

int blur_radius_for_level(int level) {
    switch (std::clamp(level, 0, 3)) {
    case 1: return 5;
    case 2: return 9;
    case 3: return 15;
    default: return 0;
    }
}

void rebuild_frosted() {
    g_frosted.Reset();
    if (g_base_pixels.empty() || g_base_width <= 0 || g_base_height <= 0) return;
    Bitmap blurred;
    blurred.width = g_base_width;
    blurred.height = g_base_height;
    blurred.pixels = g_base_pixels;
    const int radius = blur_radius_for_level(g_settings.blur);
    if (radius > 0) {
        std::vector<std::uint8_t> scratch(blurred.pixels.size());
        for (int pass = 0; pass < 2; ++pass) {
            blur_horizontal(blurred.pixels, scratch, g_base_width, g_base_height, radius);
            blur_vertical(scratch, blurred.pixels, g_base_width, g_base_height, radius);
        }
    }
    g_frosted = upload_bitmap(blurred);
    g_loaded_blur = g_settings.blur;
}

void clear_image() {
    g_sharp.Reset();
    g_frosted.Reset();
    g_base_pixels.clear();
    g_base_width = 0;
    g_base_height = 0;
    g_image_width = 0;
    g_image_height = 0;
    g_loaded_theme.clear();
    g_loaded_blur = -1;
}

bool load_theme(const std::string& name) {
    if (name.empty()) {
        clear_image();
        return true;
    }
    const auto found = std::find_if(g_entries.begin(), g_entries.end(), [&](const auto& entry) {
        return entry.name == name && !entry.path.empty();
    });
    if (found == g_entries.end()) return false;

    Bitmap decoded;
    if (!decode_image(found->path, 2560, decoded)) {
        gta6master_log::write("UI theme: failed to decode " + name);
        return false;
    }
    Bitmap thumb;
    downscale_box(decoded, 360, thumb);
    g_sharp = upload_bitmap(decoded);
    if (!g_sharp) {
        gta6master_log::write("UI theme: failed to upload texture for " + name);
        return false;
    }
    g_image_width = decoded.width;
    g_image_height = decoded.height;
    g_base_pixels = std::move(thumb.pixels);
    g_base_width = thumb.width;
    g_base_height = thumb.height;
    g_loaded_theme = name;
    g_loaded_blur = -1;
    rebuild_frosted();
    gta6master_log::write("UI theme: loaded " + name + " (" + std::to_string(g_image_width) + "x" +
        std::to_string(g_image_height) + ").");
    return true;
}

void collect_images(const std::wstring& directory, std::vector<ui_theme::Entry>& output, std::set<std::string>& seen) {
    if (directory.empty()) return;
    std::error_code error;
    fs::directory_iterator iterator(directory, fs::directory_options::skip_permission_denied, error);
    if (error) return;
    for (; iterator != fs::directory_iterator(); iterator.increment(error)) {
        if (error) break;
        std::error_code entry_error;
        if (!iterator->is_regular_file(entry_error) || entry_error) continue;
        const fs::path& path = iterator->path();
        if (!supported_image(path)) continue;
        const std::string name = to_utf8(path.filename().wstring());
        const std::string key = lowercase(name);
        if (!seen.insert(key).second) continue;
        output.push_back({name, path.wstring()});
    }
}

void rebuild_entries() {
    g_entries.clear();
    g_entries.push_back({std::string{}, std::wstring{}});
    std::set<std::string> seen;
    collect_images(g_folder, g_entries, seen);
    collect_images(g_extra_folder, g_entries, seen);
    std::sort(g_entries.begin() + 1, g_entries.end(), [](const auto& left, const auto& right) {
        return lowercase(left.name) < lowercase(right.name);
    });
}

bool save_settings() {
    if (g_config_path.empty()) return false;
    std::ofstream file(fs::path(g_config_path), std::ios::binary | std::ios::trunc);
    if (!file) return false;
    const auto& s = g_settings;
    file << "theme=" << s.theme << "\n";
    file << "fill=" << s.fill << "\n";
    file << "tone=" << s.tone << "\n";
    file << "blur=" << s.blur << "\n";
    file << "background=" << std::lround(s.background) << "\n";
    file << "card=" << std::lround(s.card) << "\n";
    file << "window=" << std::lround(s.window) << "\n";
    file << "radius=" << std::lround(s.radius) << "\n";
    file << "accent=" << std::lround(s.accent_r) << "," << std::lround(s.accent_g) << ","
         << std::lround(s.accent_b) << "\n";
    return static_cast<bool>(file);
}

void load_settings() {
    if (g_config_path.empty()) return;
    std::ifstream file(fs::path(g_config_path), std::ios::binary);
    if (!file) return;
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto separator = line.find('=');
        if (separator == std::string::npos) continue;
        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        try {
            if (key == "theme") g_settings.theme = value;
            else if (key == "fill") g_settings.fill = std::stoi(value);
            else if (key == "tone") g_settings.tone = std::stoi(value);
            else if (key == "blur") g_settings.blur = std::stoi(value);
            else if (key == "background") g_settings.background = static_cast<float>(std::stof(value));
            else if (key == "card") g_settings.card = static_cast<float>(std::stof(value));
            else if (key == "window") g_settings.window = static_cast<float>(std::stof(value));
            else if (key == "radius") g_settings.radius = static_cast<float>(std::stof(value));
            else if (key == "accent") {
                const auto first = value.find(',');
                const auto second = value.find(',', first == std::string::npos ? 0 : first + 1);
                if (first != std::string::npos && second != std::string::npos) {
                    g_settings.accent_r = static_cast<float>(std::stof(value.substr(0, first)));
                    g_settings.accent_g = static_cast<float>(std::stof(value.substr(first + 1, second - first - 1)));
                    g_settings.accent_b = static_cast<float>(std::stof(value.substr(second + 1)));
                }
            }
        } catch (...) {
            // 配置损坏时保留默认值。
        }
    }
    clamp_settings();
}

ImU32 color_u32(const ImVec4& color) {
    return ImGui::GetColorU32(color);
}

// 计算背景图在目标矩形里的 UV 与绘制矩形（铺满裁切 / 完整显示 / 拉伸）。
void compute_placement(float target_width, float target_height, float& draw_width, float& draw_height,
    ImVec2& uv0, ImVec2& uv1) {
    uv0 = ImVec2(0.0f, 0.0f);
    uv1 = ImVec2(1.0f, 1.0f);
    if (g_image_width <= 0 || g_image_height <= 0) {
        draw_width = target_width;
        draw_height = target_height;
        return;
    }
    const float image_aspect = static_cast<float>(g_image_width) / static_cast<float>(g_image_height);
    const float target_aspect = target_width / std::max(1.0f, target_height);
    switch (static_cast<ui_theme::FillMode>(std::clamp(g_settings.fill, 0, 2))) {
    case ui_theme::FillMode::Stretch:
        draw_width = target_width;
        draw_height = target_height;
        break;
    case ui_theme::FillMode::Contain: {
        const float scale = std::min(target_width / static_cast<float>(g_image_width),
            target_height / static_cast<float>(g_image_height));
        draw_width = static_cast<float>(g_image_width) * scale;
        draw_height = static_cast<float>(g_image_height) * scale;
        break;
    }
    case ui_theme::FillMode::Cover:
    default:
        draw_width = target_width;
        draw_height = target_height;
        if (image_aspect > target_aspect) {
            const float visible = target_aspect / image_aspect; // 横向裁掉的比例
            uv0.x = (1.0f - visible) * 0.5f;
            uv1.x = 1.0f - uv0.x;
        } else {
            const float visible = image_aspect / target_aspect; // 纵向裁掉的比例
            uv0.y = (1.0f - visible) * 0.5f;
            uv1.y = 1.0f - uv0.y;
        }
        break;
    }
}

float surface_alpha() {
    return g_settings.window / 100.0f;
}

} // namespace

namespace ui_theme {

bool initialize(ID3D11Device* device) {
    if (!device) return false;
    g_device = device;
    if (!init_com()) return false;
    if (!g_wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                         IID_PPV_ARGS(g_wic.GetAddressOf())))) {
        gta6master_log::write("UI theme: WIC factory is unavailable.");
        return false;
    }

    g_root = local_appdata();
    if (!g_root.empty()) g_root += L"\\gta6master";
    ensure_directory(g_root);
    g_folder = g_root.empty() ? std::wstring{} : g_root + L"\\themes";
    ensure_directory(g_folder);
    g_config_path = g_root.empty() ? std::wstring{} : g_root + L"\\ui_theme.ini";
    const auto module = module_directory();
    if (!module.empty()) g_extra_folder = module + L"\\themes";

    load_settings();
    rebuild_entries();
    if (!g_settings.theme.empty() && !load_theme(g_settings.theme)) {
        g_settings.theme.clear();
        clear_image();
    }
    gta6master_log::write("UI theme: " + std::to_string(g_entries.size() - 1) +
        " background(s) scanned, active: " + (g_settings.theme.empty() ? std::string("none") : g_settings.theme));
    return true;
}

void shutdown() {
    g_sharp.Reset();
    g_frosted.Reset();
    g_base_pixels.clear();
    g_device.Reset();
    g_wic.Reset();
    if (g_com_initialized) {
        CoUninitialize();
        g_com_initialized = false;
    }
}

const std::vector<Entry>& entries() {
    return g_entries;
}

int selected_index() {
    if (g_settings.theme.empty()) return 0;
    for (std::size_t index = 1; index < g_entries.size(); ++index) {
        if (g_entries[index].name == g_settings.theme) return static_cast<int>(index);
    }
    return 0;
}

bool select(int index) {
    if (index < 0 || index >= static_cast<int>(g_entries.size())) return false;
    const std::string name = g_entries[static_cast<std::size_t>(index)].name;
    if (name == g_settings.theme) return true;
    const std::string previous = g_settings.theme;
    g_settings.theme = name;
    if (name.empty()) {
        clear_image();
    } else if (!load_theme(name)) {
        g_settings.theme = previous;
        return false;
    }
    save_settings();
    return true;
}

bool next() {
    if (g_entries.size() <= 1) return false;
    int index = selected_index() + 1;
    if (index >= static_cast<int>(g_entries.size())) index = 0;
    return select(index);
}

int scan() {
    const std::string current = g_settings.theme;
    rebuild_entries();
    const auto found = std::find_if(g_entries.begin(), g_entries.end(), [&](const auto& entry) {
        return entry.name == current;
    });
    if (!current.empty() && found == g_entries.end()) {
        g_settings.theme.clear();
        clear_image();
        save_settings();
    }
    return static_cast<int>(g_entries.size()) - 1;
}

Settings& settings() {
    return g_settings;
}

bool commit(bool save_now) {
    clamp_settings();
    const bool theme_changed = g_loaded_theme != g_settings.theme;
    if (theme_changed) {
        if (!g_settings.theme.empty() && !load_theme(g_settings.theme)) {
            // 图片读不出来时回退成无背景，避免每帧都重复解码。
            g_settings.theme.clear();
            clear_image();
            if (save_now) save_settings();
            return false;
        }
        if (g_settings.theme.empty()) clear_image();
    } else if (g_loaded_blur != g_settings.blur) {
        rebuild_frosted();
    }
    return save_now ? save_settings() : true;
}

bool reset() {
    g_settings = Settings{};
    clear_image();
    return save_settings();
}

const std::wstring& folder() {
    return g_folder;
}

bool open_folder() {
    if (g_folder.empty()) return false;
    ensure_directory(g_folder);
    return reinterpret_cast<std::intptr_t>(ShellExecuteW(nullptr, L"open", g_folder.c_str(),
        nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

bool has_image() {
    return g_sharp != nullptr;
}

ImTextureID image() {
    return static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(g_sharp.Get()));
}

ImTextureID frosted() {
    return static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(g_frosted.Get()));
}

namespace {
void apply_glass_colors(ImGuiStyle& style) {
    const bool light = light_tone();
    const ImVec4 accent_color = accent();
    auto& colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_ChildBg] = card_color();
    colors[ImGuiCol_PopupBg] = light ? ImVec4(0.97f, 0.98f, 1.0f, 0.97f) : ImVec4(0.07f, 0.08f, 0.11f, 0.97f);
    colors[ImGuiCol_Border] = border_color();
    colors[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_Text] = text_color();
    colors[ImGuiCol_TextDisabled] = muted_color();
    colors[ImGuiCol_FrameBg] = light ? ImVec4(1, 1, 1, 0.42f * surface_alpha()) : ImVec4(1, 1, 1, 0.10f * surface_alpha());
    colors[ImGuiCol_FrameBgHovered] = light ? ImVec4(1, 1, 1, 0.56f * surface_alpha()) : ImVec4(1, 1, 1, 0.16f * surface_alpha());
    colors[ImGuiCol_FrameBgActive] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.34f * surface_alpha());
    colors[ImGuiCol_TitleBg] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_ScrollbarBg] = light ? ImVec4(1, 1, 1, 0.14f) : ImVec4(1, 1, 1, 0.06f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.45f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.65f);
    colors[ImGuiCol_ScrollbarGrabActive] = accent_color;
    colors[ImGuiCol_CheckMark] = accent_color;
    colors[ImGuiCol_SliderGrab] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.65f);
    colors[ImGuiCol_SliderGrabActive] = accent_color;
    colors[ImGuiCol_Button] = light ? ImVec4(1, 1, 1, 0.40f * surface_alpha()) : ImVec4(1, 1, 1, 0.12f * surface_alpha());
    colors[ImGuiCol_ButtonHovered] = light ? ImVec4(1, 1, 1, 0.58f * surface_alpha()) : ImVec4(1, 1, 1, 0.20f * surface_alpha());
    colors[ImGuiCol_ButtonActive] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.50f * surface_alpha());
    colors[ImGuiCol_Header] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.22f * surface_alpha());
    colors[ImGuiCol_HeaderHovered] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.32f * surface_alpha());
    colors[ImGuiCol_HeaderActive] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.42f * surface_alpha());
    colors[ImGuiCol_Separator] = light ? ImVec4(0.10f, 0.12f, 0.18f, 0.16f) : ImVec4(1, 1, 1, 0.14f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.45f);
    colors[ImGuiCol_SeparatorActive] = accent_color;
    colors[ImGuiCol_Tab] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_TabHovered] = light ? ImVec4(1, 1, 1, 0.46f) : ImVec4(1, 1, 1, 0.14f);
    colors[ImGuiCol_TabSelected] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.34f);
    colors[ImGuiCol_TabSelectedOverline] = accent_color;
    colors[ImGuiCol_TabDimmed] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_TabDimmedSelected] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.22f);
    colors[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.55f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.30f);
    colors[ImGuiCol_PlotLines] = accent_color;
    colors[ImGuiCol_PlotLinesHovered] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.85f);
    colors[ImGuiCol_TableHeaderBg] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.18f);
    colors[ImGuiCol_TableBorderStrong] = border_color();
    colors[ImGuiCol_TableBorderLight] = light ? ImVec4(1, 1, 1, 0.35f) : ImVec4(1, 1, 1, 0.14f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.30f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(accent_color.x, accent_color.y, accent_color.z, 0.55f);
    colors[ImGuiCol_ResizeGripActive] = accent_color;
}
} // namespace

void apply_style(ImGuiStyle& style) {
    style.WindowRounding = 0.0f;
    style.ChildRounding = 10.0f;
    style.FrameRounding = 7.0f;
    style.GrabRounding = 7.0f;
    style.TabRounding = 10.0f;
    style.PopupRounding = 10.0f;
    style.ScrollbarRounding = 8.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.TabBarBorderSize = 0.0f;
    style.TabBarOverlineSize = 0.0f;
    style.SeparatorTextBorderSize = 1.0f;

    apply_glass_colors(style);
}

void refresh_style() {
    apply_glass_colors(ImGui::GetStyle());
}

ImVec4 accent(float alpha_value) {
    return ImVec4(g_settings.accent_r / 255.0f, g_settings.accent_g / 255.0f,
        g_settings.accent_b / 255.0f, std::clamp(alpha_value, 0.0f, 1.0f));
}

ImVec4 text_color() {
    return light_tone() ? ImVec4(0.10f, 0.11f, 0.16f, 0.96f)
                                          : ImVec4(0.94f, 0.95f, 0.99f, 0.96f);
}

ImVec4 muted_color() {
    return light_tone() ? ImVec4(0.32f, 0.35f, 0.42f, 0.86f)
                                          : ImVec4(0.68f, 0.71f, 0.78f, 0.88f);
}

ImVec4 card_color() {
    const float alpha_value = (0.34f * g_settings.card / 100.0f) * surface_alpha();
    return light_tone() ? ImVec4(1, 1, 1, alpha_value)
                                          : ImVec4(1, 1, 1, alpha_value * 0.55f);
}

ImVec4 border_color() {
    return light_tone() ? ImVec4(1, 1, 1, 0.58f * surface_alpha())
                                          : ImVec4(1, 1, 1, 0.22f * surface_alpha());
}

ImVec4 panel_color() {
    return light_tone() ? ImVec4(0.96f, 0.97f, 1.0f, 0.34f * surface_alpha())
                                          : ImVec4(0.09f, 0.10f, 0.14f, 0.42f * surface_alpha());
}

bool draw_background(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, float rounding) {
    if (!draw_list || !g_sharp || g_settings.background <= 0.0f) return false;
    const float width = std::max(1.0f, max.x - min.x);
    const float height = std::max(1.0f, max.y - min.y);
    const float alpha_value = (g_settings.background / 100.0f) * surface_alpha();
    if (alpha_value <= 0.0f) return false;

    float draw_width = 0;
    float draw_height = 0;
    ImVec2 uv0{};
    ImVec2 uv1{};
    compute_placement(width, height, draw_width, draw_height, uv0, uv1);
    const ImVec2 image_min(min.x + (width - draw_width) * 0.5f, min.y + (height - draw_height) * 0.5f);
    const ImVec2 image_max(image_min.x + draw_width, image_min.y + draw_height);

    // 清晰底图压一点透明度，模糊副本叠上去，形成毛玻璃的「透光不透视」质感。
    const ImVec4 sharp_tint(1, 1, 1, alpha_value * 0.42f);
    draw_list->AddImageRounded(image(), image_min, image_max, uv0, uv1,
        color_u32(sharp_tint), rounding, ImDrawFlags_RoundCornersAll);
    if (g_frosted) {
        const ImVec4 frost_tint(1, 1, 1, alpha_value * 0.78f);
        draw_list->AddImageRounded(frosted(), image_min, image_max, uv0, uv1,
            color_u32(frost_tint), rounding, ImDrawFlags_RoundCornersAll);
    }

    const ImVec4 scrim = light_tone()
        ? ImVec4(1.0f, 1.0f, 1.0f, 0.12f * surface_alpha())
        : ImVec4(0.03f, 0.04f, 0.06f, 0.30f * surface_alpha());
    draw_list->AddRectFilled(min, max, color_u32(scrim), rounding, ImDrawFlags_RoundCornersAll);

    const ImVec4 border = border_color();
    draw_list->AddRect(min, max, color_u32(border), rounding, ImDrawFlags_RoundCornersAll,
        std::max(1.0f, rounding * 0.08f));
    return true;
}

} // namespace ui_theme
