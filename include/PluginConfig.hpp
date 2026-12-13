#pragma once

namespace MenuPillars {
  // Same options as the PCVR PluginConfig.
  struct PluginConfig {
    bool enableLights = true;
    // Color.cyan
    float colorR = 0.0f, colorG = 1.0f, colorB = 1.0f, colorA = 1.0f;
    float lightsBrightness = 1.0f;
    bool brightnessCapRaised = false;
    bool useCoverColor = false;
    bool visualizeAudio = false;
    bool rainbowLights = false;
    float rainbowLoopSpeed = 5.0f;

    void Load();
    void Save() const;
  };

  PluginConfig &Config();
} // namespace MenuPillars
