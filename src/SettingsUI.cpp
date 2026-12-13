#include "SettingsUI.hpp"

#include <algorithm>
#include <string>

#include "main.hpp"
#include "PillarsManager.hpp"
#include "PluginConfig.hpp"

#include "bsml/shared/BSML.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector2.hpp"

using namespace UnityEngine;

DEFINE_TYPE(MenuPillars, SettingsHost);

namespace MenuPillars {
  using namespace MenuPillars::Manager;

  bool SettingsHost::get_enableLights() { return Config().enableLights; }
  void SettingsHost::set_enableLights(bool value) {
    auto &c = Config();
    c.enableLights = value;
    c.Save();
    ToggleRainbowColors(value && c.rainbowLights);
  }

  UnityEngine::Color SettingsHost::get_lightsColor() {
    auto &c = Config();
    return UnityEngine::Color(c.colorR, c.colorG, c.colorB, c.colorA);
  }
  void SettingsHost::set_lightsColor(UnityEngine::Color value) {
    auto &c = Config();
    // Picking a colour turns rainbow off, like the PCVR version.
    if (c.rainbowLights) {
      c.rainbowLights = false;
      KillAllTweens();
    }
    c.colorR = value.r;
    c.colorG = value.g;
    c.colorB = value.b;
    c.colorA = value.a;
    c.Save();
    SetCurrentColor(value);
  }

  float SettingsHost::get_lightsBrightness() { return Config().lightsBrightness; }
  void SettingsHost::set_lightsBrightness(float value) {
    auto &c = Config();
    value = std::clamp(value, 0.5f, c.brightnessCapRaised ? 250.f : 10.f);
    c.lightsBrightness = value;
    c.Save();
    SetPillarLightBrightness(value);
  }

  bool SettingsHost::get_brightnessCapRaised() { return Config().brightnessCapRaised; }
  void SettingsHost::set_brightnessCapRaised(bool value) {
    auto &c = Config();
    c.brightnessCapRaised = value;
    if (!value && c.lightsBrightness > 10.f) {
      c.lightsBrightness = 10.f; // PCVR "Reset Brightness Cap" puts the brightness back to the normal max
      SetPillarLightBrightness(10.f);
    }
    c.Save();
    // No page rebuild here: destroying the BSML while it handles the click crashes/lags Quest.
    // The slider always goes to 250; the value is clamped in set_lightsBrightness instead.
  }

  bool SettingsHost::get_useCoverColor() { return Config().useCoverColor; }
  void SettingsHost::set_useCoverColor(bool value) {
    Config().useCoverColor = value;
    Config().Save();
  }

  bool SettingsHost::get_visualizeAudio() { return Config().visualizeAudio; }
  void SettingsHost::set_visualizeAudio(bool value) {
    Config().visualizeAudio = value;
    Config().Save();
  }

  bool SettingsHost::get_rainbowLights() { return Config().rainbowLights; }
  void SettingsHost::set_rainbowLights(bool value) {
    auto &c = Config();
    c.rainbowLights = value;
    c.Save();
    ToggleRainbowColors(value && c.enableLights);
  }

  float SettingsHost::get_rainbowLoopSpeed() { return Config().rainbowLoopSpeed; }
  void SettingsHost::set_rainbowLoopSpeed(float value) {
    auto &c = Config();
    c.rainbowLoopSpeed = value;
    c.Save();
    if (c.rainbowLights && c.enableLights) ToggleRainbowColors(true);
  }
} // namespace MenuPillars

namespace MenuPillars::UI {
  namespace {
    UnityW<GameObject> container;
    bool pendingRebuild = false;
    UnityW<HMUI::ViewController> pendingVc;

    std::string SettingsBsml(bool brightnessCapRaised) {
      const char *cap = "250"; // fixed max, see set_lightsBrightness (clamped to 10 unless the cap is raised)
      (void)brightnessCapRaised;
      std::string s = R"BSML(<bg>
  <vertical horizontal-fit="PreferredSize" vertical-fit="PreferredSize" pad="3" pref-width="95" background="round-rect-panel" background-color="#FFFFFFAA">
    <checkbox-setting text="Enable lights" hover-hint="Disable for the true 1.13.2 experience" value="enableLights" apply-on-change="true"/>
    <color-setting text="Lights Color" value="lightsColor" apply-on-change="true"/>
    <slider-setting text="Lights Brightness" value="lightsBrightness" integer-only="false" increment="0.25" min="0.5" max=")BSML";
      s += cap;
      s += R"BSML(" show-buttons="true" apply-on-change="true"/>
    <checkbox-setting text="Raise Brightness Cap" hover-hint="Lets the brightness go up to 250 (default max is 10). Untick to reset." value="brightnessCapRaised" apply-on-change="true"/>
    <checkbox-setting text="Use Cover Color" hover-hint="This will override Rainbow Colors when a song's preview is playing" value="useCoverColor" apply-on-change="true"/>
    <checkbox-setting text="Visualize Audio" value="visualizeAudio" apply-on-change="true"/>
    <checkbox-setting text="Rainbow Colors" value="rainbowLights" apply-on-change="true"/>
    <slider-setting text="Rainbow Loop Speed" value="rainbowLoopSpeed" integer-only="false" increment="0.25" min="1" max="15" show-buttons="true" apply-on-change="true"/>
    <text text="MenuPillars v0.1.8 by Sirspam (Quest port)" font-size="3" align="Right" color="orange"/>
  </vertical>
</bg>)BSML";
      return s;
    }

    constexpr const char *ErrorBsml = R"BSML(<bg>
  <vertical horizontal-fit="PreferredSize" vertical-fit="PreferredSize" pad="3" pref-width="95" background="round-rect-panel" background-color="#FFFFFFAA">
    <text text="Uh oh, looks like something has gone wrong!" font-size="6.2" align="Center"/>
    <text text="Try restarting Beat Saber." align="Center"/>
    <text text="If the issue persists, check the logs (tag: MenuPillars)." align="Center"/>
  </vertical>
</bg>)BSML";
  } // namespace

  void Build(HMUI::ViewController *vc) {
    if (!vc) return;
    if (container.isAlive()) {
      container->SetActive(false); // hide right away, Destroy only happens at the end of the frame
      Object::Destroy(container.ptr());
      container = nullptr;
    }

    auto go = GameObject::New_ctor("MenuPillarsContent");
    auto rect = go->AddComponent<RectTransform *>();
    go->get_transform()->SetParent(vc->get_transform(), false);
    rect->set_anchorMin(Vector2(0.f, 0.f));
    rect->set_anchorMax(Vector2(1.f, 1.f));
    rect->set_sizeDelta(Vector2(0.f, 0.f));
    container = go;

    if (!Manager::Ready()) {
      BSML::parse_and_construct(ErrorBsml, go->get_transform(), nullptr);
      return;
    }

    auto host = go->AddComponent<SettingsHost *>();
    host->viewController = vc;
    BSML::parse_and_construct(SettingsBsml(Config().brightnessCapRaised), go->get_transform(), host);
  }

  void RequestRebuild(HMUI::ViewController *vc) {
    if (!vc) return;
    pendingVc = vc;
    pendingRebuild = true;
  }

  void Tick() {
    if (!pendingRebuild) return;
    pendingRebuild = false;
    auto vc = pendingVc;
    pendingVc = nullptr;
    if (vc.isAlive()) Build(vc.ptr());
  }

  void Register() {
    // Rebuilt on each activation so the page always reflects the current config / pillar state.
    BSML::Register::RegisterSettingsMenu("MenuPillars", [](HMUI::ViewController *vc, bool, bool, bool) { Build(vc); }, false);
  }
} // namespace MenuPillars::UI
