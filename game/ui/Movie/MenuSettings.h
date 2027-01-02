#pragma once
#include "Startup.h"
#include "ParseDouble.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <charconv>
#include <sstream>
#include <iomanip>
#include <locale>
#include <set>

namespace icarus::movie {
// What the option screens show and change. Names, starting values and ranges are those of
// DXHRDC.exe (registered variables, its display defaults and the ranges in globaldatabase.drm).
// Movie values are normalized; persistence and engine consumers use physical values.
class MenuSettings {
	struct Setting {
		double value, low, high; // stored value, and the part of it a slider shows as 0 to 100
		bool boolean = false;
		bool whole = false;
	};
	std::map<std::string, Setting> settings{
		{"SFXVolume", {128, 0, 100, false, true}}, // volumes are shown as they are, 0 to 128
		{"MusicVolume", {128, 0, 100, false, true}},
		{"DialogVolume", {128, 0, 100, false, true}},
		{"Brightness", {0.05, 0.01, 0.1}},
		{"Contrast", {0.5, 0.2, 0.8}},
		{"XAxisSensibility", {100, 50, 200, false, true}},
		{"YAxisSensibility", {100, 50, 200, false, true}},
		{"MouseSensitivity", {64, 1, 255, false, true}},
		{"MouseXSensitivity", {64, 1, 255, false, true}},
		{"MouseYSensitivity", {64, 1, 255, false, true}},
		{"Subtitle", {1, 0, 1, true}},
		{"InvertYAxis", {0, 0, 1, true}},
		{"AimAssist", {1, 0, 1, true}},
		{"ControllerVibration", {1, 0, 1, true}},
		{"InventoryAutoArrangeDisable", {1, 0, 1, true}}, // the game stores and returns the opposite
		{"ShowPrompts", {1, 0, 1, true}},
		{"HoldToStayInCover", {1, 0, 1, true}},
		{"ObjectHighlight", {1, 0, 1, true}},
		{"ObjectiveLocator", {1, 0, 1, true}},
		{"Commentary", {0, 0, 1, true}},
		{"ShowReticle", {1, 0, 1, true}},
		{"FOV", {75, 75, 575, false, true}}, // the movie counts steps of five degrees from 75
	};

    uint64_t version=0;
public:
    // Camera projection consumes vertical radians; the option is horizontal degrees.
    float verticalFov(float aspect)const{return float(2*std::atan(std::tan(value("FOV")*3.14159265358979323846/360)/std::max(aspect,.01f)));}
    float mouseGain(bool y)const{return float(value("MouseSensitivity")/64*value(y?"MouseYSensitivity":"MouseXSensitivity")/64*(y&&value("InvertYAxis")?-1:1));}
    uint64_t revision()const{return version;}
    double value(const std::string& name)const{return settings.at(name).value;}
    std::string encode()const {
        std::ostringstream out;out.imbue(std::locale::classic());out<<"icarus-settings 1\n"<<std::setprecision(17);
        for(const auto& item:settings)out<<item.first<<"="<<item.second.value<<"\n";
        out<<"Difficulty="<<difficulty<<"\n";return out.str();
    }
    bool decode(const std::string& bytes,std::string& error){
        error.clear();if(bytes.size()>16384){error="settings file exceeds budget";return false;}
        std::istringstream input(bytes);std::string line;if(!std::getline(input,line)){error="empty settings file";return false;}if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line!="icarus-settings 1"){error="unsupported settings format";return false;}
        MenuSettings next;std::set<std::string> seen;
        while(std::getline(input,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty())continue;auto eq=line.find('=');if(eq==std::string::npos){error="invalid settings assignment";return false;}
            auto name=line.substr(0,eq),text=line.substr(eq+1);double number=0;auto read=parseDouble(text.data(),text.data()+text.size(),number);
            if(!seen.insert(name).second||read.ec!=std::errc()||read.ptr!=text.data()+text.size()||!std::isfinite(number)){error="invalid or duplicate setting: "+name;return false;}
            if(name=="Difficulty"){if(number<1||number>3||std::floor(number)!=number){error="invalid saved difficulty";return false;}next.difficulty=unsigned(number);continue;}
            auto found=next.settings.find(name);if(found==next.settings.end()){error="unknown saved setting: "+name;return false;}const auto& range=found->second;
            double high=name=="FOV"?100:name.find("Volume")!=std::string::npos?128:range.high;
            if(number<range.low||number>high||(range.boolean&&(number!=0&&number!=1))||(range.whole&&std::floor(number)!=number)){error="saved setting outside range: "+name;return false;}
            found->second.value=number;
        }
        next.version=version+1;*this=std::move(next);return true;
    }
	unsigned difficulty = 2; // 1 to 3

	// False if the name is not a setting. A wrong call also sets the error.
	bool call(const std::string &name, const std::vector<MovieValue> &args, MovieValue &result, std::string &error) {
		if (name == "getDifficultyLevel") {
			result = MovieValue(double(difficulty));
			return true;
		}
		const bool set = name.compare(0, 3, "Set") == 0 || name == "setDifficultyLevel";
		if (!set && name.compare(0, 3, "Get") != 0) return false;
		const auto found = name == "setDifficultyLevel" ? settings.end() : settings.find(name.substr(3));
		if (found == settings.end() && name != "setDifficultyLevel") return false;
		if (!set) {
			const auto &setting = found->second;
			result = setting.boolean ? MovieValue(setting.value != 0)
				: MovieValue((setting.value - setting.low) / (setting.high - setting.low) * 100);
			return true;
		}
		if (args.size() != 1) {
			error = "Config_" + name + " needs one value";
			return false;
		}
		// Option screens send undefined or NaN before they have a value. That changes nothing.
		if ((args[0].type != MovieValue::Number && args[0].type != MovieValue::Boolean) || !std::isfinite(args[0].number)) return true;
		const double number = args[0].number;
		if (name == "setDifficultyLevel") {
			if (number < 1 || number > 3 || number != std::floor(number)) {
				error = "difficulty outside 1..3";
				return false;
			}
			if(difficulty!=unsigned(number)){difficulty=unsigned(number);++version;}
			return true;
		}
		auto &setting = found->second;double previous=setting.value;
		if (setting.boolean) setting.value = number != 0;
		else {
			const double shown = std::clamp(number, 0., name == "SetFOV" ? 5. : name.find("Volume") != std::string::npos ? 128. : 100.);
			setting.value = setting.low + shown / 100 * (setting.high - setting.low);
			if (setting.whole) setting.value = std::trunc(setting.value + 1e-9);
		}
		if(setting.value!=previous)++version;
		return true;
	}
};
}
