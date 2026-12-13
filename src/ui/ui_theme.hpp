#pragma once

// 毛玻璃主题引擎：扫描 themes/ 背景图、WIC 解码、生成模糊副本、提供玻璃配色与绘制。
// 菜单窗口由 app.cpp 调用这里的接口完成绘制，Lua 页签会自动继承同一套外观。

#include <d3d11.h>

#include <imgui.h>

#include <string>
#include <vector>

namespace ui_theme {

enum class FillMode { Cover = 0, Contain = 1, Stretch = 2 };
enum class Tone { Light = 0, Dark = 1 };

struct Entry {
    std::string name;    // UTF-8 文件名，空表示「无背景」
    std::wstring path;   // 绝对路径，空表示「无背景」
};

struct Settings {
    std::string theme;       // 当前背景文件名，空 = 无背景
    int fill = 0;            // 0 铺满 1 完整 2 拉伸
    int tone = 0;            // 0 浅色玻璃 1 深色玻璃
    int blur = 2;            // 0..3 毛玻璃强度
    float background = 84.f; // 背景图不透明度 0..100
    float card = 40.f;       // 卡片不透明度 0..100
    float window = 94.f;     // 整体不透明度 0..100
    float radius = 14.f;     // 圆角 4..24
    float accent_r = 255.f;
    float accent_g = 176.f;
    float accent_b = 71.f;
};

bool initialize(ID3D11Device* device);
void shutdown();

const std::vector<Entry>& entries();
int selected_index();
bool select(int index);
bool next();
int scan();

Settings& settings();
bool commit(bool save_now);
bool reset();

const std::wstring& folder();
bool open_folder();

bool has_image();
ImTextureID image();
ImTextureID frosted();

void apply_style(ImGuiStyle& style);
void refresh_style();

ImVec4 accent(float alpha = 1.0f);
ImVec4 text_color();
ImVec4 muted_color();
ImVec4 card_color();
ImVec4 border_color();
ImVec4 panel_color();

bool draw_background(ImDrawList* draw_list, const ImVec2& min, const ImVec2& max, float rounding);

} // namespace ui_theme
