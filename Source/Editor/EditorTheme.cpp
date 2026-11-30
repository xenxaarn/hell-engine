#include "EditorTheme.h"
#include <Atomic/Core/Context.h>
#include <Atomic/UI/SystemUI/SystemUI.h>

namespace Hell
{
void ApplyEditorTheme(Atomic::Context* context)
{
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(12, 12);
    s.FramePadding = ImVec2(8, 5);
    s.ItemSpacing = ImVec2(8, 8);
    s.ItemInnerSpacing = ImVec2(6, 5);
    s.IndentSpacing = 16;
    s.WindowRounding = 6;
    s.FrameRounding = 4;
    s.PopupRounding = 6;
    s.TabRounding = 4;
    s.ScrollbarRounding = 6;
    s.GrabRounding = 3;
    s.ScrollbarSize = 12;
    s.WindowBorderSize = 1;
    s.FrameBorderSize = 0;
    s.DockingSeparatorSize = 5;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = ImVec4(0.88f, 0.91f, 0.94f, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.54f, 0.62f, 1);
    c[ImGuiCol_WindowBg] = ImVec4(0.065f, 0.075f, 0.09f, 1);
    c[ImGuiCol_ChildBg] = ImVec4(0.055f, 0.063f, 0.078f, 1);
    c[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.105f, 0.125f, 1);
    c[ImGuiCol_Border] = ImVec4(0.15f, 0.18f, 0.22f, 1);
    c[ImGuiCol_FrameBg] = ImVec4(0.105f, 0.125f, 0.15f, 1);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.14f, 0.18f, 0.21f, 1);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.14f, 0.23f, 0.26f, 1);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_WindowBg];
    c[ImGuiCol_TitleBgActive] = ImVec4(0.09f, 0.11f, 0.13f, 1);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.05f, 0.06f, 0.075f, 1);
    c[ImGuiCol_Button] = ImVec4(0.12f, 0.24f, 0.27f, 1);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.15f, 0.35f, 0.38f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.17f, 0.43f, 0.45f, 1);
    c[ImGuiCol_Header] = ImVec4(0.105f, 0.23f, 0.26f, 1);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.13f, 0.30f, 0.33f, 1);
    c[ImGuiCol_HeaderActive] = ImVec4(0.14f, 0.35f, 0.38f, 1);
    c[ImGuiCol_CheckMark] = ImVec4(0.32f, 0.80f, 0.72f, 1);
    c[ImGuiCol_SliderGrab] = c[ImGuiCol_CheckMark];
    c[ImGuiCol_Tab] = ImVec4(0.075f, 0.09f, 0.11f, 1);
    c[ImGuiCol_TabHovered] = c[ImGuiCol_HeaderHovered];
    c[ImGuiCol_TabActive] = ImVec4(0.12f, 0.23f, 0.26f, 1);
    c[ImGuiCol_TabUnfocused] = c[ImGuiCol_Tab];
    c[ImGuiCol_TabUnfocusedActive] = ImVec4(0.10f, 0.15f, 0.18f, 1);
    c[ImGuiCol_DockingPreview] = ImVec4(0.22f, 0.65f, 0.60f, 0.5f);
    c[ImGuiCol_DockingEmptyBg] = c[ImGuiCol_WindowBg];
    c[ImGuiCol_Separator] = c[ImGuiCol_Border];
    c[ImGuiCol_NavHighlight] = c[ImGuiCol_CheckMark];
    if (ImFont* font = context->GetSubsystem<Atomic::SystemUI>()->AddFont("Fonts/DejaVuSans.ttf", 15.0f, nullptr))
        ImGui::GetIO().FontDefault = font;
}
}
