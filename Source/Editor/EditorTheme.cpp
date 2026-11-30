#include "EditorTheme.h"
#include <Atomic/Core/Context.h>
#include <Atomic/UI/SystemUI/SystemUI.h>

namespace Hell
{
void ApplyEditorTheme(Atomic::Context* context)
{
    ImGui::StyleColorsDark();
    ImGuiStyle& s=ImGui::GetStyle();
    s.WindowPadding=ImVec2(8,8);
    s.FramePadding=ImVec2(6,3);
    s.ItemSpacing=ImVec2(6,5);
    s.ItemInnerSpacing=ImVec2(5,4);
    s.IndentSpacing=14;
    s.WindowRounding=0;
    s.ChildRounding=0;
    s.FrameRounding=2;
    s.PopupRounding=3;
    s.TabRounding=2;
    s.ScrollbarRounding=2;
    s.GrabRounding=2;
    s.ScrollbarSize=12;
    s.WindowBorderSize=1;
    s.FrameBorderSize=0;
    s.DockingSeparatorSize=3;
    ImVec4* c=s.Colors;
    c[ImGuiCol_Text]=ImVec4(.86f,.86f,.86f,1);
    c[ImGuiCol_TextDisabled]=ImVec4(.52f,.52f,.52f,1);
    c[ImGuiCol_WindowBg]=ImVec4(.17f,.17f,.17f,1);
    c[ImGuiCol_ChildBg]=ImVec4(.15f,.15f,.15f,1);
    c[ImGuiCol_PopupBg]=ImVec4(.19f,.19f,.19f,1);
    c[ImGuiCol_Border]=ImVec4(.10f,.10f,.10f,1);
    c[ImGuiCol_FrameBg]=ImVec4(.12f,.12f,.12f,1);
    c[ImGuiCol_FrameBgHovered]=ImVec4(.25f,.25f,.25f,1);
    c[ImGuiCol_FrameBgActive]=ImVec4(.28f,.28f,.28f,1);
    c[ImGuiCol_TitleBg]=ImVec4(.13f,.13f,.13f,1);
    c[ImGuiCol_TitleBgActive]=ImVec4(.21f,.21f,.21f,1);
    c[ImGuiCol_MenuBarBg]=ImVec4(.13f,.13f,.13f,1);
    c[ImGuiCol_Button]=ImVec4(.25f,.25f,.25f,1);
    c[ImGuiCol_Tab]=ImVec4(.13f,.13f,.13f,1);
    c[ImGuiCol_TabActive]=ImVec4(.23f,.23f,.23f,1);
    c[ImGuiCol_TabUnfocused]=c[ImGuiCol_Tab];
    c[ImGuiCol_TabUnfocusedActive]=ImVec4(.20f,.20f,.20f,1);
    c[ImGuiCol_Separator]=ImVec4(.10f,.10f,.10f,1);
    c[ImGuiCol_DockingEmptyBg]=ImVec4(.12f,.12f,.12f,1);
    if (ImFont* font=context->GetSubsystem<Atomic::SystemUI>()->AddFont("Fonts/DejaVuSans.ttf",14.0f,nullptr))
        ImGui::GetIO().FontDefault=font;
}
}
