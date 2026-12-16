// Generated (v0.40): the game textures the art recipes use, by the name the recipes give them -> IoStore path.
#pragma once
#include <cstring>
#include <string>
static const char* const kArtTex[][2] = {
    {"CMN_Button_OnlyBase_all", "SparkingZERO/Content/SS/UI/Common/Common_Button/T_UI_CMN_Button_OnlyBase_all"},
    {"HUDA_StyleChange_Icon", "SparkingZERO/Content/SS/HUD/AddData/Texture/T_UI_HUDA_StyleChange_Icon_Timer_Frame"},
    {"T_UI_BuGauge_00", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuGauge_00"},
    {"T_UI_BuGauge_Base", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuGauge_Base"},
    {"T_UI_BuNum_00", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_00"},
    {"T_UI_BuNum_01", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_01"},
    {"T_UI_BuNum_02", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_02"},
    {"T_UI_BuNum_03", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_03"},
    {"T_UI_BuNum_04", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_04"},
    {"T_UI_BuNum_05", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_05"},
    {"T_UI_BuNum_06", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_06"},
    {"T_UI_BuNum_07", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_07"},
    {"T_UI_BuNum_08", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_08"},
    {"T_UI_BuNum_09", "SparkingZERO/Content/SS/HUD/MainGame/BuGauge/T_UI_BuNum_09"},
    {"T_UI_MainGauge_Base", "SparkingZERO/Content/SS/HUD/MainGame/HpGauge/T_UI_MainGauge_Base"},
    {"T_UI_MissionA_Reward_Giftbox_All", "SparkingZERO/Content/SS/UI/AddData/T_UI_MissionA_Reward_Giftbox_All"},
    {"T_UI_Mission_BG_01", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_BG_01"},
    {"T_UI_Mission_Complete_00", "SparkingZERO/Content/SS/UI/MenuMission/lang/T_UI_Mission_Complete_00"},
    {"T_UI_Mission_Index_Normal", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_Index_Normal"},
    {"T_UI_Mission_Index_done", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_Index_done"},
    {"T_UI_Mission_List00_Stamp_00", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_List00_Stamp_00"},
    {"T_UI_Mission_List00_Stamp_Bas", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_List00_Stamp_Base_00"},
    {"T_UI_Mission_StampCard_Base03", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_StampCard_Base03"},
    {"T_UI_Mission_Tab_Select_Icon", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_Tab_Select_Icon"},
    {"T_UI_Mission_TitleIcon00", "SparkingZERO/Content/SS/UI/MenuMission/Mission/OBJ/Texture/T_UI_Mission_TitleIcon00"},
    {"T_UI_NameBase", "SparkingZERO/Content/SS/HUD/MainGame/HpGauge/T_UI_NameBase"},
    {"T_UI_SpGauge_00", "SparkingZERO/Content/SS/HUD/MainGame/SpGauge/T_UI_SpGauge_00"},
    {"T_UI_SpGauge_Base", "SparkingZERO/Content/SS/HUD/MainGame/SpGauge/T_UI_SpGauge_Base"},
    {"T_UI_Team_Icon_Timer", "SparkingZERO/Content/SS/HUD/MainGame/Team/Texture/T_UI_Team_Icon_Timer"},
    {"T_UI_Team_Icon_Timer_Off", "SparkingZERO/Content/SS/HUD/MainGame/Team/Texture/T_UI_Team_Icon_Timer_Off"},
    {"TitleIcon_00002", "SparkingZERO/Content/SS/UI/Common/CommonResource/TitleIcon/T_UI_TitleIcon_00002"},
    {"TitleIcon_00028", "SparkingZERO/Content/SS/UI/Common/CommonResource/TitleIcon/T_UI_TitleIcon_00028"},
    {"TitleIcon_00041", "SparkingZERO/Content/SS/UI/Common/CommonResource/TitleIcon/T_UI_TitleIcon_00041"},
    {"TitleIcon_00042", "SparkingZERO/Content/SS/UI/Common/CommonResource/TitleIcon/T_UI_TitleIcon_00042"},
};
inline const char* ArtTexturePath(const std::string& name) {
    for (const auto& e : kArtTex) if (name == e[0]) return e[1];
    return nullptr;
}
// IoStore index filter: only these texture files are indexed besides the module's own folders
inline bool ArtTexWanted(const std::string& path) {
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos) return false;
    for (const auto& e : kArtTex) if (path.compare(0, dot, e[1]) == 0 && std::strlen(e[1]) == dot) return true;
    return false;
}
