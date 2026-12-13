#include "PillarsManager.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "main.hpp"
#include "PluginConfig.hpp"
#include "SettingsUI.hpp"

#include "beatsaber-hook/shared/utils/typedefs-wrappers.hpp"

#include "GlobalNamespace/PracticeViewController.hpp"
#include "GlobalNamespace/TubeBloomPrePassLight.hpp"
#include "GlobalNamespace/IPreviewMediaData.hpp"
#include "System/Threading/Tasks/Task_1.hpp"
#include "UnityEngine/AddressableAssets/Addressables.hpp"
#include "UnityEngine/Behaviour.hpp"
#include "UnityEngine/Color32.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Graphics.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/Rect.hpp"
#include "UnityEngine/RenderTexture.hpp"
#include "UnityEngine/ResourceManagement/AsyncOperations/AsyncOperationHandle_1.hpp"
#include "UnityEngine/ResourceManagement/AsyncOperations/AsyncOperationStatus.hpp"
#include "UnityEngine/ResourceManagement/ResourceProviders/SceneInstance.hpp"
#include "UnityEngine/SceneManagement/LoadSceneMode.hpp"
#include "UnityEngine/SceneManagement/Scene.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

using namespace UnityEngine;
using SceneHandle = UnityEngine::ResourceManagement::AsyncOperations::AsyncOperationHandle_1<UnityEngine::ResourceManagement::ResourceProviders::SceneInstance>;
using CoverTask = System::Threading::Tasks::Task_1<UnityW<UnityEngine::Sprite>>;

DEFINE_TYPE(MenuPillars, PillarsBehaviour);

namespace MenuPillars {
  void PillarsBehaviour::Update() {
    UI::Tick();
    Manager::Update(Time::get_deltaTime());
  }
}

namespace MenuPillars::Manager {
  namespace {
    // ---- small HSV helpers (avoid depending on Color.RGBToHSV's out-params) ----
    struct HSV { float h, s, v; };

    HSV RgbToHsv(float r, float g, float b) {
      float mx = std::max({r, g, b}), mn = std::min({r, g, b});
      float d = mx - mn;
      float h = 0.f;
      if (d > 1e-6f) {
        if (mx == r) h = std::fmod((g - b) / d, 6.f);
        else if (mx == g) h = (b - r) / d + 2.f;
        else h = (r - g) / d + 4.f;
        h /= 6.f;
        if (h < 0.f) h += 1.f;
      }
      return {h, mx <= 1e-6f ? 0.f : d / mx, mx};
    }

    Color HsvToRgb(float h, float s, float v, float a) {
      h = h - std::floor(h);
      float c = v * s;
      float x = c * (1.f - std::fabs(std::fmod(h * 6.f, 2.f) - 1.f));
      float m = v - c;
      float r = 0, g = 0, b = 0;
      int sector = static_cast<int>(h * 6.f);
      switch (sector % 6) {
        case 0: r = c; g = x; break;
        case 1: r = x; g = c; break;
        case 2: g = c; b = x; break;
        case 3: g = x; b = c; break;
        case 4: r = x; b = c; break;
        default: r = c; b = x; break;
      }
      return Color(r + m, g + m, b + m, a);
    }

    Color UserColor() {
      auto &c = Config();
      return Color(c.colorR, c.colorG, c.colorB, c.colorA);
    }

    struct ColorTweenState {
      bool active = false;
      Color from{0, 0, 0, 0}, to{0, 0, 0, 0};
      float elapsed = 0.f, duration = 0.5f;
      std::function<void()> onCompleted;
    };

    struct RainbowState {
      bool active = false;
      float hue = 0.f;          // current hue
      float sat = 1.f, val = 1.f;
      float minSV = 0.f;        // starting min(saturation, value)
      float startAlpha = 1.f;
      float fade = 0.f;         // 0..0.5s transition from the previous custom colour
      float loopDuration = 5.f;
    };

    struct State {
      UnityW<GameObject> root;
      UnityW<Transform> menuEnvironment;
      std::vector<UnityW<GlobalNamespace::TubeBloomPrePassLight>> lights;
      bool instantiated = false;
      bool loading = false;
      bool needColorUpdate = false;
      Color current{0, 1, 1, 1};

      std::optional<SceneHandle> sceneHandle;
      ColorTweenState tween;
      RainbowState rainbow;

      // audio visualizer
      UnityW<AudioSource> audioSource;
      float peakAmplitude = 0.065f;

    };

    State S;
    // kept outside State: SafePtr is not copy-assignable, so State{} reset would not compile
    std::optional<SafePtr<CoverTask>> g_coverTask;

    void ResetState() {
      S = State{};
      g_coverTask.reset();
    }

    void ApplyColorIfNeeded() {
      if (!S.needColorUpdate || !S.instantiated) return;
      for (auto &l : S.lights) {
        if (l.isAlive()) l->set_color(S.current);
      }
      S.needColorUpdate = false;
    }

    // ---- scene / pillar grabbing (PillarGrabber + InstantiatePillars) ----
    GameObject *Instantiate(GameObject *templ, Vector3 pos, Vector3 euler, Transform *parent, const char *name) {
      auto clone = Object::Instantiate(templ, pos, Quaternion::Euler(euler), parent);
      clone->set_name(name);
      return clone;
    }

    bool BuildPillars(SceneManagement::Scene scene) {
      auto roots = scene.GetRootGameObjects();
      GameObject *environment = nullptr;
      for (auto go : roots) {
        if (go && std::string(go->get_name()) == "Environment") {
          environment = go;
          break;
        }
      }
      if (!environment) {
        PaperLogger.error("BigMirrorEnvironment has no 'Environment' root!");
        return false;
      }
      auto envT = environment->get_transform();
      auto leftT = envT->Find("NearBuildingLeft");
      auto rightT = envT->Find("NearBuildingRight");
      if (!leftT || !rightT) {
        PaperLogger.error("NearBuildingLeft/Right not found!");
        return false;
      }

      // Same trick as the PCVR mod: touching .material gives the renderers their own material instance,
      // so the clones keep working after the scene is unloaded.
      for (auto t : {leftT, rightT}) {
        auto mesh = t->Find("Mesh");
        if (mesh) {
          auto mr = mesh->GetComponent<MeshRenderer *>();
          if (mr) mr->get_material();
        }
      }

      auto parent = S.root->get_transform();
      auto left = leftT->get_gameObject();
      auto right = rightT->get_gameObject();

      Instantiate(left, Vector3(-30.f, 15.f, 20.f), Vector3(45.f, 0.f, 0.f), parent, "PillarFrontLeft");
      Instantiate(right, Vector3(30.f, 15.f, 20.f), Vector3(45.f, 0.f, 0.f), parent, "PillarFrontRight");
      Instantiate(left, Vector3(-20.f, 12.f, -40.f), Vector3(45.f, 270.f, 0.f), parent, "PillarBackLeft");
      Instantiate(right, Vector3(20.f, 12.f, -40.f), Vector3(45.f, 90.f, 0.f), parent, "PillarBackRight");

      S.lights.clear();
      auto found = S.root->GetComponentsInChildren<GlobalNamespace::TubeBloomPrePassLight *>(true);
      for (auto l : found) S.lights.emplace_back(l);
      PaperLogger.info("Instantiated {} pillar lights", S.lights.size());
      return true;
    }

    void FinishInstantiation() {
      auto &cfg = Config();
      S.current = UserColor();
      S.instantiated = true;
      S.needColorUpdate = true;
      ToggleRainbowColors(cfg.enableLights && cfg.rainbowLights);
      SetPillarLightBrightness(cfg.lightsBrightness);
    }

    void PollSceneLoad() {
      if (!S.sceneHandle) return;
      auto &handle = *S.sceneHandle;
      if (!handle.get_IsDone()) return;
      S.loading = false;

      using ResourceManagement::AsyncOperations::AsyncOperationStatus;
      if (handle.get_Status() != AsyncOperationStatus::Succeeded) {
        PaperLogger.error("Loading BigMirrorEnvironment failed");
        return;
      }

      auto instance = handle.get_Result();
      bool ok = BuildPillars(instance.get_Scene());
      AddressableAssets::Addressables::UnloadSceneAsync(instance, true);
      S.sceneHandle.reset();
      if (ok) FinishInstantiation();
    }

    // ---- tweens ----
    void UpdateTween(float dt) {
      auto &t = S.tween;
      if (!t.active) return;
      t.elapsed += dt;
      float k = t.duration <= 0.f ? 1.f : std::min(t.elapsed / t.duration, 1.f);
      SetCurrentColor(Color(t.from.r + (t.to.r - t.from.r) * k, t.from.g + (t.to.g - t.from.g) * k,
                            t.from.b + (t.to.b - t.from.b) * k, t.from.a + (t.to.a - t.from.a) * k));
      if (k >= 1.f) {
        t.active = false;
        auto cb = std::move(t.onCompleted);
        t.onCompleted = nullptr;
        if (cb) cb();
      }
    }

    void UpdateRainbow(float dt) {
      auto &r = S.rainbow;
      if (!r.active) return;
      r.hue += dt / std::max(r.loopDuration, 0.01f);
      r.hue -= std::floor(r.hue);

      // Saturation/value rise to 1 over 0.5s, alpha too (seamless custom colour -> rainbow transition)
      float a = S.current.a;
      if (r.fade < 0.5f) {
        r.fade = std::min(r.fade + dt, 0.5f);
        float k = r.fade / 0.5f;
        float floorSV = r.minSV + (1.f - r.minSV) * k;
        r.sat = std::max(r.sat, floorSV);
        r.val = std::max(r.val, floorSV);
        bool visualizing = Config().visualizeAudio && S.audioSource.isAlive();
        if (!visualizing) a = r.startAlpha + (1.f - r.startAlpha) * k;
      }
      SetCurrentColor(HsvToRgb(r.hue, r.sat, r.val, a));
    }

    // ---- audio visualizer (Tick) ----
    void UpdateAudio() {
      auto &cfg = Config();
      if (!cfg.visualizeAudio || !cfg.enableLights || !S.audioSource.isAlive()) return;

      constexpr int SampleNumber = 256;
      ArrayW<float> samples(SampleNumber);
      S.audioSource->GetOutputData(samples, 0);

      float sum = 0.f;
      for (int i = 0; i < SampleNumber; i++) sum += samples[i] * samples[i];
      float amplitude = std::sqrt(sum / SampleNumber);

      S.peakAmplitude += (std::max(amplitude, S.peakAmplitude) - S.peakAmplitude) * 0.1f;
      float normalized = S.peakAmplitude <= 1e-6f ? 0.f : std::clamp(amplitude / S.peakAmplitude, 0.f, 1.f);
      Color c = S.current;
      c.a = normalized;
      SetCurrentColor(c);
    }

    // ---- cover colour ----
    Color AverageCoverColor(Sprite *sprite) {
      auto tex = sprite->get_texture();
      auto rect = sprite->get_textureRect();
      constexpr int N = 32;

      // Blit into a small render texture (works for non-readable textures too), then read it back.
      auto rt = RenderTexture::GetTemporary(N, N, 0);
      float tw = static_cast<float>(tex->get_width()), th = static_cast<float>(tex->get_height());
      Graphics::Blit(tex, rt, Vector2(rect.get_width() / tw, rect.get_height() / th), Vector2(rect.get_x() / tw, rect.get_y() / th));

      auto previous = RenderTexture::get_active();
      RenderTexture::set_active(rt);
      auto readable = Texture2D::New_ctor(N, N);
      readable->ReadPixels(Rect(0.f, 0.f, static_cast<float>(N), static_cast<float>(N)), 0, 0);
      readable->Apply();
      RenderTexture::set_active(previous);
      RenderTexture::ReleaseTemporary(rt);

      auto pixels = readable->GetPixels32();
      float r = 0, g = 0, b = 0;
      for (auto &p : pixels) {
        r += p.r;
        g += p.g;
        b += p.b;
      }
      float n = std::max<float>(pixels.size(), 1.f);
      Object::Destroy(readable);

      // Same as PCVR: keep hue/saturation of the average colour, force value to 1.
      auto hsv = RgbToHsv(r / n / 255.f, g / n / 255.f, b / n / 255.f);
      return HsvToRgb(hsv.h, hsv.s, 1.f, 1.f);
    }

    void UpdateCover() {
      if (!g_coverTask) return;
      auto &task = *g_coverTask;
      if (!task->get_IsCompleted()) return;
      bool good = !task->get_IsFaulted() && !task->get_IsCanceled();
      Sprite *sprite = good ? static_cast<Sprite *>(task->get_Result()) : nullptr;
      g_coverTask.reset();
      if (!sprite) return;

      auto &cfg = Config();
      if (!cfg.enableLights || !cfg.useCoverColor) return;
      Color avg = AverageCoverColor(sprite);
      avg.a = S.current.a;
      TweenToPillarLightColor(avg, 0.2f);
    }
  } // namespace

  // =================== public API ===================

  void Init() {
    ResetState();

    // MenuEnvironmentManager holds multiple menu environments, find the first active one to parent the pillars to it.
    auto wrapper = GameObject::Find("Wrapper/MenuEnvironmentManager");
    if (!wrapper) {
      PaperLogger.error("Wrapper/MenuEnvironmentManager not found!");
      return;
    }
    auto managerT = wrapper->get_transform();
    Transform *env = nullptr;
    for (int i = 0; i < managerT->get_childCount(); i++) {
      auto child = managerT->GetChild(i);
      if (!child->get_gameObject()->get_activeInHierarchy()) continue;
      if (std::string(child->get_name()).find("MenuEnvironment") == std::string::npos) continue;
      env = child;
      break;
    }
    if (!env) {
      PaperLogger.error("Failed to find active menu environment!");
      return;
    }
    S.menuEnvironment = env;

    auto root = GameObject::New_ctor("MenuPillars");
    root->get_transform()->SetParent(env, false);
    root->AddComponent<PillarsBehaviour *>();
    S.root = root;

    auto key = reinterpret_cast<System::Object *>(StringW("BigMirrorEnvironment").convert());
    S.sceneHandle.emplace(AddressableAssets::Addressables::LoadSceneAsync(key, SceneManagement::LoadSceneMode::Additive, true, 100));
    S.loading = true;
  }

  bool Ready() { return S.instantiated; }

  void Update(float dt) {
    if (S.loading) PollSceneLoad();
    if (!S.instantiated) return;
    UpdateCover();
    UpdateTween(dt);
    UpdateRainbow(dt);
    UpdateAudio();
    ApplyColorIfNeeded();
  }

  Color GetCurrentColor() { return S.current; }

  void SetCurrentColor(Color color) {
    S.current = color;
    S.needColorUpdate = true;
  }

  void TweenToPillarLightColor(Color color, float duration, std::function<void()> callback) {
    S.rainbow.active = false;
    S.tween = ColorTweenState{true, S.current, color, 0.f, duration, std::move(callback)};
  }

  void TweenToUserColors() {
    if (S.tween.active || S.rainbow.active) return;
    if (Config().rainbowLights) ToggleRainbowColors(true);
    else TweenToPillarLightColor(UserColor());
  }

  void KillAllTweens() {
    S.tween.active = false;
    S.tween.onCompleted = nullptr;
    S.rainbow.active = false;
  }

  void ToggleRainbowColors(bool toggle) {
    if (!S.instantiated) return;
    KillAllTweens();
    auto &cfg = Config();

    if (!toggle) {
      if (!cfg.enableLights) TweenToPillarLightColor(Color(0, 0, 0, 0));
      else TweenToPillarLightColor(UserColor());
      return;
    }

    auto hsv = RgbToHsv(S.current.r, S.current.g, S.current.b);
    auto &r = S.rainbow;
    r.active = true;
    r.hue = hsv.h;
    r.sat = hsv.s;
    r.val = hsv.v;
    r.minSV = std::min(hsv.s, hsv.v);
    r.startAlpha = S.current.a;
    r.fade = 0.f;
    r.loopDuration = cfg.rainbowLoopSpeed;
  }

  void SetPillarLightBrightness(float brightness) {
    if (!S.instantiated) return;
    for (auto &l : S.lights) {
      if (l.isAlive()) l->set_bloomFogIntensityMultiplier(brightness);
    }
  }

  void OnDefaultAudioSourceStarted(AudioSource *) {
    auto &cfg = Config();
    if (!cfg.enableLights || !cfg.visualizeAudio) return;
    if (S.audioSource.isAlive() && S.instantiated) {
      if (cfg.rainbowLights) {
        ToggleRainbowColors(true);
      } else {
        Color c = S.current;
        c.a = 1.f;
        TweenToPillarLightColor(c);
      }
    }
    S.audioSource = nullptr;
  }

  void OnSongPreviewAudioSourceStarted(AudioSource *source) {
    auto &cfg = Config();
    if (!cfg.enableLights || !cfg.visualizeAudio) return;
    S.audioSource = source;
    S.peakAmplitude = 0.065f;
  }

  void OnLevelSelected(GlobalNamespace::BeatmapLevel *level) {
    auto &cfg = Config();
    if (!S.instantiated || !cfg.enableLights || !cfg.useCoverColor || !level) return;
    auto media = level->previewMediaData;
    if (!media) return;
    g_coverTask.emplace(SafePtr<CoverTask>(media->GetCoverSpriteAsync()));
  }

  void OnLevelCollectionDeactivated() {
    auto &cfg = Config();
    if (!S.instantiated || !cfg.enableLights || !cfg.useCoverColor) return;
    g_coverTask.reset();
    // PCVR: don't reset while the practice screen is open
    auto practices = Resources::FindObjectsOfTypeAll<GlobalNamespace::PracticeViewController *>();
    if (practices.size() > 0 && practices[0] && practices[0]->get_enabled()) return;
    TweenToUserColors();
  }
} // namespace MenuPillars::Manager
