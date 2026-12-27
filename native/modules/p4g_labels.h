// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The companion's own wording. Published as "l.<key>" so the manifest needs no language of its own;
// Russian is used when the game runs with the Russian translation.
namespace p4g_labels {
struct Label { const char* key; const char* en; const char* ru; };
inline constexpr Label Labels[]{
    {"nav.1", "Main", "Главная"}, {"nav.2", "Persona", "Персоны"}, {"nav.3", "Skills", "Навыки"}, {"nav.4", "Items", "Предметы"},
    {"nav.5", "Equip", "Экипировка"}, {"nav.6", "Status", "Статус"}, {"nav.7", "S. Links", "Соц. связи"}, {"nav.8", "Quests", "Задания"},
    {"nav.9", "Calendar", "Календарь"}, {"nav.10", "Map", "Карта"}, {"nav.12", "Battle", "Бой"},
    {"hp", "HP", "ОЗ"}, {"sp", "SP", "ОД"}, {"money", "Money", "Деньги"}, {"place", "Location", "Место"}, {"next_event", "Coming up", "Скоро"},
    {"equip", "Equip", "Призвать"}, {"equipped", "Equipped", "Активна"}, {"next_skill", "Next skill", "Следующий навык"}, {"affinity", "Affinities", "Стойкость"},
    {"skills", "Skills", "Навыки"}, {"next_exp", "Next level", "До уровня"},
    {"stat.0", "St", "Сил"}, {"stat.1", "Ma", "Маг"}, {"stat.2", "En", "Вын"}, {"stat.3", "Ag", "Лов"}, {"stat.4", "Lu", "Удч"},
    {"tab.0", "Usable", "Припасы"}, {"tab.1", "Gear", "Вещи"}, {"tab.2", "Cards", "Карты"}, {"tab.3", "Materials", "Материалы"},
    {"tab.4", "Key", "Ценные"}, {"tab.5", "Other", "Прочее"}, {"tab.6", "Clothes", "Костюмы"},
    {"slot.0", "Weapon", "Оружие"}, {"slot.1", "Armor", "Броня"}, {"slot.2", "Accessory", "Аксессуар"}, {"slot.3", "Costume", "Костюм"},
    {"use_on", "Use on", "Кому применить"}, {"use_all", "Use on the party", "Применить на всех"}, {"pick_item", "Pick an item", "Выберите предмет"},
    {"pick_slot", "Tap a slot to change it", "Коснитесь слота, чтобы сменить вещь"}, {"social", "Social qualities", "Социальные качества"},
    {"rank", "Rank", "Ранг"}, {"no_battle", "No enemies in sight", "Врагов не видно"}, {"empty", "Nothing here yet", "Здесь пока пусто"},
    {"chests", "Chests", "Сундуки"}, {"shadows", "Shadows", "Тени"}, {"no_map", "No map here", "Здесь карты нет"},
    {"open_map", "Open map", "Открыть карту"}, {"done", "Done", "Выполнено"}, {"party", "Party", "Отряд"}, {"persona", "Persona", "Персона"},
    {"start", "Start or load a game", "Начните или загрузите игру"}, {"paused", "Loading...", "Загрузка..."}, {"knocked", "Knocked out", "Без сознания"},
    {"you", "You are here", "Вы здесь"}, {"door", "Closed door", "Закрытая дверь"}, {"stairs", "Way back", "Вход"}, {"exit", "Next floor", "Дальше"}, {"unexplored", "Not explored", "Не исследовано"},
};
inline constexpr const char* Weekdays[2][7]{{"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"}};
inline constexpr const char* Times[2][6]{{"Early Morning", "Morning", "Lunchtime", "Afternoon", "After School", "Evening"},
                                         {"Раннее утро", "Утро", "Обед", "Полдень", "После уроков", "Вечер"}};
inline constexpr const char* Weather[2][8]{{"Sunny", "Rain", "Cloudy", "Snow", "Fog", "Storm", "Storm passing", "Thunder"},
                                           {"Ясно", "Дождь", "Облачно", "Снег", "Туман", "Гроза", "После грозы", "Гроза"}};
inline constexpr const char* Months[2][12]{{"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
                                           {"Январь", "Февраль", "Март", "Апрель", "Май", "Июнь", "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"}};
struct Ailment { unsigned bit; const char* en; const char* ru; };
/// Unit status bits, named after the skills that inflict them (SKILL.TBL +0x20 masks).
inline constexpr Ailment Ailments[]{{0x80000, "KO", "Без сознания"}, {0x2, "Rage", "Ярость"}, {0x4, "Fear", "Страх"}, {0x8, "Silence", "Немота"},
    {0x10, "Panic", "Паника"}, {0x20, "Poison", "Яд"}, {0x40, "Exhaustion", "Истощение"}, {0x80, "Enervation", "Старость"}, {0x100001, "Down", "Сбит с ног"}};
inline constexpr const char* Stages[2][3]{{"Atk", "Def", "Agi"}, {"Атк", "Защ", "Лов"}};
struct Messages { const char *equipped, *worn, *used, *busy, *changed, *refused_item, *refused, *failed; };
inline constexpr Messages Notes[2]{
    {"Persona equipped", "Equipment changed", "Item used", "Not possible right now: only while walking around", "The game has changed, try again", "It would have no effect", "Already equipped", "The game did not accept the change"},
    {"Персона активирована", "Экипировка изменена", "Предмет использован", "Сейчас нельзя: только при свободном перемещении", "Данные изменились, попробуйте ещё раз", "Эффекта не будет", "Уже надето", "Игра не приняла изменение"}};
} // namespace p4g_labels
