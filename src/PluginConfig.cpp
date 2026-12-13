#include "PluginConfig.hpp"
#include "main.hpp"

namespace MenuPillars {
  PluginConfig &Config() {
    static PluginConfig cfg;
    return cfg;
  }

  namespace {
    template <typename T> void Read(rapidjson::Value &obj, const char *key, T &out);

    template <> void Read<bool>(rapidjson::Value &obj, const char *key, bool &out) {
      auto it = obj.FindMember(key);
      if (it != obj.MemberEnd() && it->value.IsBool()) out = it->value.GetBool();
    }
    template <> void Read<float>(rapidjson::Value &obj, const char *key, float &out) {
      auto it = obj.FindMember(key);
      if (it != obj.MemberEnd() && it->value.IsNumber()) out = it->value.GetFloat();
    }

    template <typename T> void Write(rapidjson::Document &doc, const char *key, T value) {
      auto &alloc = doc.GetAllocator();
      if (doc.HasMember(key)) doc.RemoveMember(key);
      rapidjson::Value k(key, alloc);
      rapidjson::Value v(value);
      doc.AddMember(k, v, alloc);
    }
  } // namespace

  void PluginConfig::Load() {
    auto &doc = getConfig().config;
    if (!doc.IsObject()) doc.SetObject();
    Read(doc, "EnableLights", enableLights);
    Read(doc, "ColorR", colorR);
    Read(doc, "ColorG", colorG);
    Read(doc, "ColorB", colorB);
    Read(doc, "ColorA", colorA);
    Read(doc, "LightsBrightness", lightsBrightness);
    Read(doc, "BrightnessCapRaised", brightnessCapRaised);
    Read(doc, "UseCoverColor", useCoverColor);
    Read(doc, "VisualizeAudio", visualizeAudio);
    Read(doc, "RainbowLights", rainbowLights);
    Read(doc, "RainbowLoopSpeed", rainbowLoopSpeed);
  }

  void PluginConfig::Save() const {
    auto &doc = getConfig().config;
    if (!doc.IsObject()) doc.SetObject();
    Write(doc, "EnableLights", enableLights);
    Write(doc, "ColorR", colorR);
    Write(doc, "ColorG", colorG);
    Write(doc, "ColorB", colorB);
    Write(doc, "ColorA", colorA);
    Write(doc, "LightsBrightness", lightsBrightness);
    Write(doc, "BrightnessCapRaised", brightnessCapRaised);
    Write(doc, "UseCoverColor", useCoverColor);
    Write(doc, "VisualizeAudio", visualizeAudio);
    Write(doc, "RainbowLights", rainbowLights);
    Write(doc, "RainbowLoopSpeed", rainbowLoopSpeed);
    getConfig().Write();
  }
} // namespace MenuPillars
