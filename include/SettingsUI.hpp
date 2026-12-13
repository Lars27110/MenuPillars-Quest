#pragma once

#include "HMUI/ViewController.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/MonoBehaviour.hpp"
#include "custom-types/shared/macros.hpp"

namespace MenuPillars::UI {
  /// Registers the settings page with BSML (Settings > Mods > MenuPillars).
  void Register();
  /// (Re)builds the BSML page under the given view controller.
  void Build(HMUI::ViewController *viewController);
  /// Asks for a rebuild on the next frame (never rebuild from inside a BSML callback: the UI being clicked would be destroyed mid-event).
  void RequestRebuild(HMUI::ViewController *viewController);
  /// Executes a pending rebuild; called every frame from PillarsBehaviour::Update.
  void Tick();
}

// BSML host. On Quest-BSML, get_X / set_X methods are the bindable values and every other method is an action.
DECLARE_CLASS_CODEGEN(MenuPillars, SettingsHost, UnityEngine::MonoBehaviour) {
  DECLARE_INSTANCE_METHOD(bool, get_enableLights);
  DECLARE_INSTANCE_METHOD(void, set_enableLights, bool value);
  DECLARE_INSTANCE_METHOD(UnityEngine::Color, get_lightsColor);
  DECLARE_INSTANCE_METHOD(void, set_lightsColor, UnityEngine::Color value);
  DECLARE_INSTANCE_METHOD(float, get_lightsBrightness);
  DECLARE_INSTANCE_METHOD(void, set_lightsBrightness, float value);
  DECLARE_INSTANCE_METHOD(bool, get_brightnessCapRaised);
  DECLARE_INSTANCE_METHOD(void, set_brightnessCapRaised, bool value);
  DECLARE_INSTANCE_METHOD(bool, get_useCoverColor);
  DECLARE_INSTANCE_METHOD(void, set_useCoverColor, bool value);
  DECLARE_INSTANCE_METHOD(bool, get_visualizeAudio);
  DECLARE_INSTANCE_METHOD(void, set_visualizeAudio, bool value);
  DECLARE_INSTANCE_METHOD(bool, get_rainbowLights);
  DECLARE_INSTANCE_METHOD(void, set_rainbowLights, bool value);
  DECLARE_INSTANCE_METHOD(float, get_rainbowLoopSpeed);
  DECLARE_INSTANCE_METHOD(void, set_rainbowLoopSpeed, float value);
  DECLARE_INSTANCE_FIELD(HMUI::ViewController*, viewController);
};
