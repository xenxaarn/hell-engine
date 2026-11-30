//
// Copyright (c) 2017 the Atomic project.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
#include "../../Input/InputEvents.h"
#include "../../Input/Input.h"
#include "../../Core/CoreEvents.h"
#include "../../Core/Context.h"
#include "../../Core/Profiler.h"
#include "../../Engine/EngineEvents.h"
#include "../../Graphics/GraphicsEvents.h"
#include "../../Graphics/Graphics.h"
#include "../../Resource/ResourceCache.h"
#include "../../UI/SystemUI/SystemUI.h"
#include "../../UI/SystemUI/Console.h"
#include "../../UI/SystemUI/DebugHud.h"
#include <SDL.h>


using namespace std::placeholders;
namespace Atomic
{

SystemUI::SystemUI(Atomic::Context* context)
        : Object(context)
          , vertexBuffer_(context)
          , indexBuffer_(context)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.BackendPlatformName = "hell_sdl2";
    io.BackendRendererName = "hell_opengl";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
    io.SetClipboardTextFn = [](void* user_data, const char* text)
    { SDL_SetClipboardText(text); };
    io.GetClipboardTextFn = [](void* user_data) -> const char*
    {
        static String clipboard;
        char* text = SDL_GetClipboardText();
        clipboard = text ? text : "";
        SDL_free(text);
        return clipboard.CString();
    };

    io.UserData = this;

    io.Fonts->AddFontDefault();
    ReallocateFontTexture();
    UpdateProjectionMatrix();

    // Subscribe to events
    SubscribeToEvent(E_ENDRENDERING, std::bind(&SystemUI::OnEndRendering, this, _2));
    SubscribeToEvent(E_SDLRAWINPUT, std::bind(&SystemUI::OnRawEvent, this, _2));
    SubscribeToEvent(E_SCREENMODE, std::bind(&SystemUI::UpdateProjectionMatrix, this));

    context_->RegisterSubsystem(new Console(context_));
    context_->RegisterSubsystem(new DebugHud(context_));
}

SystemUI::~SystemUI()
{
    ImGui::DestroyContext();
}

void SystemUI::UpdateProjectionMatrix()
{
    // Update screen size
    auto graphics = GetSubsystem<Graphics>();
    ImGui::GetIO().DisplaySize = ImVec2(graphics->GetWidth() / uiScale_, graphics->GetHeight() / uiScale_);

    // Update projection matrix
    IntVector2 viewSize(graphics->GetWidth(), graphics->GetHeight());
    Vector2 invScreenSize(1.0f / viewSize.x_, 1.0f / viewSize.y_);
    Vector2 scale(2.0f * invScreenSize.x_, -2.0f * invScreenSize.y_);
    Vector2 offset(-1.0f, 1.0f);

    projection_ = Matrix4(Matrix4::IDENTITY);
    projection_.m00_ = scale.x_ * uiScale_;
    projection_.m03_ = offset.x_;
    projection_.m11_ = scale.y_ * uiScale_;
    projection_.m13_ = offset.y_;
    projection_.m22_ = 1.0f;
    projection_.m23_ = 0.0f;
    projection_.m33_ = 1.0f;
}

static ImGuiKey ToImGuiKey(SDL_Scancode code)
{
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z)
        return static_cast<ImGuiKey>(ImGuiKey_A + code - SDL_SCANCODE_A);
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9)
        return static_cast<ImGuiKey>(ImGuiKey_1 + code - SDL_SCANCODE_1);
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12)
        return static_cast<ImGuiKey>(ImGuiKey_F1 + code - SDL_SCANCODE_F1);
    switch (code)
    {
    case SDL_SCANCODE_0: return ImGuiKey_0;
    case SDL_SCANCODE_TAB: return ImGuiKey_Tab;
    case SDL_SCANCODE_LEFT: return ImGuiKey_LeftArrow;
    case SDL_SCANCODE_RIGHT: return ImGuiKey_RightArrow;
    case SDL_SCANCODE_UP: return ImGuiKey_UpArrow;
    case SDL_SCANCODE_DOWN: return ImGuiKey_DownArrow;
    case SDL_SCANCODE_PAGEUP: return ImGuiKey_PageUp;
    case SDL_SCANCODE_PAGEDOWN: return ImGuiKey_PageDown;
    case SDL_SCANCODE_HOME: return ImGuiKey_Home;
    case SDL_SCANCODE_END: return ImGuiKey_End;
    case SDL_SCANCODE_INSERT: return ImGuiKey_Insert;
    case SDL_SCANCODE_DELETE: return ImGuiKey_Delete;
    case SDL_SCANCODE_BACKSPACE: return ImGuiKey_Backspace;
    case SDL_SCANCODE_SPACE: return ImGuiKey_Space;
    case SDL_SCANCODE_RETURN: return ImGuiKey_Enter;
    case SDL_SCANCODE_ESCAPE: return ImGuiKey_Escape;
    case SDL_SCANCODE_LCTRL: return ImGuiKey_LeftCtrl;
    case SDL_SCANCODE_RCTRL: return ImGuiKey_RightCtrl;
    case SDL_SCANCODE_LSHIFT: return ImGuiKey_LeftShift;
    case SDL_SCANCODE_RSHIFT: return ImGuiKey_RightShift;
    case SDL_SCANCODE_LALT: return ImGuiKey_LeftAlt;
    case SDL_SCANCODE_RALT: return ImGuiKey_RightAlt;
    case SDL_SCANCODE_LGUI: return ImGuiKey_LeftSuper;
    case SDL_SCANCODE_RGUI: return ImGuiKey_RightSuper;
    case SDL_SCANCODE_MINUS: return ImGuiKey_Minus;
    case SDL_SCANCODE_EQUALS: return ImGuiKey_Equal;
    case SDL_SCANCODE_LEFTBRACKET: return ImGuiKey_LeftBracket;
    case SDL_SCANCODE_RIGHTBRACKET: return ImGuiKey_RightBracket;
    case SDL_SCANCODE_BACKSLASH: return ImGuiKey_Backslash;
    case SDL_SCANCODE_SEMICOLON: return ImGuiKey_Semicolon;
    case SDL_SCANCODE_APOSTROPHE: return ImGuiKey_Apostrophe;
    case SDL_SCANCODE_COMMA: return ImGuiKey_Comma;
    case SDL_SCANCODE_PERIOD: return ImGuiKey_Period;
    case SDL_SCANCODE_SLASH: return ImGuiKey_Slash;
    case SDL_SCANCODE_GRAVE: return ImGuiKey_GraveAccent;
    case SDL_SCANCODE_KP_ENTER: return ImGuiKey_KeypadEnter;
    default: return ImGuiKey_None;
    }
}

void SystemUI::OnRawEvent(VariantMap& args)
{
    auto evt = static_cast<SDL_Event*>(args[SDLRawInput::P_SDLEVENT].Get<void*>());
    auto& io = ImGui::GetIO();
    switch (evt->type)
    {
    case SDL_WINDOWEVENT:
        if (evt->window.event == SDL_WINDOWEVENT_FOCUS_LOST) io.AddFocusEvent(false);
        if (evt->window.event == SDL_WINDOWEVENT_FOCUS_GAINED) io.AddFocusEvent(true);
        break;
    case SDL_KEYUP:
    case SDL_KEYDOWN:
    {
        const bool down = evt->type == SDL_KEYDOWN;
        const SDL_Keymod mods = static_cast<SDL_Keymod>(evt->key.keysym.mod);
        io.AddKeyEvent(ImGuiMod_Ctrl, (mods & KMOD_CTRL) != 0);
        io.AddKeyEvent(ImGuiMod_Shift, (mods & KMOD_SHIFT) != 0);
        io.AddKeyEvent(ImGuiMod_Alt, (mods & KMOD_ALT) != 0);
        io.AddKeyEvent(ImGuiMod_Super, (mods & KMOD_GUI) != 0);
        const ImGuiKey key = ToImGuiKey(evt->key.keysym.scancode);
        if (key != ImGuiKey_None) io.AddKeyEvent(key, down);
        args[SDLRawInput::P_CONSUMED] = io.WantCaptureKeyboard;
        break;
    }
    case SDL_MOUSEWHEEL:
        io.AddMouseWheelEvent(static_cast<float>(evt->wheel.x), static_cast<float>(evt->wheel.y));
        args[SDLRawInput::P_CONSUMED] = io.WantCaptureMouse;
        break;
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEBUTTONDOWN:
    {
        int button = -1;
        switch (evt->button.button)
        {
        case SDL_BUTTON_LEFT: button = 0; break;
        case SDL_BUTTON_RIGHT: button = 1; break;
        case SDL_BUTTON_MIDDLE: button = 2; break;
        case SDL_BUTTON_X1: button = 3; break;
        case SDL_BUTTON_X2: button = 4; break;
        }
        io.AddMousePosEvent(evt->button.x / uiScale_, evt->button.y / uiScale_);
        if (button >= 0) io.AddMouseButtonEvent(button, evt->type == SDL_MOUSEBUTTONDOWN);
        args[SDLRawInput::P_CONSUMED] = io.WantCaptureMouse;
        break;
    }
    case SDL_MOUSEMOTION:
        io.AddMousePosEvent(evt->motion.x / uiScale_, evt->motion.y / uiScale_);
        args[SDLRawInput::P_CONSUMED] = io.WantCaptureMouse;
        break;
    case SDL_FINGERUP:
    case SDL_FINGERDOWN:
    case SDL_FINGERMOTION:
        io.AddMousePosEvent(evt->tfinger.x * io.DisplaySize.x, evt->tfinger.y * io.DisplaySize.y);
        if (evt->type != SDL_FINGERMOTION) io.AddMouseButtonEvent(0, evt->type == SDL_FINGERDOWN);
        args[SDLRawInput::P_CONSUMED] = io.WantCaptureMouse;
        break;
    case SDL_TEXTINPUT:
        io.AddInputCharactersUTF8(evt->text.text);
        args[SDLRawInput::P_CONSUMED] = io.WantTextInput;
        break;
    default:
        break;
    }
}

void SystemUI::OnEndRendering(VariantMap& args)
{
    auto& io = ImGui::GetIO();
    float timeStep = args[PostUpdate::P_TIMESTEP].GetFloat();
    io.DeltaTime = timeStep > 0.0f ? timeStep : 1.0f / 60.0f;
    ImGui::NewFrame();

    ATOMIC_PROFILE(SystemUiFrame);
    SendEvent(E_SYSTEMUIFRAME);

    ATOMIC_PROFILE(SystemUiRender);
    ImGui::Render();
    OnRenderDrawLists(ImGui::GetDrawData());
}

void SystemUI::OnRenderDrawLists(ImDrawData* data)
{
    auto _graphics = GetSubsystem<Graphics>();
    // Engine does not render when window is closed or device is lost
    assert(_graphics && _graphics->IsInitialized() && !_graphics->IsDeviceLost());

    ImGuiIO& io = ImGui::GetIO();
    int fb_width = _graphics->GetWidth();
    int fb_height = _graphics->GetHeight();
    if (fb_width == 0 || fb_height == 0)
        return;
    _graphics->ResetRenderTargets();
    _graphics->SetViewport(IntRect(0, 0, fb_width, fb_height));

    for (int n = 0; n < data->CmdListsCount; n++)
    {
        const ImDrawList* cmd_list = data->CmdLists[n];

        // Resize vertex and index buffers on the fly. Once buffer becomes too small for data that is to be rendered
        // we reallocate buffer to be twice as big as we need now. This is done in order to minimize memory reallocation
        // in rendering loop.
        if (cmd_list->VtxBuffer.Size > vertexBuffer_.GetVertexCount())
        {
            PODVector<VertexElement> elems = {VertexElement(TYPE_VECTOR2, SEM_POSITION),
                                              VertexElement(TYPE_VECTOR2, SEM_TEXCOORD),
                                              VertexElement(TYPE_UBYTE4_NORM, SEM_COLOR)
            };
            vertexBuffer_.SetSize((unsigned int)(cmd_list->VtxBuffer.Size * 2), elems, true);
        }
        if (cmd_list->IdxBuffer.Size > indexBuffer_.GetIndexCount())
            indexBuffer_.SetSize((unsigned int)(cmd_list->IdxBuffer.Size * 2), sizeof(ImDrawIdx) == 4, true);

        vertexBuffer_.SetDataRange(cmd_list->VtxBuffer.Data, 0, (unsigned int)cmd_list->VtxBuffer.Size, true);
        indexBuffer_.SetDataRange(cmd_list->IdxBuffer.Data, 0, (unsigned int)cmd_list->IdxBuffer.Size, true);

        const auto setupState = [&]() {
        _graphics->ClearParameterSources();
        _graphics->SetColorWrite(true);
        _graphics->SetCullMode(CULL_NONE);
        _graphics->SetDepthTest(CMP_ALWAYS);
        _graphics->SetDepthWrite(false);
        _graphics->SetFillMode(FILL_SOLID);
        _graphics->SetStencilTest(false);
        _graphics->SetVertexBuffer(&vertexBuffer_);
        _graphics->SetIndexBuffer(&indexBuffer_);

        };
        setupState();

        for (const ImDrawCmd* cmd = cmd_list->CmdBuffer.begin(); cmd != cmd_list->CmdBuffer.end(); cmd++)
        {
            if (cmd->UserCallback)
            {
                if (cmd->UserCallback == ImDrawCallback_ResetRenderState)
                    setupState();
                else
                    cmd->UserCallback(cmd_list, cmd);
            }
            else
            {
                ShaderVariation* ps;
                ShaderVariation* vs;

                Texture2D* texture = static_cast<Texture2D*>(cmd->TextureId);
                if (!texture)
                {
                    ps = _graphics->GetShader(PS, "Basic", "VERTEXCOLOR");
                    vs = _graphics->GetShader(VS, "Basic", "VERTEXCOLOR");
                }
                else
                {
                    // If texture contains only an alpha channel, use alpha shader (for fonts)
                    vs = _graphics->GetShader(VS, "Basic", "DIFFMAP VERTEXCOLOR");
                    if (texture->GetFormat() == Graphics::GetAlphaFormat())
                        ps = _graphics->GetShader(PS, "Basic", "ALPHAMAP VERTEXCOLOR");
                    else
                        ps = _graphics->GetShader(PS, "Basic", "DIFFMAP VERTEXCOLOR");
                }

                _graphics->SetShaders(vs, ps);
                if (_graphics->NeedParameterUpdate(SP_OBJECT, this))
                    _graphics->SetShaderParameter(VSP_MODEL, Matrix3x4::IDENTITY);
                if (_graphics->NeedParameterUpdate(SP_CAMERA, this))
                    _graphics->SetShaderParameter(VSP_VIEWPROJ, projection_);
                if (_graphics->NeedParameterUpdate(SP_MATERIAL, this))
                    _graphics->SetShaderParameter(PSP_MATDIFFCOLOR, Color(1.0f, 1.0f, 1.0f, 1.0f));

                float elapsedTime = GetSubsystem<Time>()->GetElapsedTime();
                _graphics->SetShaderParameter(VSP_ELAPSEDTIME, elapsedTime);
                _graphics->SetShaderParameter(PSP_ELAPSEDTIME, elapsedTime);

                const ImVec2 offset = data->DisplayPos;
                const ImVec2 scale(data->FramebufferScale.x * uiScale_, data->FramebufferScale.y * uiScale_);
                IntRect scissor(int((cmd->ClipRect.x - offset.x) * scale.x), int((cmd->ClipRect.y - offset.y) * scale.y),
                    int((cmd->ClipRect.z - offset.x) * scale.x), int((cmd->ClipRect.w - offset.y) * scale.y));

                _graphics->SetBlendMode(BLEND_ALPHA);
                _graphics->SetScissorTest(true, scissor);
                _graphics->SetTexture(0, texture);
                _graphics->Draw(TRIANGLE_LIST, cmd->IdxOffset, cmd->ElemCount, cmd->VtxOffset, 0,
                                vertexBuffer_.GetVertexCount());
            }
        }
    }
    _graphics->SetScissorTest(false);
}

ImFont* SystemUI::AddFont(const String& font_path, float size, const unsigned short* ranges, bool merge)
{
    auto& io = ImGui::GetIO();

    if (size == 0)
    {
        if (io.Fonts->Fonts.size() == 0)
            return 0;
        size = io.Fonts->Fonts.back()->FontSize;
    }

    if (auto font_file = GetSubsystem<ResourceCache>()->GetFile(font_path))
    {
        const unsigned length = font_file->GetSize();
        void* data = ImGui::MemAlloc(length);
        if (!data) return nullptr;
        if (font_file->Read(data, length) != length)
        {
            ImGui::MemFree(data);
            return nullptr;
        }
        ImFontConfig cfg;
        cfg.MergeMode = merge;
        if (ranges)
        {
            std::vector<ImWchar> saved;
            for (const unsigned short* p = ranges; *p; ++p) saved.push_back(*p);
            saved.push_back(0);
            fontRanges_.push_back(std::move(saved));
            ranges = fontRanges_.back().data();
        }
        if (auto new_font = io.Fonts->AddFontFromMemoryTTF(data, length, size, &cfg, ranges))
        {
            ReallocateFontTexture();
            return new_font;
        }
        ImGui::MemFree(data);
    }
    return 0;
}

ImFont* SystemUI::AddFont(const Atomic::String& font_path, float size,
                          const std::initializer_list<unsigned short>& ranges, bool merge)
{
    return AddFont(font_path, size, ranges.size() ? &*ranges.begin() : 0, merge);
}

void SystemUI::ReallocateFontTexture()
{
    auto& io = ImGui::GetIO();
    // Create font texture.
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width,
                                 &height);   // Load as RGBA 32-bits for OpenGL3 demo because it is more likely to be compatible with user's existing shader.

    if (!fontTexture_ || width != fontTexture_->GetWidth() || height != fontTexture_->GetHeight())
    {
        fontTexture_ = new Texture2D(context_);
        fontTexture_->SetNumLevels(1);
        fontTexture_->SetSize(width, height, Graphics::GetRGBAFormat());
        fontTexture_->SetFilterMode(FILTER_BILINEAR);

        // Store our identifier
        io.Fonts->TexID = (void*)fontTexture_.Get();
    }
    fontTexture_->SetData(0, 0, 0, width, height, pixels);
    io.Fonts->ClearTexData();
}

void SystemUI::SetScale(float scale)
{
    if (uiScale_ == scale)
        return;
    uiScale_ = scale;
    UpdateProjectionMatrix();
}

}

