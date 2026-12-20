#include "Engine.h"
#include "resource.h"
#pragma comment(lib, "version.lib")

void Class_Engine::Initialize()
{
#if !defined WFAS
	isSteamAPIInit = SteamAPI_Init();
#endif

	Initialize_UI_Main();
	Initialize_UI_Options();

	ReadCurrentUserPath();
	ReadCurrentLanguage();
	ReadLocalizationFiles();
	RemoveReplacedFiles();
	ReadWSE2Version();
	RefreshModulesList();
	CreateDefaultRglConfig();

	BuildLanguagesList();
	UpdateTextures();
	UpdateText();
	UpdateModPreviewImage();
}

void Class_Engine::Close()
{
#if !defined WFAS
	if (isSteamAPIInit) {
		SteamAPI_Shutdown();
		isSteamAPIInit = false;
	}
#endif
	Window_Main->close();
}

std::wstring Class_Engine::GetLastModule()
{
	std::wstring Result = L"Native";
	WCHAR Buffer[128];
	DWORD BufferSize = sizeof(Buffer);
	HKEY Key;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, REGISTRY_KEY, 0, KEY_READ, &Key) == ERROR_SUCCESS) {
		if (RegQueryValueExW(Key, L"last_module_warband", 0, NULL, (LPBYTE)Buffer, &BufferSize) == ERROR_SUCCESS)
			Result = Buffer;
		RegCloseKey(Key);
	}
	return Result;
}

void Class_Engine::SetLastModule()
{
	HKEY Key;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, REGISTRY_KEY, 0, KEY_WRITE, &Key) == ERROR_SUCCESS) {
		std::string module = GetCurrentModule();
		RegSetValueExA(Key, "last_module_warband", 0, REG_SZ, (LPBYTE)module.c_str(), (DWORD)(module.length() + 1));
		RegCloseKey(Key);
	}
}

void Class_Engine::UpdateTextures()
{
	Texture_MainBackground.loadFromMemory(Image_MainBackground, Image_MainBackground_Length);
	Texture_OptionsBackground.loadFromMemory(Image_OptionsBackground, Image_OptionsBackground_Length);
	Texture_Close.loadFromMemory(Image_Close, Image_Close_Length);
	Texture_CloseDown.loadFromMemory(Image_CloseDown, Image_CloseDown_Length);
	Texture_Minimize.loadFromMemory(Image_Minimize, Image_Minimize_Length);
	Texture_MinimizeDown.loadFromMemory(Image_MinimizeDown, Image_MinimizeDown_Length);
	Texture_Button.loadFromMemory(Image_Button, Image_Button_Length);
	Texture_Button_Hover.loadFromMemory(Image_Button_Hover, Image_Button_Hover_Length);
	Texture_Button_Down.loadFromMemory(Image_Button_Down, Image_Button_Down_Length);
	Texture_Combobox.loadFromMemory(Image_Combobox, Image_Combobox_Length);
	Texture_Combobox_Arrow.loadFromMemory(Image_Combobox_Arrow, Image_Combobox_Arrow_Length);

	tgui::Button::Ptr Button_Close = GUI_Main.get<tgui::Button>("Button_Close");
	tgui::Button::Ptr Button_Minimize = GUI_Main.get<tgui::Button>("Button_Minimize");
	tgui::ComboBox::Ptr ComboBoxModule = GUI_Main.get<tgui::ComboBox>("ComboBoxModule");
	tgui::Button::Ptr Options_Button_Close = GUI_Options.get<tgui::Button>("Button_Close");
	tgui::Button::Ptr Options_Button_Minimize = GUI_Options.get<tgui::Button>("Button_Minimize");
	tgui::Button::Ptr Button_Save = GUI_Options.get<tgui::Button>("Button_Save");
	tgui::Button::Ptr Button_Cancel = GUI_Options.get<tgui::Button>("Button_Cancel");
	tgui::ComboBox::Ptr ComboBox_Languages = GUI_Options.get<tgui::ComboBox>("ComboBox_Languages");
	tgui::ComboBox::Ptr ComboBox_EffectShaderModel = GUI_Options.get<tgui::ComboBox>("ComboBox_EffectShaderModel");
	tgui::ComboBox::Ptr ComboBox_RenderBackend = GUI_Options.get<tgui::ComboBox>("ComboBox_RenderBackend");

	Button_Save->getRenderer()->setTexture(Texture_Button);
	Button_Save->getRenderer()->setTextureHover(Texture_Button_Hover);
	Button_Save->getRenderer()->setTextureDown(Texture_Button_Down);
	Button_Cancel->getRenderer()->setTexture(Texture_Button);
	Button_Cancel->getRenderer()->setTextureHover(Texture_Button_Hover);
	Button_Cancel->getRenderer()->setTextureDown(Texture_Button_Down);
	Button_Close->getRenderer()->setTexture(Texture_Close);
	Button_Close->getRenderer()->setTextureDown(Texture_CloseDown);
	Button_Minimize->getRenderer()->setTexture(Texture_Minimize);
	Button_Minimize->getRenderer()->setTextureDown(Texture_MinimizeDown);
	Options_Button_Close->getRenderer()->setTexture(Texture_Close);
	Options_Button_Close->getRenderer()->setTextureDown(Texture_CloseDown);
	Options_Button_Minimize->getRenderer()->setTexture(Texture_Minimize);
	Options_Button_Minimize->getRenderer()->setTextureDown(Texture_MinimizeDown);
	Panel_Main->getRenderer()->setTextureBackground(Texture_MainBackground);
	Panel_Options->getRenderer()->setTextureBackground(Texture_OptionsBackground);
	ComboBoxModule->getRenderer()->setTextureBackground(Texture_Combobox);
	ComboBoxModule->getRenderer()->setTextureArrow(Texture_Combobox_Arrow);
	ComboBox_Languages->getRenderer()->setTextureBackground(Texture_Combobox);
	ComboBox_Languages->getRenderer()->setTextureArrow(Texture_Combobox_Arrow);
	ComboBox_EffectShaderModel->getRenderer()->setTextureBackground(Texture_Combobox);
	ComboBox_EffectShaderModel->getRenderer()->setTextureArrow(Texture_Combobox_Arrow);
	ComboBox_RenderBackend->getRenderer()->setTextureBackground(Texture_Combobox);
	ComboBox_RenderBackend->getRenderer()->setTextureArrow(Texture_Combobox_Arrow);


	Font_Latin = tgui::Font(RawFont_Latin, RawFont_Latin_Length);
	Font_Universal = tgui::Font(RawFont_Universal, RawFont_Universal_Length);
}

static bool IsCJKFontFile(std::string FileName)
{
	std::transform(FileName.begin(), FileName.end(), FileName.begin(), [](unsigned char Char) { return (char)std::tolower(Char); });
	for (const CHAR* Known : { "msyh", "simsun", "simhei", "msjh", "mingliu", "notosanscjk", "notoserifcjk",
		"sourcehansans", "sourcehanserif", "wqy-zenhei", "wqy-microhei", "droidsansfallback", "unifont" })
	{
		if (FileName.find(Known) != std::string::npos) return true;
	}
	return false;
}

bool Class_Engine::TryLoadCJKFont(std::string Path)
{
	std::error_code Error;
	if (!std::filesystem::exists(Path, Error) || Error) return false;
	try { Font_CJK = tgui::Font(Path); return true; }
	catch (const std::exception&) { return false; } // tgui throws when it cannot read the file as a font
}

bool Class_Engine::SearchCJKFont(std::string Directory, int MaxDepth)
{
	std::error_code Error;
	std::filesystem::recursive_directory_iterator Entry(Directory, std::filesystem::directory_options::skip_permission_denied, Error), End;
	if (Error) return false;
	for (; Entry != End; Entry.increment(Error))
	{
		if (Error) return false;
		if (Entry.depth() >= MaxDepth) Entry.disable_recursion_pending();
		if (Entry->is_directory(Error) || Error) continue;
		if (IsCJKFontFile(Entry->path().filename().string()) && TryLoadCJKFont(Entry->path().string())) return true;
	}
	return false;
}

bool Class_Engine::LoadCJKFont()
{
	if (Font_CJK) return true;
	if (CJKFontChecked) return false;
	CJKFontChecked = true;

	// Neither bundled font holds a single CJK glyph and one that does runs to ~20 MB, far too much to
	// embed, so borrow one from the system. YaHei comes first: it covers simplified and traditional
	// Chinese plus Latin and Cyrillic, so one face is enough for the whole window.
	CHAR WindowsPath[MAX_PATH];
	std::string FontsPath = (GetWindowsDirectoryA(WindowsPath, MAX_PATH) != 0) ? std::string(WindowsPath) + "\\Fonts" : "C:\\Windows\\Fonts";
	for (const CHAR* FontFile : { "\\msyh.ttc", "\\simsun.ttc", "\\msjh.ttc" })
		if (TryLoadCJKFont(FontsPath + FontFile)) return true;

	// Wine and Proton ship none of those, so search instead: first the prefix's own font folder, then
	// the Linux font directories, which Wine maps onto Z:.
	if (SearchCJKFont(FontsPath, 1)) return true;
	for (const CHAR* Root : { "Z:\\usr\\share\\fonts", "Z:\\usr\\local\\share\\fonts" })
		if (SearchCJKFont(Root, 4)) return true;
	return false;
}

std::string Class_Engine::GetLocalizedTextEntry(std::string Key)
{
	if (LocalizedText.find(Key) != LocalizedText.end()) return LocalizedText.find(Key)->second;
	return Key;
}

void Class_Engine::InitializeTextButton(tgui::Button::Ptr TguiButton) {
	TguiButton->getRenderer()->setBorders(tgui::Borders::Outline(0));
	TguiButton->getRenderer()->setBackgroundColor(tgui::Color::Transparent);
	TguiButton->getRenderer()->setBackgroundColorDown(tgui::Color::Transparent);
	TguiButton->getRenderer()->setBackgroundColorHover(tgui::Color::Transparent);
	TguiButton->getRenderer()->setBackgroundColorFocused(tgui::Color::Transparent);
	TguiButton->getRenderer()->setBackgroundColorDownFocused(tgui::Color::Transparent);
	TguiButton->setOrigin(0.5, 0.5);
	TguiButton->getRenderer()->setTextColor(tgui::Color(97, 70, 43));
	TguiButton->getRenderer()->setTextColorHover(tgui::Color(159, 52, 35));
	TguiButton->getRenderer()->setTextColorDown(tgui::Color(159, 52, 35));
	TguiButton->getRenderer()->setTextOutlineThickness(0.17f * ScaleFactor);
}

void Class_Engine::ReadCurrentUserPath()
{
	HRESULT Result1 = SHGetFolderPath(0, CSIDL_MYDOCUMENTS, 0, 0, CurentDocumentsPath);
	if (Result1 != S_OK) DisplayErrorMessageMain("Error - could not open Documents folder. ");
	HRESULT Result2 = SHGetFolderPath(0, CSIDL_APPDATA, 0, 0, CurentAppdataPath);
	if (Result2 != S_OK) DisplayErrorMessageMain("Error - could not open Appdata folder. ");
	else try { if (!std::filesystem::is_directory(std::filesystem::path(CurentAppdataPath + std::string(MB_NAME_PATH)))) std::filesystem::create_directory(std::filesystem::path(CurentAppdataPath + std::string(MB_NAME_PATH))); }
	catch (const std::exception& Exception) { DisplayErrorMessageMain("Error (unhandled exception in ReadCurrentUserPath) - ''" + std::string(Exception.what()) + "''. ");  }
}

void Class_Engine::ReadCurrentLanguage()
{
	std::ifstream File_language(std::string(CurentAppdataPath) + MB_LANGUAGE);
	if (File_language.good())
	{
		try { std::getline(File_language, CurrentLanguage); }
		catch (const std::exception& Exception) { DisplayErrorMessageMain("Error (unhandled exception in ReadCurrentLanguage) - ''" + std::string(Exception.what()) + "''. "); }
		File_language.close();
	}
}

void Class_Engine::ReadLocalizationFile(std::string FileName)
{
	std::ifstream File(std::string("languages\\" + CurrentLanguage + "\\" + FileName));
	if (!File.good()) return;
	std::string Line;
	bool FirstLine = true;
	try { while (std::getline(File, Line)) {
			if (FirstLine) { // editors on Windows like to save these files with a BOM
				if (Line.compare(0, 3, "\xEF\xBB\xBF") == 0) Line.erase(0, 3);
				FirstLine = false;
			}
			std::string::size_type Position = Line.find('|');
			if (Position != std::string::npos)
			{
				LocalizedText.insert(std::pair(Line.substr(0, Position), Line.substr(Position + 1)));
			}
		}
	} catch (const std::exception& Exception) { DisplayErrorMessageMain("Error (unhandled exception in ReadLocalizationFile) - ''" + std::string(Exception.what()) + "''. "); }
	File.close();
}

void Class_Engine::ReadLocalizationFiles()
{
	LocalizedText.clear();
	// wse2.csv belongs to WSE2, ui.csv to the game, so wse2.csv is read first: insert() keeps the first value.
	ReadLocalizationFile("wse2.csv");
	ReadLocalizationFile("ui.csv");
	FillMissingLocalizationKeys();
}

void Class_Engine::UpdateModPreviewImage()
{
	tgui::Picture::Ptr Picture_ModPreview = GUI_Main.get<tgui::Picture>("Picture_ModPreview");
	std::string currentModule = GetCurrentModule();

#if defined WFAS
	Texture_ModPreview.loadFromFile("Modules\\" + currentModule + "\\main.bmp");
#else
	if (IsItemFromWorkshop(currentModule))
	{
		Texture_ModPreview.loadFromFile(getPathOfWorkshopItem(currentModule) + "\\main.bmp");
	}
	else
	{
		Texture_ModPreview.loadFromFile("Modules\\" + currentModule + "\\main.bmp");
	}
#endif

	Picture_ModPreview->getRenderer()->setTexture(Texture_ModPreview);
}

void Class_Engine::BuildLanguagesList()
{
	tgui::ComboBox::Ptr ComboBox_Languages = GUI_Options.get<tgui::ComboBox>("ComboBox_Languages");
	std::string Path = "languages\\";
	try {
		if (!std::filesystem::is_directory(std::filesystem::path(L"languages\\"))) {
			DisplayErrorMessageMain("Error - languages folder not found. ");
			return;
		}
		for (const auto& Entry : std::filesystem::directory_iterator(Path)) {
			std::string entryPath = Entry.path().generic_string();
			std::size_t Pos = entryPath.rfind("/");
			if (Pos != std::string::npos && std::filesystem::exists(entryPath + "/uimain.csv")) {
				std::string langId = entryPath.substr(Pos + 1);
				ComboBox_Languages->addItem(GetLanguageNameById(langId), langId);
			}
		}
	} catch (const std::exception& Exception) { DisplayErrorMessageMain("Error (unhandled exception in BuildLanguagesList) - ''" + std::string(Exception.what()) + "''. "); }
	ComboBox_Languages->setSelectedItemById(CurrentLanguage);
}

void Class_Engine::ChangeLanguage()
{
	tgui::ComboBox::Ptr ComboBox_Languages = GUI_Options.get<tgui::ComboBox>("ComboBox_Languages");
	CurrentLanguage = ComboBox_Languages->getSelectedItemId().toStdString();
	std::ofstream File_language(std::string(CurentAppdataPath) + MB_LANGUAGE);
	if (File_language.good())
	{
		File_language << CurrentLanguage;
		File_language.close();
	}
	ReadLocalizationFiles();
	UpdateText();
}

std::string Class_Engine::GetLanguageNameById(std::string LanguageId)
{

	if (LanguageId == "en") {
		return u8"English";
	}
	if (LanguageId == "ru") {
		return u8"Русский";
	}
	if (LanguageId == "de") {
		return u8"Deutsch";
	}
	if (LanguageId == "fr") {
		return u8"Français";
	}
	if (LanguageId == "cz") {
		return u8"Čeština";
	}
	if (LanguageId == "hu") {
		return u8"Magyar";
	}
	if (LanguageId == "es") {
		return u8"Español";
	}
	if (LanguageId == "tr") {
		return u8"Türkçe";
	}
	if (LanguageId == "pl") {
		return u8"Polski";
	}
	if (LanguageId == "cns") {
		return u8"Chinese (simplified)";
	}
	if (LanguageId == "cnt") {
		return u8"Chinese (traditional)";
	}
	return LanguageId;
}

// The version resource of the installed WSE2 executable, in the four digit form, or empty
// for executables built before WSE2 carried one.
std::wstring Class_Engine::ReadExecutableVersion()
{
	const char* Executables[] = { EXECUTABLE, EXECUTABLE_X64, EXECUTABLE_DEDICATED };
	for (const char* Executable : Executables) {
		std::wstring Path = GetLauncherDirectory() + L"\\" + wstring_Converter.from_bytes(Executable);
		DWORD Size = GetFileVersionInfoSizeW(Path.c_str(), NULL);
		if (Size == 0) continue;

		std::vector<BYTE> Data(Size);
		VS_FIXEDFILEINFO* Info = NULL;
		UINT InfoSize = 0;
		if (!GetFileVersionInfoW(Path.c_str(), 0, Size, Data.data()) || !VerQueryValueW(Data.data(), L"\\", (LPVOID*)&Info, &InfoSize) || Info == NULL || InfoSize < sizeof(VS_FIXEDFILEINFO)) continue;

		WORD Parts[4] = { HIWORD(Info->dwFileVersionMS), LOWORD(Info->dwFileVersionMS), HIWORD(Info->dwFileVersionLS), LOWORD(Info->dwFileVersionLS) };
		std::wstring Version;
		for (WORD Part : Parts) if (Part <= 9) Version += (wchar_t)(L'0' + Part);
		if (Version.length() == 4) return Version;
	}
	return L"";
}

void Class_Engine::ReadWSE2Version()
{
	// The executable knows its own version even before the game has ever run. Older
	// ones leave rgl_log.txt and the version the launcher last installed to go by.
	WSE2Version = ReadExecutableVersion();
	bool VersionIsKnown = WSE2Version != L"";

	std::ifstream File_rgl_log;
	if (!VersionIsKnown) File_rgl_log.open("rgl_log.txt");
	std::string Line;
	if (File_rgl_log.good())
	{
		for (size_t i = 0; i < 5; i++)
		{
			try { std::getline(File_rgl_log, Line); }
			catch (const std::exception& Exception) { DisplayErrorMessageMain("Error (unhandled exception in ReadWSE2Version) - ''" + std::string(Exception.what()) + "''. "); continue; }
			auto Pos = Line.find(u8"WSE2 version:");
			if (Pos != std::string::npos) {
				for (size_t j = 0; j < 3; j++) {
					auto Next = Line.find_first_of(u8" ", Pos + 1);
					if (Next == std::string::npos) { Pos = std::string::npos; break; }
					Pos = Next;
				}
				if (Pos != std::string::npos && Pos + 1 + 4 <= Line.length())
					WSE2Version = wstring_Converter.from_bytes(Line.substr(Pos + 1, 4));
				break;
			}
		}
		File_rgl_log.close();
	}

	WCHAR Buffer[32];
	DWORD BufferSize = sizeof(Buffer);
	HKEY Key1;
	if (!VersionIsKnown && RegOpenKeyExW(HKEY_CURRENT_USER, REGISTRY_KEY, 0, KEY_READ, &Key1) == ERROR_SUCCESS) {
		ULONG Error = RegQueryValueExW(Key1, L"wse2_version", 0, NULL, (LPBYTE)Buffer, &BufferSize);
		if (Error == ERROR_SUCCESS && (bool)std::iswdigit(Buffer[0]) && (WSE2Version == L"" || IsCurrentVersionOlderThan(Buffer))) WSE2Version = Buffer;
		RegCloseKey(Key1);
	}
	if (WSE2Version != L"") {
		HKEY Key2;
		if (RegOpenKeyExW(HKEY_CURRENT_USER, REGISTRY_KEY, 0, KEY_WRITE, &Key2) == ERROR_SUCCESS) {
			RegSetValueExW(Key2, L"wse2_version", 0, REG_SZ, (LPBYTE)WSE2Version.c_str(), (DWORD)((wcslen(WSE2Version.c_str()) + 1) * sizeof(wchar_t)));
			RegCloseKey(Key2);
		}
	}

	if (WSE2Version != L"") {
		WSE2VersionWithDots = WSE2Version;
		for (size_t i = 1; i < 4; i++)  WSE2VersionWithDots.insert(i * 2 - 1, L".");
	}
	tgui::Label::Ptr Label_WSE2Version = GUI_Main.get<tgui::Label>("Label_WSE2Version");
	if (WSE2VersionWithDots != L"") Label_WSE2Version->setText(wstring_Converter.to_bytes(L"WSE2 ver. " + WSE2VersionWithDots));
}

Class_Engine::~Class_Engine()
{
	Current_UpdateCommand.store(UpdateCommand_Stop);
	if (UpdateThread_future.valid()) UpdateThread_future.wait();
#if !defined WFAS
	for (int i = 0; i < m_numWorkshopItems; i++) {
		delete m_workshopItems[i];
		m_workshopItems[i] = nullptr;
	}
#endif
}

void Class_Engine::DisplayErrorMessageMain(std::string ErrorMessage)
{
	tgui::Label::Ptr Label_Message1 = GUI_Main.get<tgui::Label>("Label_Message1");
	Label_Message1->setText(Label_Message1->getText() + ErrorMessage);
}

void Class_Engine::DisplayErrorMessageOptions(std::string ErrorMessage)
{
	tgui::Label::Ptr Label_Message1 = GUI_Options.get<tgui::Label>("Label_Message1");
	Label_Message1->setText(Label_Message1->getText() + ErrorMessage);
}

void Class_Engine::CreateDefaultRglConfig()
{
	struct stat StatBuffer;
	if (stat(std::string((CurentDocumentsPath) + std::string(RGL_CONFIG)).c_str(), &StatBuffer) != 0) {
		// default_rgl_config.ini, built into the exe by WSE2_Launcher.rc.
		HRSRC Resource = FindResource(NULL, MAKEINTRESOURCE(IDR_DEFAULT_RGL_CONFIG), RT_RCDATA);
		HGLOBAL Loaded = Resource ? LoadResource(NULL, Resource) : NULL;
		const char* Text = Loaded ? static_cast<const char*>(LockResource(Loaded)) : nullptr;
		if (Text == nullptr) return;
		std::ofstream File_RglConfig(std::string((CurentDocumentsPath) + std::string(RGL_CONFIG)).c_str(), std::ios::binary);
		if (File_RglConfig.good())
		{
			File_RglConfig.write(Text, SizeofResource(NULL, Resource));
			File_RglConfig.close();
		}
	}
}