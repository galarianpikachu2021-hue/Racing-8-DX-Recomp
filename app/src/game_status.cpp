// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_status.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace GameStatus {

State Parse(const QByteArray& json) {
    State s;
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (!o.contains(QLatin1String("course"))) return s;
    s.valid = true;
    s.seq = o.value(QLatin1String("seq")).toInt();
    s.course = o.value(QLatin1String("course")).toString();
    s.since = static_cast<qint64>(o.value(QLatin1String("since")).toDouble());
    return s;
}

namespace {

const QHash<QString, QString>& Names() {
    static const QHash<QString, QString> map{
        {"Gu_FirstCircuit", "Mario Kart Stadium"}, {"Gu_WaterPark", "Water Park"}, {"Gu_Cake", "Sweet Sweet Canyon"},
        {"Gu_DossunIseki", "Thwomp Ruins"}, {"Gu_City", "Toad Harbor"}, {"Gu_MarioCircuit", "Mario Circuit"},
        {"Gu_Techno", "Electrodrome"}, {"Gu_HorrorHouse", "Twisted Mansion"}, {"Gu_Airport", "Sunshine Airport"},
        {"Gu_Ocean", "Dolphin Shoals"}, {"Gu_Expert", "Shy Guy Falls"}, {"Gu_SnowMountain", "Mount Wario"},
        {"Gu_Desert", "Bone-Dry Dunes"}, {"Gu_Cloud", "Cloudtop Cruise"}, {"Gu_BowserCastle", "Bowser's Castle"},
        {"Gu_RainbowRoad", "Rainbow Road"},
        {"Gwii_MooMooMeadows", "Moo Moo Meadows"}, {"Gagb_MarioCircuit", "GBA Mario Circuit"}, {"Gds_PukupukuBeach", "Cheep Cheep Beach"},
        {"G3ds_PackunSlider", "Piranha Plant Slide"}, {"G64_KinopioHighway", "Toad's Turnpike"}, {"Gsfc_DonutsPlain3", "Donut Plains 3"},
        {"Ggc_DryDryDesert", "Dry Dry Desert"}, {"G3ds_DKJungle", "DK Jungle"}, {"Ggc_SherbetLand", "Sherbet Land"},
        {"Gds_TickTockClock", "Tick-Tock Clock"}, {"G64_PeachCircuit", "Royal Raceway"}, {"G3ds_MusicPark", "Music Park"},
        {"G64_YoshiValley", "Yoshi Valley"}, {"Gds_WarioStadium", "Wario Stadium"}, {"Gwii_GrumbleVolcano", "Grumble Volcano"},
        {"G64_RainbowRoad", "N64 Rainbow Road"},
        {"Dagb_CheeseLand", "Cheese Land"}, {"Dagb_RibbonRoad", "Ribbon Road"}, {"Dgc_BabyPark", "Baby Park"},
        {"Dgc_YoshiCircuit", "Yoshi Circuit"}, {"Dsfc_RainbowRoad", "SNES Rainbow Road"}, {"D3ds_NeoBowserCity", "Neo Bowser City"},
        {"Dwii_WariosMine", "Wario's Gold Mine"}, {"Du_Animal_Spring", "Animal Crossing"}, {"Du_Animal_Summer", "Animal Crossing"},
        {"Du_Animal_Autumn", "Animal Crossing"}, {"Du_Animal_Winter", "Animal Crossing"}, {"Du_BigBlue", "Big Blue"},
        {"Du_DragonRoad", "Dragon Driftway"}, {"Du_ExciteBike", "Excitebike Arena"}, {"Du_Hyrule", "Hyrule Circuit"},
        {"Du_IcePark", "Ice Ice Outpost"}, {"Du_Metro", "Super Bell Subway"}, {"Du_MuteCity", "Mute City"}, {"Du_Woods", "Wild Woods"},
        {"B3ds_WuhuTown", "Wuhu Town"}, {"Bgc_LuigiMansion", "Luigi's Mansion"}, {"Bsfc_Battle1", "Battle Course 1"},
        {"Bu_BattleStadium", "Battle Stadium"}, {"Bu_DekaLine", "Urchin Underpass"}, {"Bu_Dojo", "Dragon Palace"},
        {"Bu_Moon", "Lunar Colony"}, {"Bu_Sweets", "Sweet Sweet Kingdom"},
    };
    return map;
}

// The Booster Course Pass folders Cnsw_11..18, 21..28 ... 61..68 are the 48 tracks in the game's own order (message labels 11701..11748).
const QStringList& Booster() {
    static const QStringList list{
        "Paris Promenade", "Toad Circuit", "Choco Mountain", "Coconut Mall", "Tokyo Blur", "Shroom Ridge", "Sky Garden", "Ninja Hideaway",
        "New York Minute", "Mario Circuit 3", "Kalimari Desert", "Waluigi Pinball", "Sydney Sprint", "Snow Land", "Mushroom Gorge",
        "Sky-High Sundae", "London Loop", "Boo Lake", "Rock Rock Mountain", "Maple Treeway", "Berlin Byways", "Peach Gardens",
        "Merry Mountain", "3DS Rainbow Road", "Amsterdam Drift", "Riverside Park", "DK Summit", "Yoshi's Island", "Bangkok Rush",
        "DS Mario Circuit", "Waluigi Stadium", "Singapore Speedway", "Athens Dash", "Daisy Cruiser", "Moonview Highway",
        "Squeaky Clean Sprint", "Los Angeles Laps", "Sunset Wilds", "Koopa Cape", "Vancouver Velocity", "Rome Avanti", "DK Mountain",
        "Daisy Circuit", "Piranha Plant Cove", "Madrid Drive", "Rosalina's Ice World", "Bowser Castle 3", "Wii Rainbow Road"};
    return list;
}

} // namespace

QString CourseName(const QString& folder) {
    if (folder.startsWith(QLatin1String("Cnsw_")) && folder.size() == 7) {
        const int wave = folder.at(5).digitValue(), n = folder.at(6).digitValue();
        const int index = (wave - 1) * 8 + (n - 1);
        if (wave >= 1 && wave <= 6 && n >= 1 && n <= 8 && index < Booster().size()) return Booster().at(index);
        return {};
    }
    if (folder.startsWith(QLatin1String("CT_"))) return QStringLiteral("a custom track");
    return Names().value(folder);
}

bool IsBattleCourse(const QString& folder) { return folder.startsWith(QLatin1String("B")) && Names().contains(folder); }

} // namespace GameStatus
