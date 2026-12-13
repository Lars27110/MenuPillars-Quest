#include "main.hpp"

#include "PillarsManager.hpp"
#include "PluginConfig.hpp"
#include "SettingsUI.hpp"

#include "GlobalNamespace/LevelCollectionViewController.hpp"
#include "GlobalNamespace/MainMenuViewController.hpp"
#include "GlobalNamespace/SongPreviewPlayer.hpp"
#include "System/Action.hpp"
#include "UnityEngine/AudioClip.hpp"
#include "UnityEngine/AudioSource.hpp"

#include "bsml/shared/BSML.hpp"
#include "custom-types/shared/register.hpp"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};
// Stores the ID and version of our mod, and is sent to
// the modloader upon startup

// Loads the config from disk using our modInfo, then returns it for use
Configuration &getConfig() {
  static Configuration config(modInfo);
  return config;
}

using namespace GlobalNamespace;

// ---- Zenject "Location.Menu" installer equivalent: runs once each time the main menu is created ----
MAKE_HOOK_MATCH(MainMenuViewController_DidActivate, &MainMenuViewController::DidActivate, void, MainMenuViewController *self,
                bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling) {
  MainMenuViewController_DidActivate(self, firstActivation, addedToHierarchy, screenSystemEnabling);
  if (firstActivation) {
    PaperLogger.info("Main menu created, initializing pillars");
    MenuPillars::Manager::Init();
  }
}

// ---- SongPreviewPlayerPatch (CrossfadeTo postfix) ----
using CrossfadeToFn = void (SongPreviewPlayer::*)(UnityEngine::AudioClip *, float, float, float, bool, System::Action *);
MAKE_HOOK_MATCH(SongPreviewPlayer_CrossfadeTo, static_cast<CrossfadeToFn>(&SongPreviewPlayer::CrossfadeTo), void, SongPreviewPlayer *self,
                UnityEngine::AudioClip *audioClip, float musicVolume, float startTime, float duration, bool isDefault,
                System::Action *onFadeOutCallback) {
  SongPreviewPlayer_CrossfadeTo(self, audioClip, musicVolume, startTime, duration, isDefault, onFadeOutCallback);

  auto controllers = self->_audioSourceControllers;
  int channel = self->_activeChannel;
  if (!controllers || channel < 0 || channel >= static_cast<int>(controllers.size())) return;
  UnityEngine::AudioSource *source = controllers[channel]->audioSource;
  if (!source) return;

  if (isDefault) MenuPillars::Manager::OnDefaultAudioSourceStarted(source);
  else MenuPillars::Manager::OnSongPreviewAudioSourceStarted(source);
}

// ---- CoverColorManager events ----
MAKE_HOOK_MATCH(LevelCollectionViewController_HandleLevelCollectionTableViewDidSelectLevel,
                &LevelCollectionViewController::HandleLevelCollectionTableViewDidSelectLevel, void, LevelCollectionViewController *self,
                LevelCollectionTableView *tableView, BeatmapLevel *level) {
  LevelCollectionViewController_HandleLevelCollectionTableViewDidSelectLevel(self, tableView, level);
  MenuPillars::Manager::OnLevelSelected(level);
}

MAKE_HOOK_MATCH(LevelCollectionViewController_DidDeactivate, &LevelCollectionViewController::DidDeactivate, void,
                LevelCollectionViewController *self, bool removedFromHierarchy, bool screenSystemDisabling) {
  LevelCollectionViewController_DidDeactivate(self, removedFromHierarchy, screenSystemDisabling);
  MenuPillars::Manager::OnLevelCollectionDeactivated();
}

// Called at the early stages of game loading
MOD_EXTERN_FUNC void setup(CModInfo *info) noexcept {
  *info = modInfo.to_c();

  getConfig().Load();
  MenuPillars::Config().Load();

  // File logging
  Paper::Logger::RegisterFileContextId(PaperLogger.tag);

  PaperLogger.info("Completed setup!");
}

// Called later on in the game loading - a good time to install function hooks
MOD_EXTERN_FUNC void late_load() noexcept {
  il2cpp_functions::Init();
  custom_types::Register::AutoRegister();

  PaperLogger.info("Installing hooks...");
  INSTALL_HOOK(PaperLogger, MainMenuViewController_DidActivate);
  INSTALL_HOOK(PaperLogger, SongPreviewPlayer_CrossfadeTo);
  INSTALL_HOOK(PaperLogger, LevelCollectionViewController_HandleLevelCollectionTableViewDidSelectLevel);
  INSTALL_HOOK(PaperLogger, LevelCollectionViewController_DidDeactivate);
  PaperLogger.info("Installed all hooks!");

  MenuPillars::UI::Register();
}
