#pragma once
#include "Global.h"
#include <windows.h>

namespace Zip { class Archive; }

#if !defined WFAS
class steamWorkshopItem
{
public:
	std::string m_moduleName;
	std::string m_modulePath;
	bool m_detailsLoaded;
	CCallResult<steamWorkshopItem, SteamUGCRequestUGCDetailsResult_t> m_steamCallResultUGCDetails;

public:
	steamWorkshopItem();
	void OnUGCDetailsResult(SteamUGCRequestUGCDetailsResult_t* pCallback, bool bIOFailure);
};
#endif

class Class_Engine {
public:
	void Start();
	~Class_Engine();
private:
	float ScaleFactor = 1.0f;
	int Scaled(int px) { return static_cast<int>(px * ScaleFactor); }
	void DetectDPIScale();
	std::shared_ptr<sf::RenderWindow> Window_Main = nullptr, Window_Options = nullptr;
	std::shared_ptr<tgui::Panel> Panel_Main = nullptr, Panel_Options = nullptr;
	tgui::Gui GUI_Main, GUI_Options;
	tgui::ComboBox::Ptr ComboBoxModule;
	void Initialize();
	void Initialize_UI_Main();
	void Initialize_UI_Options();
	void Runtime();
	void Interact_Main();
	void Interact_Options();
	void LaunchGame(ExeType);
	void Button_Launch_onClick();
	void Button_Launch_x64_onClick();
	void Button_Launch_Dedicated_onClick();
	void Button_Options_onClick();
	void RefreshModulesList();
	void SetWindowTransparency();
	void UpdateTextures();
	void UpdateText();
	void InitializeTextButton(tgui::Button::Ptr);
	void ReadCurrentUserPath();
	void ReadCurrentLanguage();
	bool LoadCJKFont();
	bool TryLoadCJKFont(std::string Path);
	bool SearchCJKFont(std::string Directory, int MaxDepth);
	void ReadLocalizationFile(std::string FileName);
	void ReadLocalizationFiles();
	void BuildLanguagesList();
	void ChangeLanguage();
	void Close();
	void CancelChanges();
	void UpdateModPreviewImage();
	void FillMissingLocalizationKeys();
	void MoveWindow_Main();
	void MoveWindow_Options();
	void ReadWSE2Version();
	std::wstring ReadExecutableVersion();
	void SetLastModule();
	void UpdateThread();
	void CheckForUpdates();
	void InstallUpdate();
	bool DownloadUpdate(const std::wstring&);
	bool ExtractUpdate(const std::wstring&);
	void FailUpdate(std::string);
	void RefreshUpdateWidgets();
	void SetUpdateProgressText(std::string);
	void RestartLauncher();
	void RemoveReplacedFiles();
	std::wstring GetLauncherPath();
	std::wstring GetLauncherDirectory();
	void DisplayErrorMessageMain(std::string);
	void DisplayErrorMessageOptions(std::string);
	void CreateDefaultRglConfig();
	bool UpdateOptions();
	bool ApplyOptions();
	std::atomic<bool> UpdateThread_IsRunning{false};
	bool IsCurrentVersionOlderThan(std::wstring);
	std::mutex UpdateThread_Mutex;
	std::atomic<UpdateState> Current_UpdateState{UpdateState_None};
	std::atomic<UpdateCommand> Current_UpdateCommand{UpdateCommand_None};
	std::future<void> UpdateThread_future;
	std::string UpdateProgressText;
	std::wstring LatestVersion = L"";
	std::wstring LatestDownloadUrl = L"";
	// The archive digest that every download is checked against. Empty means no
	// trustworthy digest was available, so the update must not be installed.
	std::string LatestArchiveSha256;
	bool WSE2IsInstalled = false;
	bool LauncherWasReplaced = false;
	// The fastest download source measured this session, and whether it has been measured
	// yet. PreferredSource may be empty when the direct connection won; SourceChosen is
	// the flag that says a measurement happened, so never test PreferredSource.empty().
	std::wstring PreferredSource = L"";
	bool SourceChosen = false;
	std::string GetLanguageNameById(std::string);
	std::string GetLocalizedTextEntry(std::string);
	std::wstring GetLastModule();
	std::wstring WSE2VersionWithDots = L"";
	std::wstring WSE2Version = L"";
	std::string GetCurrentModule();
	std::vector<std::string> Modules;
	sf::Texture Texture_Options, Texture_MainBackground, Texture_OptionsBackground, Texture_ModPreview, Texture_Close, Texture_CloseDown, Texture_Minimize, Texture_MinimizeDown, Texture_Button, Texture_Button_Hover, Texture_Button_Down, Texture_Combobox, Texture_Combobox_Arrow;
	std::map<std::string, std::string> Options;
	std::map<std::string, std::string> LocalizedText;
	tgui::Font Font_Latin, Font_Universal, Font_CJK;
	bool CJKFontChecked = false;
	std::string CurrentLanguage = "en", PreviousLanguage = "en";
	int MoveBar_X = -1, MoveBar_Y = 0, Options_MoveBar_X = -1, Options_MoveBar_Y = 0;
	CHAR CurentDocumentsPath[MAX_PATH] = "";
	CHAR CurentAppdataPath[MAX_PATH] = "";
	std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> wstring_Converter;
	bool isSteamAPIInit = false;
#if !defined WFAS
	int m_numWorkshopItems = 0;
	steamWorkshopItem* m_workshopItems[255] = {};
	bool IsItemFromWorkshop(const std::string& name);
	std::string getPathOfWorkshopItem(const std::string& name);
#endif
};

#if defined WFAS
#define MB_NAME "Mount&Blade WFaS WSE2"
#define REGISTRY_KEY L"SOFTWARE\\MountAndBladeWarbandWFASKeys"
#define EXECUTABLE "mb_wfas_wse2.exe"
#define EXECUTABLE_X64 "mb_wfas_wse2_x64.exe"
#define EXECUTABLE_DEDICATED "mb_wfas_wse2_dedicated.exe"
#define UPDATE_ASSET "WSE2_WFaS.zip"
#else
#define MB_NAME "Mount&Blade Warband WSE2"
#define REGISTRY_KEY L"SOFTWARE\\MountAndBladeWarbandKeys"
#define EXECUTABLE "mb_warband_wse2.exe"
#define EXECUTABLE_X64 "mb_warband_wse2_x64.exe"
#define EXECUTABLE_DEDICATED "mb_warband_wse2_dedicated.exe"
#define UPDATE_ASSET "WSE2.zip"
#endif

#define MB_NAME_PATH "/" MB_NAME
#define RGL_CONFIG "/" MB_NAME "/rgl_config.ini"
#define RGL_CONFIG_TEMP "/" MB_NAME "/rgl_config_temp.ini"
#define MB_LANGUAGE "\\" MB_NAME "\\language.txt"
#define MB_VERSION "\\" MB_NAME "\\version.txt"
#define UPDATE_API_URL L"https://api.github.com/repos/Ruslan-700/WSE2-Releases/releases/latest"
#define REPLACED_FILE_SUFFIX L".wse2old"
#define UPDATE_DOWNLOAD_URL L"https://github.com/Ruslan-700/WSE2-Releases/releases/download/"

// API sources, in request order. The empty prefix is the direct GitHub connection and is
// tried first; the mirrors are only asked after it fails or times out. Two lists, because
// the API is only carried by mirrors that forward any path: ghfast.top and ghproxy.net
// serve files only and answer 403 to api.github.com.
#define UPDATE_API_MIRRORS { L"", L"https://gh-proxy.org/", L"https://gh-proxy.com/" }
// Download sources, in probe order. The empty prefix is the direct GitHub connection and
// stays one of the candidates: every entry is measured and the fastest one is tried
// first. All entries also carry github.com release downloads.
#define UPDATE_DOWNLOAD_MIRRORS { L"https://gh-proxy.org/", L"https://gh-proxy.com/", L"https://ghfast.top/", L"https://ghproxy.net/", L"" }
