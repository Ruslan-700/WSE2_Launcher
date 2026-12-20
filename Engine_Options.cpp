#include "Engine.h"
#include <set>
#include <algorithm>
#include <vector>

namespace
{
	// The settings this window edits, and the section the engine reads each one from.
	// The engine ignores a key that stands in any other section.
	const std::map<std::string, std::string> OptionSections = {
		{ "bOnDemandTextures", "Graphics" },
		{ "bUseWSE2Effect", "Graphics" },
		{ "iEffectShaderModel", "Graphics" },
		{ "iRenderBackend", "Graphics" },
		{ "bSound", "Sound" },
		{ "bMusic", "Sound" },
	};

	std::string Trim(const std::string& Text)
	{
		const char* Spaces = " \t\r\n";
		std::string::size_type First = Text.find_first_not_of(Spaces);
		if (First == std::string::npos) return "";
		return Text.substr(First, Text.find_last_not_of(Spaces) - First + 1);
	}

	// Splits a line the way the engine's own reader does. A section header updates Section and returns true.
	// Otherwise Key is empty unless the line is a setting.
	bool ParseLine(const std::string& Line, std::string& Section, std::string& Key, std::string& Value)
	{
		Key.clear();
		Value.clear();
		std::string Text = Trim(Line.compare(0, 3, "\xEF\xBB\xBF") == 0 ? Line.substr(3) : Line);
		if (!Text.empty() && Text.front() == '[') {
			if (Text.back() != ']') return false;
			Section = Trim(Text.substr(1, Text.size() - 2));
			return true;
		}
		Text = Text.substr(0, (std::min)(Text.find_first_of("#;"), Text.find("//")));
		std::string::size_type Position = Text.find('=');
		if (Position != std::string::npos) {
			Key = Trim(Text.substr(0, Position));
			Value = Trim(Text.substr(Position + 1));
		}
		return false;
	}
}

bool Class_Engine::UpdateOptions()
{
	Options.clear();
	std::ifstream File_rgl_config(std::string(CurentDocumentsPath) + RGL_CONFIG);
	std::string Line, Section, Key, Value;
	if (File_rgl_config.is_open()) {
		while (std::getline(File_rgl_config, Line))
		{
			if (ParseLine(Line, Section, Key, Value)) continue;
			auto Known = OptionSections.find(Key);
			if (Known != OptionSections.end() && Known->second == Section) Options.insert_or_assign(Key, Value);
		}
		File_rgl_config.close();
		const std::map<std::string, std::string> FileOptions = Options;

		tgui::CheckBox::Ptr Checkbox_OnDemandTextures = GUI_Options.get<tgui::CheckBox>("Checkbox_OnDemandTextures");
		tgui::CheckBox::Ptr Checkbox_Sound = GUI_Options.get<tgui::CheckBox>("Checkbox_Sound");
		tgui::CheckBox::Ptr Checkbox_Music = GUI_Options.get<tgui::CheckBox>("Checkbox_Music");
		tgui::CheckBox::Ptr Checkbox_UseWSE2Effect = GUI_Options.get<tgui::CheckBox>("Checkbox_UseWSE2Effect");
		tgui::ComboBox::Ptr ComboBox_EffectShaderModel = GUI_Options.get<tgui::ComboBox>("ComboBox_EffectShaderModel");
		tgui::ComboBox::Ptr ComboBox_RenderBackend = GUI_Options.get<tgui::ComboBox>("ComboBox_RenderBackend");
		auto getOpt = [&](const std::string& key) -> std::string {
			auto it = Options.find(key);
			return it != Options.end() ? it->second : "";
		};
		Checkbox_OnDemandTextures->setChecked(getOpt("bOnDemandTextures") == "true");
		Checkbox_Sound->setChecked(getOpt("bSound") == "false");
		Checkbox_Music->setChecked(getOpt("bMusic") == "false");
		// A config without these keys predates them; show the engine's defaults: effect on, shader model 0 (auto).
		Checkbox_UseWSE2Effect->setChecked(getOpt("bUseWSE2Effect") != "false");
		std::string EffectShaderModel = getOpt("iEffectShaderModel");
		if (EffectShaderModel.empty()) EffectShaderModel = "0";
		if (!ComboBox_EffectShaderModel->containsId(EffectShaderModel)) ComboBox_EffectShaderModel->addItem(EffectShaderModel, EffectShaderModel);
		ComboBox_EffectShaderModel->setSelectedItemById(EffectShaderModel);
		// The engine's default is 1, auto; a value this launcher does not know shows as itself.
		std::string RenderBackend = getOpt("iRenderBackend");
		if (RenderBackend.empty()) RenderBackend = "1";
		if (!ComboBox_RenderBackend->containsId(RenderBackend)) ComboBox_RenderBackend->addItem(RenderBackend, RenderBackend);
		ComboBox_RenderBackend->setSelectedItemById(RenderBackend);

		// Setting the widgets above runs their handlers, which write into Options; undo that,
		// so only what the user changes is saved, and a key the file lacks is not added by merely showing it.
		Options = FileOptions;

		return true;
	}
	else {
		DisplayErrorMessageMain("Error - could not open rgl_config.ini. ");
		return false;
	}
}

bool Class_Engine::ApplyOptions()
{
	std::string Line, Section, Key, Value;
	std::ifstream File_rgl_config(std::string(CurentDocumentsPath) + RGL_CONFIG);
	std::remove(std::string(std::string(CurentDocumentsPath) + RGL_CONFIG_TEMP).c_str());
	std::ofstream OutputFile_rgl_config(std::string(CurentDocumentsPath) + RGL_CONFIG_TEMP);
	if (File_rgl_config.is_open() && OutputFile_rgl_config) {
		std::vector<std::string> Lines;
		std::set<std::string> PresentKeys;
		while (std::getline(File_rgl_config, Line))
		{
			Lines.push_back(Line);
			if (ParseLine(Line, Section, Key, Value)) continue;
			auto Known = OptionSections.find(Key);
			if (Known != OptionSections.end() && Known->second == Section) PresentKeys.insert(Key);
		}

		// Keys the file does not have yet, such as ones a newer WSE2 reads, by the section they belong in.
		std::map<std::string, std::vector<std::string>> MissingLines;
		for (const auto& Pair : Options) {
			if (PresentKeys.find(Pair.first) == PresentKeys.end()) MissingLines[OptionSections.at(Pair.first)].push_back(Pair.first + '=' + Pair.second);
		}

		Section.clear();
		for (const std::string& FileLine : Lines)
		{
			if (ParseLine(FileLine, Section, Key, Value)) {
				OutputFile_rgl_config << FileLine << std::endl;
				auto Missing = MissingLines.find(Section);
				if (Missing != MissingLines.end()) {
					for (const std::string& MissingLine : Missing->second) OutputFile_rgl_config << MissingLine << std::endl;
					MissingLines.erase(Missing);
				}
				continue;
			}
			auto Known = OptionSections.find(Key);
			if (Known != OptionSections.end()) {
				// Earlier launchers added missing keys at the end of the file, under whatever section was last.
				if (Known->second != Section) continue;
				auto Pair = Options.find(Key);
				if (Pair != Options.end() && Pair->second != Value) {
					OutputFile_rgl_config << Key << '=' << Pair->second << std::endl;
					continue;
				}
			}
			OutputFile_rgl_config << FileLine << std::endl;
		}
		for (const auto& Missing : MissingLines) {
			OutputFile_rgl_config << '[' << Missing.first << ']' << std::endl;
			for (const std::string& MissingLine : Missing.second) OutputFile_rgl_config << MissingLine << std::endl;
		}
		File_rgl_config.close();
		OutputFile_rgl_config.close();
		std::string configPath = std::string(CurentDocumentsPath) + RGL_CONFIG;
		std::string tempPath = std::string(CurentDocumentsPath) + RGL_CONFIG_TEMP;
		if (std::remove(configPath.c_str()) != 0 || std::rename(tempPath.c_str(), configPath.c_str()) != 0) {
			DisplayErrorMessageOptions("Error - could not write to rgl_config.ini. ");
			return false;
		}
		return true;
	}
	else {
		DisplayErrorMessageOptions("Error - could not write to rgl_config.ini. ");
		return false;
	}
}
