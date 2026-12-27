#include "places.h"

#include <cstddef>
#include <iterator>

namespace spira::atlas {
namespace {
// Original route diagrams. A line joins areas on the same route, including
// travel by boat or lift. Only the room IDs are inputs from the live reader.
// See sources.md for edition differences and the scope of the service icons.
struct Alias { int room, primary; };

template<std::size_t N, std::size_t M>
constexpr Region area(const char* name, int x, int y, const Place (&nodes)[N], const Link (&links)[M]) {
    return {name, x, y, nodes, int(N), links, int(M)};
}

namespace x {
constexpr Place city[] = {
    {368, 128, 778, "Harbor", Landmark},
    {376, 326, 540, "Overpass", 0},
    {371, 481, 237, "Stadium", Landmark},
    {389, 678, 497, "Main roadway", Save},
    {367, 874, 311, "Outer roadway", 0},
};
constexpr Link city_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4},
};

constexpr Place ruins[] = {
    {48, 134, 824, "Flooded ruins", 0},
    {49, 218, 619, "Underwater hall", Save},
    {50, 391, 564, "Passage", 0},
    {63, 545, 388, "Central hall", Save},
    {74, 308, 204, "Side room", 0},
    {52, 814, 220, "Stairway", 0},
};
constexpr Link ruins_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 5}, {3, 4},
};

constexpr Place salvage[] = {
    {71, 236, 220, "Deck", Save},
    {288, 464, 411, "Dive site", 0},
    {380, 602, 648, "Outer ruins", 0},
    {64, 792, 814, "Inner ruins", Save},
};
constexpr Link salvage_links[] = {
    {0, 1}, {1, 2}, {2, 3},
};

constexpr Place besaid[] = {
    {19, 106, 813, "Beach", Save | Transport},
    {20, 266, 766, "Crossroads", 0},
    {41, 465, 691, "Valley", 0},
    {22, 427, 856, "Waterfall trail", 0},
    {21, 603, 810, "Ancient road", 0},
    {67, 778, 739, "Promontory", Landmark},
    {69, 759, 581, "Village slope", 0},
    {17, 544, 508, "Village", 0},
    {60, 334, 379, "Crusaders' lodge", Save},
    {144, 345, 622, "Village shop", Shop},
    {142, 907, 616, "South house", 0},
    {145, 790, 405, "East house", 0},
    {42, 526, 308, "Temple hall", Landmark},
    {146, 315, 168, "Monks' chamber", 0},
    {147, 756, 180, "Nuns' chamber", 0},
    {122, 514, 134, "Cloister", 0},
    {103, 691, 71, "Antechamber", 0},
    {117, 880, 108, "Sanctuary", Landmark},
};
constexpr Link besaid_links[] = {
    {0, 1}, {1, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 12}, {12, 15},
    {15, 16}, {16, 17}, {1, 2}, {2, 5}, {7, 8}, {7, 9}, {7, 10}, {7, 11},
    {12, 13}, {12, 14},
};

constexpr Place liki[] = {
    {301, 299, 408, "Main deck", Landmark},
    {154, 628, 187, "Bridge", Landmark},
    {148, 501, 585, "Lower passage", Save},
    {149, 278, 813, "Cabin", 0},
    {150, 768, 790, "Power room", Landmark},
};
constexpr Link liki_links[] = {
    {1, 0}, {0, 2}, {2, 3}, {2, 4},
};

constexpr Place kilika[] = {
    {98, 470, 865, "Pier", Save | Shop | Transport},
    {151, 742, 829, "Tavern", Landmark},
    {53, 851, 683, "Town square", 0},
    {46, 391, 696, "Homes", 0},
    {152, 174, 731, "Inn", Save | Inn},
    {293, 102, 545, "House one", 0},
    {294, 239, 481, "House two", 0},
    {18, 485, 550, "Woods", Save},
    {65, 634, 425, "Pilgrimage road", Save},
    {78, 547, 286, "Temple steps", Landmark},
    {96, 404, 183, "Great hall", Save},
    {155, 177, 177, "West chamber", 0},
    {156, 317, 77, "East chamber", 0},
    {108, 561, 83, "Cloister", 0},
    {44, 727, 127, "Lift", 0},
    {45, 847, 240, "Antechamber", 0},
    {118, 890, 77, "Sanctuary", Landmark},
};
constexpr Link kilika_links[] = {
    {2, 0}, {0, 3}, {3, 7}, {7, 8}, {8, 9}, {9, 10}, {10, 13}, {13, 14},
    {14, 15}, {15, 16}, {0, 1}, {3, 4}, {3, 5}, {3, 6}, {10, 11}, {10, 12},
};

constexpr Place winno[] = {
    {167, 211, 802, "Cabin", 0},
    {237, 421, 630, "Lower passage", Save},
    {168, 770, 797, "Power room", Landmark},
    {94, 359, 320, "Main deck", Landmark},
    {169, 715, 169, "Bridge", Landmark},
};
constexpr Link winno_links[] = {
    {0, 1}, {1, 3}, {3, 4}, {1, 2},
};

constexpr Place luca[] = {
    {123, 438, 601, "Stadium gate", Save | Landmark},
    {85, 213, 670, "Dock 1", Transport},
    {86, 101, 438, "Dock 2", Save},
    {87, 219, 218, "Dock 3", 0},
    {88, 436, 133, "Dock 4", Save},
    {89, 588, 319, "Dock 5", 0},
    {72, 299, 465, "Locker hall A", 0},
    {73, 518, 452, "Locker hall B", 0},
    {55, 352, 317, "Stands", 0},
    {57, 465, 251, "Gallery", 0},
    {77, 577, 731, "Bridge", 0},
    {157, 696, 515, "Theater walk", 0},
    {170, 789, 366, "Theater entry", 0},
    {158, 739, 213, "Reception", 0},
    {184, 899, 104, "Main hall", Landmark},
    {104, 782, 792, "Square", Shop},
    {159, 708, 911, "Cafe", 0},
    {107, 902, 641, "City limits", 0},
};
constexpr Link luca_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 0}, {0, 6}, {6, 8},
    {8, 9}, {0, 7}, {0, 10}, {10, 15}, {15, 17}, {10, 11}, {11, 12}, {12, 13},
    {13, 14}, {15, 16},
};

constexpr Place highroad[] = {
    {95, 212, 851, "Southern gate", Save},
    {120, 393, 757, "Southern road", 0},
    {127, 486, 617, "Central road", 0},
    {58, 403, 442, "Agency forecourt", 0},
    {171, 154, 335, "Travel agency", Save | Shop | Inn},
    {115, 644, 360, "South fork", Save},
    {116, 781, 221, "North fork", 0},
    {59, 567, 105, "Northern gate", Save},
};
constexpr Link highroad_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 5}, {5, 6}, {6, 7}, {3, 4},
};

constexpr Place rock[] = {
    {79, 223, 820, "Road entrance", 0},
    {92, 327, 617, "Valley", Save},
    {128, 526, 423, "Precipice", Save},
    {119, 752, 328, "Ridge", Save},
    {254, 681, 711, "Beach", 0},
    {131, 415, 164, "Shore", Save},
};
constexpr Link rock_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5},
};

constexpr Place djose[] = {
    {93, 145, 847, "Highroad", Save},
    {76, 338, 719, "Pilgrimage road", 0},
    {82, 505, 590, "Temple court", Save | Landmark},
    {210, 758, 711, "Inn", Shop | Inn},
    {81, 523, 404, "Great hall", 0},
    {160, 238, 367, "Monks' chamber", 0},
    {161, 826, 400, "Nuns' chamber", 0},
    {214, 453, 241, "Cloister", 0},
    {90, 684, 159, "Antechamber", 0},
    {245, 880, 90, "Sanctuary", Landmark},
};
constexpr Link djose_links[] = {
    {0, 1}, {1, 2}, {2, 4}, {4, 7}, {7, 8}, {8, 9}, {2, 3}, {4, 5},
    {4, 6},
};

constexpr Place moon[] = {
    {75, 185, 865, "South bank road", 0},
    {105, 330, 755, "Southern bank", 0},
    {235, 404, 611, "South wharf", Save | Transport},
    {236, 557, 385, "North wharf", Save | Transport},
    {109, 692, 264, "Northern bank", 0},
    {97, 851, 137, "North bank road", 0},
};
constexpr Link moon_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5},
};

constexpr Place guado[] = {
    {135, 472, 613, "Lower lanes", 0},
    {243, 176, 729, "Inn", Save | Inn},
    {172, 698, 794, "Shop", Shop},
    {173, 232, 458, "Lower house", 0},
    {174, 789, 539, "Upper house", 0},
    {163, 391, 312, "Manor entrance", 0},
    {141, 204, 151, "Great hall", Landmark},
    {175, 643, 344, "Upper path", 0},
    {257, 763, 190, "Outer gates", 0},
    {193, 896, 87, "Farplane", Landmark},
};
constexpr Link guado_links[] = {
    {1, 0}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {5, 6}, {0, 7}, {7, 8},
    {8, 9},
};

constexpr Place thunder[] = {
    {140, 241, 852, "South plain", Save},
    {256, 489, 575, "Agency forecourt", 0},
    {263, 260, 396, "Travel agency", Save | Shop | Inn},
    {264, 118, 201, "Guest room", 0},
    {162, 738, 154, "North plain", Save},
};
constexpr Link thunder_links[] = {
    {0, 1}, {1, 4}, {1, 2}, {2, 3},
};

constexpr Place woods[] = {
    {110, 311, 794, "South woods", Save},
    {241, 372, 584, "Central trail", 0},
    {242, 323, 356, "North woods", 0},
    {221, 514, 179, "Lake road", Save},
    {248, 133, 143, "North spring", 0},
    {177, 130, 880, "Plains path", 0},
    {176, 801, 255, "Palace path", 0},
    {238, 746, 672, "Campsite", 0},
    {206, 662, 852, "South spring", Landmark},
};
constexpr Link woods_links[] = {
    {5, 0}, {0, 1}, {1, 2}, {2, 3}, {3, 4}, {0, 7}, {7, 8}, {7, 6},
};

constexpr Place lake[] = {
    {164, 179, 759, "Lake shore", 0},
    {215, 139, 480, "Travel agency", Save | Shop | Inn},
    {102, 316, 596, "Frozen lake", 0},
    {153, 567, 482, "Temple road", Save},
    {106, 644, 317, "Great hall", Save | Landmark},
    {178, 385, 302, "Monks' chamber", 0},
    {179, 874, 346, "Nuns' chamber", 0},
    {239, 533, 154, "Cloister", 0},
    {80, 706, 92, "Antechamber", 0},
    {284, 897, 116, "Sanctuary", Landmark},
    {192, 534, 651, "Crevasse", 0},
    {54, 849, 792, "Lake floor", Save},
};
constexpr Link lake_links[] = {
    {1, 0}, {0, 2}, {2, 10}, {10, 3}, {3, 4}, {4, 7}, {7, 8}, {8, 9},
    {4, 5}, {4, 6}, {10, 11},
};

constexpr Place bikanel[] = {
    {129, 691, 824, "Oasis", Save},
    {136, 797, 532, "Eastern desert", Save},
    {137, 522, 365, "Central desert", Save},
    {138, 191, 204, "Western desert", 0},
};
constexpr Link bikanel_links[] = {
    {0, 1}, {1, 2}, {2, 3},
};

constexpr Place home[] = {
    {130, 179, 829, "Outer grounds", Save},
    {276, 330, 676, "Entrance", 0},
    {280, 497, 444, "Main corridor", Save},
    {275, 265, 271, "Living quarters", 0},
    {286, 812, 536, "Side quarters", 0},
    {219, 636, 230, "Control room", Landmark},
    {303, 868, 114, "Hangar", Transport},
};
constexpr Link home_links[] = {
    {0, 1}, {1, 2}, {2, 5}, {5, 6}, {2, 3}, {2, 4},
};

constexpr Place airship[] = {
    {194, 715, 179, "Bridge", Save | Transport},
    {265, 502, 387, "Lower corridor", 0},
    {211, 211, 473, "Cabin", 0},
    {351, 626, 625, "Upper corridor", Save},
    {202, 411, 854, "Deck", Landmark},
};
constexpr Link airship_links[] = {
    {0, 1}, {1, 3}, {3, 4}, {1, 2},
};

constexpr Place bevelle[] = {
    {208, 166, 774, "Highbridge", Save},
    {205, 190, 524, "Tower", Landmark},
    {180, 318, 297, "Temple passage", Save},
    {306, 493, 145, "Cloister", 0},
    {226, 720, 106, "Antechamber", 0},
    {227, 877, 243, "Sanctuary", Landmark},
    {195, 568, 355, "Temple interior", 0},
    {287, 697, 526, "Dungeons", 0},
    {305, 854, 713, "Water passage", 0},
    {198, 613, 815, "Via Purifico", Save},
    {209, 412, 679, "Flooded passage", Save},
};
constexpr Link bevelle_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {3, 6}, {6, 7}, {7, 9},
    {9, 0}, {7, 8}, {8, 10}, {10, 0},
};

constexpr Place calm[] = {
    {223, 408, 636, "Open plain", Save | Shop},
    {279, 626, 277, "Northern bridge", Save},
    {266, 403, 172, "Gorge floor", Save},
    {56, 213, 299, "Cavern", Save},
    {283, 94, 118, "Inner chamber", Landmark},
    {307, 786, 554, "Arena", Save | Shop},
    {290, 710, 759, "Remiem Temple", Save | Landmark},
    {308, 538, 906, "Great hall", 0},
    {372, 890, 901, "Sanctuary", Landmark},
};
constexpr Link calm_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {0, 5}, {0, 6}, {6, 7}, {7, 8},
};

constexpr Place mountain[] = {
    {259, 229, 868, "Mountain gate", Save},
    {244, 468, 792, "Trail", 0},
    {285, 729, 625, "Prominence", Save},
    {309, 587, 514, "Cliff face", Landmark},
    {272, 414, 360, "Mountain cave", Save},
    {310, 157, 267, "Submerged passage", 0},
    {311, 632, 243, "Summit", 0},
    {312, 816, 112, "Northern path", 0},
};
constexpr Link mountain_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 6}, {6, 7}, {4, 5},
};

constexpr Place northern[] = {
    {313, 194, 798, "Camp", Save},
    {225, 361, 693, "Overpass", 0},
    {314, 573, 595, "Dome entrance", Save | Landmark},
    {222, 747, 435, "Dome interior", 0},
    {316, 522, 338, "Corridor", Save},
    {320, 303, 302, "Cloister", 0},
    {318, 177, 163, "Sanctuary", Save},
    {224, 470, 120, "Great hall", Landmark},
    {270, 816, 149, "Upper chamber", 0},
};
constexpr Link northern_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8},
};

constexpr Place baaj[] = {
    {295, 212, 739, "Underwater passage", 0},
    {196, 496, 420, "Antechamber", 0},
    {298, 786, 176, "Sanctuary", Landmark},
};
constexpr Link baaj_links[] = {
    {0, 1}, {1, 2},
};

constexpr Place omega[] = {
    {258, 237, 698, "Main cavern", Save},
    {271, 746, 275, "Lower cavern", 0},
};
constexpr Link omega_links[] = {
    {0, 1},
};

constexpr Place inside[] = {
    {322, 184, 827, "Landing", Save},
    {203, 366, 659, "Inner sea", Save},
    {296, 657, 753, "Garden", Save},
    {204, 783, 472, "City", 0},
    {327, 490, 362, "Tower", Save},
    {324, 579, 149, "Core", 0},
    {325, 841, 108, "Inner platform", Landmark},
};
constexpr Link inside_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6},
};

constexpr Region regions[] = {
    area("Zanarkand", -1, -1, city, city_links),
    area("Submerged Ruins", -1, -1, ruins, ruins_links),
    area("Salvage Ship", -1, -1, salvage, salvage_links),
    area("Besaid", 388, 935, besaid, besaid_links),
    area("S.S. Liki", -1, -1, liki, liki_links),
    area("Kilika", 517, 846, kilika, kilika_links),
    area("S.S. Winno", -1, -1, winno, winno_links),
    area("Luca", 408, 742, luca, luca_links),
    area("Mi'ihen Highroad", 347, 633, highroad, highroad_links),
    area("Mushroom Rock", 278, 531, rock, rock_links),
    area("Djose", 411, 529, djose, djose_links),
    area("Moonflow", 522, 473, moon, moon_links),
    area("Guadosalam", 433, 413, guado, guado_links),
    area("Thunder Plains", 532, 358, thunder, thunder_links),
    area("Macalania Woods", 414, 307, woods, woods_links),
    area("Lake Macalania", 309, 233, lake, lake_links),
    area("Bikanel", 117, 426, bikanel, bikanel_links),
    area("Home", 159, 301, home, home_links),
    area("Airship", -1, -1, airship, airship_links),
    area("Bevelle", 458, 194, bevelle, bevelle_links),
    area("Calm Lands", 663, 285, calm, calm_links),
    area("Mt. Gagazet", 709, 158, mountain, mountain_links),
    area("Zanarkand Ruins", 608, 65, northern, northern_links),
    area("Baaj", 142, 738, baaj, baaj_links),
    area("Omega Ruins", 892, 414, omega, omega_links),
    area("Inside Sin", -1, -1, inside, inside_links),
};

// Same physical area with a different event, lighting or chapter.
constexpr Alias aliases[] = {
    {16, 98}, {43, 98}, {47, 46}, {61, 301}, {68, 60}, {70, 19}, {83, 17},
    {84, 42}, {91, 90}, {100, 17}, {112, 58}, {133, 17}, {181, 180}, {182, 180},
    {183, 238}, {185, 169}, {187, 235}, {188, 235}, {189, 236}, {190, 236}, {199, 202},
    {200, 202}, {201, 202}, {213, 193}, {217, 141}, {220, 301}, {247, 119}, {250, 55},
    {255, 194}, {260, 54}, {261, 194}, {267, 86}, {268, 87}, {273, 176}, {274, 177},
    {277, 202}, {289, 254}, {302, 94}, {315, 314}, {317, 320}, {319, 224}, {329, 242},
    {330, 208}, {331, 164}, {332, 162}, {338, 248}, {361, 311}, {362, 312}, {363, 313},
    {366, 389}, {370, 371}, {374, 194}, {375, 211}, {377, 159}, {381, 58}, {391, 107},
};
}  // namespace x

namespace x2 {
constexpr Place luca[] = {
    {311, 373, 315, "Stadium", Landmark},
    {156, 437, 584, "Stadium gate", Landmark},
    {157, 218, 654, "Dock 1", 0},
    {158, 103, 405, "Dock 2", 0},
    {159, 206, 187, "Dock 3", 0},
    {160, 437, 120, "Dock 4", 0},
    {161, 629, 278, "Dock 5", 0},
    {164, 264, 467, "Basement A", 0},
    {165, 561, 429, "Basement B", 0},
    {166, 596, 726, "Bridge", 0},
    {162, 724, 540, "Theater walk", 0},
    {154, 798, 325, "Reception", 0},
    {155, 890, 161, "Main hall", Landmark},
    {167, 790, 834, "Square", 0},
    {169, 902, 616, "Outskirts", Save},
};
constexpr Link luca_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 1}, {1, 7},
    {1, 8}, {1, 9}, {9, 13}, {13, 14}, {9, 10}, {10, 11}, {11, 12},
};

constexpr Place celsius[] = {
    {182, 467, 448, "Bridge", Save | Transport},
    {193, 213, 741, "Cabin", Shop | Inn},
    {194, 793, 776, "Engine room", Landmark},
    {206, 652, 147, "Deck", 0},
};
constexpr Link celsius_links[] = {
    {1, 0}, {0, 2}, {0, 3},
};

constexpr Place floating[] = {
    {179, 192, 810, "Base and spire", Save},
    {210, 411, 536, "Passage", 0},
    {208, 780, 569, "Chamber", 0},
    {207, 626, 153, "Peak", Landmark},
};
constexpr Link floating_links[] = {
    {0, 1}, {1, 2}, {0, 3},
};

constexpr Place besaid[] = {
    {120, 95, 846, "Beach", Save},
    {121, 257, 779, "Crossroads", 0},
    {122, 164, 604, "Valley", 0},
    {124, 439, 851, "Waterfall trail", 0},
    {123, 597, 786, "Ancient road", 0},
    {125, 783, 780, "Promontory", Landmark},
    {126, 753, 571, "Village slope", Save},
    {127, 524, 473, "Village", 0},
    {129, 296, 341, "Lodge", 0},
    {133, 338, 574, "Village shop", Shop},
    {131, 882, 516, "South house", 0},
    {134, 786, 369, "East house", 0},
    {132, 899, 229, "North house", 0},
    {135, 501, 303, "Temple hall", Landmark},
    {137, 235, 160, "Monks' chamber", 0},
    {138, 682, 191, "Nuns' chamber", 0},
    {136, 437, 138, "Cloister", 0},
    {139, 638, 70, "Antechamber", 0},
    {140, 870, 96, "Sanctuary", Landmark},
    {190, 433, 688, "Cave", Save},
};
constexpr Link besaid_links[] = {
    {0, 1}, {1, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 13}, {13, 16},
    {16, 17}, {17, 18}, {1, 2}, {1, 19}, {7, 8}, {7, 9}, {7, 10}, {7, 11},
    {7, 12}, {13, 14}, {13, 15},
};

constexpr Place kilika[] = {
    {180, 286, 838, "Port", Save | Shop},
    {183, 464, 702, "Homes", 0},
    {244, 755, 767, "Hillside house", 0},
    {70, 413, 540, "Woods", Save},
    {71, 655, 487, "Pilgrimage road", 0},
    {73, 734, 321, "Temple steps", Landmark},
    {74, 511, 302, "Great hall", Save},
    {75, 251, 363, "West chamber", 0},
    {76, 827, 159, "East chamber", 0},
    {77, 398, 151, "Lift", 0},
    {78, 223, 180, "Cloister", 0},
    {79, 108, 330, "Antechamber", 0},
    {80, 92, 519, "Sanctuary", Landmark},
};
constexpr Link kilika_links[] = {
    {0, 1}, {1, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 9}, {9, 10}, {10, 11},
    {11, 12}, {1, 2}, {6, 7}, {6, 8},
};

constexpr Place highroad[] = {
    {33, 163, 837, "Southern gate", Save},
    {40, 387, 770, "Southern road", 0},
    {41, 486, 632, "Central road", 0},
    {35, 390, 446, "Agency forecourt", Save},
    {36, 167, 316, "Travel agency", Shop},
    {37, 637, 342, "South fork", 0},
    {38, 795, 192, "North fork", 0},
    {39, 548, 102, "Northern gate", 0},
    {268, 856, 567, "Colony cave", 0},
};
constexpr Link highroad_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 5}, {5, 6}, {6, 7}, {3, 4}, {5, 8},
};

constexpr Place rock[] = {
    {42, 226, 794, "Road and plateau", Save},
    {43, 446, 601, "Ravine path", 0},
    {46, 565, 358, "Headquarters lift", Transport},
    {44, 352, 191, "Headquarters", Save},
    {209, 156, 319, "Planning room", 0},
    {196, 750, 546, "Lower ravine", Save},
    {287, 879, 292, "Den entrance", Landmark},
};
constexpr Link rock_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 6},
};

constexpr Place djose[] = {
    {45, 129, 816, "Highroad", 0},
    {47, 359, 721, "Pilgrimage road", 0},
    {48, 519, 583, "Temple court", Save | Landmark},
    {49, 806, 712, "Reception desk", 0},
    {50, 525, 407, "Great hall", 0},
    {51, 822, 387, "East quarters", 0},
    {52, 226, 349, "West quarters", 0},
    {53, 432, 233, "Cloister", 0},
    {55, 674, 158, "Antechamber", 0},
    {56, 889, 97, "Sanctuary", Landmark},
};
constexpr Link djose_links[] = {
    {0, 1}, {1, 2}, {2, 4}, {4, 7}, {7, 8}, {8, 9}, {2, 3}, {4, 5},
    {4, 6},
};

constexpr Place moon[] = {
    {57, 154, 858, "South bank road", 0},
    {58, 359, 775, "Southern bank", 0},
    {60, 230, 570, "South wharf", Save},
    {61, 429, 508, "South landing", Transport},
    {64, 578, 439, "River crossing", 0},
    {66, 738, 360, "North landing", Transport},
    {65, 533, 248, "North wharf", 0},
    {68, 686, 159, "Northern bank", 0},
    {69, 899, 101, "North bank road", 0},
};
constexpr Link moon_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8},
};

constexpr Place guado[] = {
    {81, 477, 685, "Lower lanes", Save},
    {82, 180, 818, "Dealer's house", 0},
    {83, 703, 846, "Shop", Shop},
    {84, 219, 520, "Office", 0},
    {85, 793, 510, "Upper terrace", 0},
    {86, 436, 380, "Chateau entrance", Landmark},
    {87, 212, 261, "Lounge", 0},
    {88, 674, 204, "Private quarters", 0},
    {224, 440, 103, "Passage", Save},
};
constexpr Link guado_links[] = {
    {1, 0}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {5, 6}, {6, 8}, {5, 7},
};

constexpr Place thunder[] = {
    {96, 234, 838, "South plain", Save},
    {99, 469, 582, "Agency forecourt", 0},
    {97, 230, 392, "Travel agency", Shop},
    {98, 716, 186, "North plain", 0},
    {248, 838, 486, "Cavern", 0},
    {249, 487, 138, "New cave", 0},
};
constexpr Link thunder_links[] = {
    {0, 1}, {1, 3}, {1, 2}, {3, 4}, {3, 5},
};

constexpr Place woods[] = {
    {106, 337, 773, "South woods", Save},
    {107, 324, 568, "Central trail", 0},
    {108, 276, 362, "North woods", 0},
    {109, 125, 224, "North spring", 0},
    {110, 558, 132, "Lake road", 0},
    {111, 849, 316, "Palace path", 0},
    {112, 568, 643, "Eastern junction", 0},
    {113, 776, 659, "Campsite", 0},
    {114, 647, 850, "South spring", Landmark},
    {115, 393, 225, "North end", 0},
};
constexpr Link woods_links[] = {
    {0, 1}, {1, 2}, {2, 9}, {9, 4}, {9, 3}, {0, 6}, {6, 5}, {6, 7},
    {7, 8},
};

constexpr Place lake[] = {
    {141, 302, 698, "Lake shore", 0},
    {142, 703, 282, "Travel agency", Save | Shop},
};
constexpr Link lake_links[] = {
    {0, 1},
};

constexpr Place bikanel[] = {
    {116, 698, 830, "Oasis", Landmark},
    {233, 509, 666, "South expanse", 0},
    {234, 187, 543, "West expanse", 0},
    {235, 833, 452, "East expanse", 0},
    {236, 491, 390, "Central expanse", 0},
    {240, 616, 153, "North expanse", 0},
    {119, 297, 245, "Cactuar lands", Landmark},
    {284, 107, 133, "Hollow", 0},
};
constexpr Link bikanel_links[] = {
    {0, 1}, {1, 4}, {4, 5}, {2, 4}, {4, 3}, {4, 6}, {6, 7},
};

constexpr Place bevelle[] = {
    {170, 144, 790, "Highbridge", Save | Shop},
    {171, 303, 645, "Headquarters", Landmark},
    {181, 479, 476, "Central hall", 0},
    {172, 335, 316, "Cloister", 0},
    {173, 185, 192, "Antechamber", Save | Shop},
    {174, 428, 99, "Sanctuary", Landmark},
    {197, 745, 468, "Restricted wing", 0},
    {205, 693, 221, "Gaol", 0},
    {214, 882, 282, "Outer maze", 0},
    {215, 814, 99, "Inner maze", Save},
    {213, 603, 125, "Lower hall", 0},
    {269, 682, 805, "Via Infinito", 0},
};
constexpr Link bevelle_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {2, 6}, {6, 8}, {8, 7},
    {7, 9}, {9, 10}, {1, 11},
};

constexpr Place calm[] = {
    {100, 446, 580, "Open plain", Save | Shop},
    {101, 676, 288, "Northern bridge", 0},
    {102, 407, 196, "Gorge floor", 0},
    {103, 234, 357, "Cavern", 0},
    {104, 116, 146, "Inner chamber", Landmark},
    {105, 791, 697, "Facility", 0},
    {212, 252, 781, "Ruins", 0},
    {258, 596, 872, "Lower ruins", 0},
};
constexpr Link calm_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {0, 5}, {0, 6}, {6, 7},
};

constexpr Place mountain[] = {
    {89, 220, 848, "Mountain gate", Save},
    {90, 440, 749, "Trail", Save},
    {91, 778, 633, "Prominence", 0},
    {217, 605, 497, "Cliff face", Landmark},
    {218, 828, 346, "Cliff cave", 0},
    {143, 419, 361, "Mountain cave", 0},
    {93, 165, 233, "Side cave", 0},
    {94, 585, 225, "Summit", 0},
    {95, 796, 91, "Northern path", 0},
};
constexpr Link mountain_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 5}, {5, 7}, {7, 8}, {3, 4}, {5, 6},
};

constexpr Place northern[] = {
    {145, 214, 837, "Approach", Save},
    {147, 393, 652, "Dome", Landmark},
    {148, 658, 556, "Dome interior", 0},
    {149, 453, 392, "Corridor", 0},
    {153, 271, 258, "Cloister", 0},
    {177, 449, 114, "Sanctuary", Save},
    {152, 731, 263, "Great hall", Landmark},
    {178, 900, 117, "Upper chamber", 0},
    {216, 837, 431, "Side chamber", 0},
};
constexpr Link northern_links[] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8},
};

constexpr Place farplane[] = {
    {221, 193, 789, "Approach", 0},
    {222, 478, 451, "Abyss", 0},
    {245, 808, 168, "Inner path", Landmark},
};
constexpr Link farplane_links[] = {
    {0, 1}, {1, 2},
};

constexpr Region regions[] = {
    area("Luca", 408, 742, luca, luca_links),
    area("Celsius", -1, -1, celsius, celsius_links),
    area("Floating Ruins", -1, -1, floating, floating_links),
    area("Besaid", 388, 935, besaid, besaid_links),
    area("Kilika", 517, 846, kilika, kilika_links),
    area("Mi'ihen Highroad", 347, 633, highroad, highroad_links),
    area("Mushroom Rock", 278, 531, rock, rock_links),
    area("Djose", 411, 529, djose, djose_links),
    area("Moonflow", 522, 473, moon, moon_links),
    area("Guadosalam", 433, 413, guado, guado_links),
    area("Thunder Plains", 532, 358, thunder, thunder_links),
    area("Macalania Woods", 414, 307, woods, woods_links),
    area("Lake Macalania", 309, 233, lake, lake_links),
    area("Bikanel", 117, 426, bikanel, bikanel_links),
    area("Bevelle", 458, 194, bevelle, bevelle_links),
    area("Calm Lands", 663, 285, calm, calm_links),
    area("Mt. Gagazet", 709, 158, mountain, mountain_links),
    area("Zanarkand Ruins", 608, 65, northern, northern_links),
    area("Farplane", -1, -1, farplane, farplane_links),
};

// Same physical area with a different event, lighting or chapter.
constexpr Alias aliases[] = {
    {128, 127}, {184, 156}, {185, 157}, {186, 158}, {187, 159}, {211, 182}, {219, 206},
    {220, 182}, {225, 89}, {226, 90}, {227, 91}, {228, 217}, {229, 143}, {230, 93},
    {231, 94}, {232, 95}, {237, 233}, {241, 182}, {242, 182}, {243, 193}, {250, 78},
    {251, 182}, {253, 120}, {257, 35}, {259, 182}, {267, 169}, {270, 269}, {271, 269},
    {272, 269}, {273, 269}, {274, 269}, {275, 156}, {276, 157}, {277, 158}, {278, 159},
    {279, 160}, {280, 161}, {281, 166}, {282, 167}, {283, 206}, {288, 156}, {294, 166},
    {295, 167}, {296, 169}, {308, 74}, {309, 77}, {310, 79},
};
}  // namespace x2

template<std::size_t N>
int primary(const Alias (&aliases)[N], int room) {
    for (const auto& a : aliases) {
        if (a.room == room) return a.primary;
        if (a.room > room) break;
    }
    return room;
}
}  // namespace

int region_count(bool sequel) {
    return int(sequel ? std::size(x2::regions) : std::size(x::regions));
}

const Region* region(bool sequel, int index) {
    if (index < 0 || index >= region_count(sequel)) return nullptr;
    return sequel ? &x2::regions[index] : &x::regions[index];
}

bool locate(bool sequel, int room, int& region_index, int& place_index) {
    region_index = place_index = -1;
    if (room <= 0) return false;
    const int key = sequel ? primary(x2::aliases, room) : primary(x::aliases, room);
    for (int r = 0; r < region_count(sequel); ++r) {
        const auto& map = *region(sequel, r);
        for (int i = 0; i < map.count; ++i) {
            if (map.places[i].room != key) continue;
            region_index = r;
            place_index = i;
            return true;
        }
    }
    return false;
}

unsigned services(bool sequel, int room, int story, int chapter) {
    int r, i;
    if (!locate(sequel, room, r, i)) return 0;
    const auto& node = region(sequel, r)->places[i];
    unsigned markers = node.poi;
    // Locations survive a return visit. Availability is recomputed from
    // this frame, including after loading an earlier save.
    if (!sequel) {
        if (node.room == 389 && story < 16) markers &= ~Save;
        if (node.room == 19 && story < 218) markers &= ~Transport;
        if (node.room == 86 && story != 425) markers &= ~Save;
        if (node.room == 98 && story < 360) markers &= ~(Shop | Transport);
        if (node.room == 194 && story < 2900) markers &= ~Transport;
    } else {
        // Only advertise these stops in chapters with specific evidence.
        const bool field_visit = chapter == 1 || chapter == 2 || chapter == 3 || chapter == 5;
        if (node.room == 169 && !field_visit) markers &= ~Save;
        if ((node.room == 120 || node.room == 90) && (!field_visit || chapter == 1))
            markers &= ~Save;
        if ((node.room == 142 || node.room == 170 || node.room == 173) && chapter != 2)
            markers &= ~Shop;
        if (node.room == 35 && chapter != 2) markers &= ~Save;
        if (node.room == 74 && chapter != 3) markers &= ~Save;
    }
    return markers;
}

}  // namespace spira::atlas
