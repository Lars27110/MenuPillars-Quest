#pragma once

#include <functional>

#include "UnityEngine/AudioSource.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/MonoBehaviour.hpp"
#include "GlobalNamespace/BeatmapLevel.hpp"
#include "custom-types/shared/macros.hpp"

// Quest port of MenuPillarsManager + PillarGrabber + AudioVisualizerManager + CoverColorManager.
// Everything is driven from PillarsBehaviour::Update (no Zenject / TimeTweeningManager on Quest).
namespace MenuPillars::Manager {
  /// Called every time the main menu is created. Finds the menu environment and starts loading the pillars.
  void Init();
  /// true once the pillars have been grabbed from BigMirrorEnvironment and instantiated (PillarGrabber.completed).
  bool Ready();
  void Update(float deltaTime);

  UnityEngine::Color GetCurrentColor();
  void SetCurrentColor(UnityEngine::Color color);
  void TweenToPillarLightColor(UnityEngine::Color color, float duration = 0.5f, std::function<void()> callback = nullptr);
  void TweenToUserColors();
  void ToggleRainbowColors(bool toggle);
  void KillAllTweens();
  void SetPillarLightBrightness(float brightness);

  // Hook entry points
  void OnDefaultAudioSourceStarted(UnityEngine::AudioSource *source);
  void OnSongPreviewAudioSourceStarted(UnityEngine::AudioSource *source);
  void OnLevelSelected(GlobalNamespace::BeatmapLevel *level);
  void OnLevelCollectionDeactivated();
} // namespace MenuPillars::Manager

DECLARE_CLASS_CODEGEN(MenuPillars, PillarsBehaviour, UnityEngine::MonoBehaviour) {
  DECLARE_INSTANCE_METHOD(void, Update);
};
