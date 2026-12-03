#include <windows.h>

#include <memory>

#include "app.hpp"
#include "imgui.h"
#include "nexus/Nexus.h"

namespace {
AddonAPI_t* gApi = nullptr;
AddonDefinition_t gDef{};
std::unique_ptr<narr::App> gApp;
constexpr const char* kBindWindow = "KB_NARRADOR_JANELA";
constexpr const char* kBindSkip = "KB_NARRADOR_PULAR";
constexpr const char* kBindToggle = "KB_NARRADOR_LIGAR";

void Render() {
  if (gApp) gApp->render();
}
void RenderOptions() {
  if (gApp) gApp->renderOptions();
}
void OnBind(const char* id, bool isRelease) {
  if (!gApp || isRelease) return;
  const std::string_view b(id);
  if (b == kBindWindow) gApp->toggleWindow();
  else if (b == kBindSkip) gApp->skip();
  else if (b == kBindToggle) gApp->toggleEnabled();
}

void Load(AddonAPI_t* api) {
  gApi = api;
  ImGui::SetCurrentContext(static_cast<ImGuiContext*>(api->ImguiContext));
  ImGui::SetAllocatorFunctions(reinterpret_cast<void* (*)(size_t, void*)>(api->ImguiMalloc),
                               reinterpret_cast<void (*)(void*, void*)>(api->ImguiFree));
  gApp = std::make_unique<narr::App>(api);
  api->GUI_Register(RT_Render, Render);
  api->GUI_Register(RT_OptionsRender, RenderOptions);
  api->InputBinds_RegisterWithString(kBindWindow, OnBind, "ALT+SHIFT+N");
  api->InputBinds_RegisterWithString(kBindSkip, OnBind, "(null)");
  api->InputBinds_RegisterWithString(kBindToggle, OnBind, "(null)");
}

void Unload() {
  if (gApi) {
    gApi->GUI_Deregister(Render);
    gApi->GUI_Deregister(RenderOptions);
    gApi->InputBinds_Deregister(kBindWindow);
    gApi->InputBinds_Deregister(kBindSkip);
    gApi->InputBinds_Deregister(kBindToggle);
  }
  gApp.reset();  // para a voz, salva configurações e encerra a thread do SAPI
  gApi = nullptr;
}
}  // namespace

extern "C" __declspec(dllexport) AddonDefinition_t* GetAddonDef() {
  gDef.Signature = 0x4E415252;  // "NARR": id único do addon
  gDef.APIVersion = NEXUS_API_VERSION;
  gDef.Name = "GW2 Narrador";
  gDef.Version = {NARR_VERSION_MAJOR, NARR_VERSION_MINOR, NARR_VERSION_PATCH, 0};
  gDef.Author = "GW2 Narrador contributors";
  gDef.Description = "Narra a história do mapa enquanto você explora fora de combate, com vozes do Windows.";
  gDef.Load = Load;
  gDef.Unload = Unload;
  gDef.Flags = AF_None;
  gDef.Provider = UP_None;
  gDef.UpdateLink = nullptr;
  return &gDef;
}
