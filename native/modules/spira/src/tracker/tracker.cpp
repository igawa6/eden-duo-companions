#include "tracker.h"

#include <cstddef>
#include <iterator>

namespace spira::tracker {
namespace {

// Group and item order are persistent bit positions. The second group also
// follows the live primer (X) or dressphere (X-2) ownership word.
template <std::size_t N>
constexpr Group make_group(const char* name, const Item (&items)[N]) {
    static_assert(N > 0 && N <= max_items);
    return {name, items, static_cast<int>(N)};
}

constexpr Item x_story[] = {
    {"Zanarkand", "Reach the stadium, then follow Auron along the highway."},
    {"Submerged ruins", "Light the fire, then dive from the salvage ship. Check the deck for I."},
    {"Besaid", "Visit the temple and open the hidden chest before leaving the island."},
    {"S.S. Liki", "Check the chocobo engine room for primer III before reaching Kilika."},
    {"Kilika", "Walk through the forest to the temple. Use the fire to open the trials."},
    {"S.S. Winno", "Save below deck before trying the Jecht Shot at the bow."},
    {"Luca", "Check both stadium basements, then finish the blitzball tournament."},
    {"Mi'ihen Highroad", "Rest at Rin's agency. Explore the old road before the checkpoint."},
    {"Mushroom Rock", "Ride the stone lifts to command headquarters above the valley."},
    {"Djose", "Charge the temple pedestal. Check the room off the main hall next day."},
    {"Moonflow", "Cross by shoopuf and search the north wharf before heading inland."},
    {"Guadosalam", "Visit the mansion and the Farplane. Return for Lulu's crest."},
    {"Thunder Plains", "Talk to Rikku and Rin at the inn before going to Yuna's room."},
    {"Macalania Woods", "After Spherimorph, consider backtracking for the Besaid Jecht Sphere."},
    {"Lake Macalania", "Take the hidden temple treasure now. Returning later is much harder."},
    {"Bikanel", "Regroup in the desert. Save in a fresh slot before entering Home."},
    {"Home", "One visit. Check primers XIX, XX and XXI before leaving the corridors."},
    {"Airship", "Prepare for a deck battle. Have items ready to cure poison and stone."},
    {"Bevelle", "Grab primer XXII in Priests' Passage before entering the trials."},
    {"Via Purifico", "Explore both routes. The submerged fight rewards healing items."},
    {"Calm Lands", "Visit the arena in the east. Buy Capture weapons for the climb ahead."},
    {"Mt. Gagazet", "Use Lancet in Kimahri's duel. Check the columns on the upper path."},
    {"Mountain caves", "Prepare the three swimmers and complete both underwater trials."},
    {"Zanarkand Dome", "Trace the floor shapes. Find the Sun Crest before leaving the summit."},
    {"Airship navigation", "Speak with Yuna, then visit Highbridge. Save before the next flight."},
    {"Final approach", "Bring ranged attacks to the airship deck and finish the approach."},
    {"Inside Sin", "Keep a separate save at the last sphere before the tower."},
    {"Journey complete", "Finish the final sequence. Keep the earlier save for optional hunts."},
};

constexpr Item x_primers[] = {
    {"I / Salvage ship", "Search the stern on deck. A missed copy turns up at Bikanel's oasis."},
    {"II / Besaid", "Look beside the counter in the Crusaders' lodge. Take it early."},
    {"III / S.S. Liki", "Power room, bottom right. A spare waits in Wakka's tent in the desert."},
    {"IV / Kilika", "Explore the tavern near the dock. Look by the counter."},
    {"V / S.S. Winno", "Check the bridge on the trip to Luca. A spare is near Kimahri on Bikanel."},
    {"VI / Luca Stadium", "Basement B. Check the feet of the player in green trousers on the left."},
    {"VII / Luca Theater", "Search the red carpet by the stairs in the reception hall."},
    {"VIII / Mi'ihen Highroad", "Rin hands this one over during the stop at the travel agency."},
    {"IX / Mi'ihen Newroad", "Check the ground on the bend north of Rin's agency. Slow the chocobo."},
    {"X / Mushroom Rock", "Follow the curved ledge on the Precipice to its dead end."},
    {"XI / Djose Highroad", "Walk behind the foreground rock pillar. The camera can hide the book."},
    {"XII / Moonflow", "Climb the ramp to the covered stand at the north shoopuf wharf."},
    {"XIII / Guadosalam", "Enter the house with a thick root in the middle. Look left of it."},
    {"XIV / Thunder Plains", "At the inn, talk to Rikku then tell Rin your studies are going well."},
    {"XV / Macalania Woods", "Lake Road. Check the side path near O'aka and the save sphere."},
    {"XVI / Lake Macalania", "Outside the travel agency, look just left of the building."},
    {"XVII / Central Sanubia", "Search the shadows under the desert ruins west of the save sphere."},
    {"XVIII / Central Sanubia", "Check the sign leading toward Home near the northern exit."},
    {"XIX / Home entrance", "Missable. Look left by the burning wreckage before going inside."},
    {"XX / Home quarters", "Missable. Double back to the living quarters and check by the wall map."},
    {"XXI / Home corridor", "Missable. Follow the right fork to the flickering door at the far end."},
    {"XXII / Bevelle", "Missable. Check Priests' Passage on the approach to the trials."},
    {"XXIII / Calm Lands", "Walk along the high cliff at the northwest edge of the plains."},
    {"XXIV / Remiem", "After crossing the bridge, take the left path past the chocobo."},
    {"XXV / Stolen Fayth", "Search the short western spur near the save sphere in the cavern."},
    {"XXVI / Omega Ruins", "Follow the back wall of the chamber with four treasure chests."},
};

constexpr Item x_celestial[] = {
    {"Cloudy Mirror", "Win the race at Remiem Temple. Ignore chests on this run."},
    {"Celestial Mirror", "Reunite the Macalania family. Show the mirror at the crystal above."},
    {"Tidus / Caladbolg", "Beat the Calm Lands trainer. Walk down the now open northwest slope."},
    {"Tidus / Sun Crest", "In the Dome's last arena, use the stairs to reveal the chest."},
    {"Tidus / Sun Sigil", "Beat the catcher race with adjusted time below zero. Avoid the birds."},
    {"Yuna / Nirvana", "Capture all nine Calm Lands species. Open the chest at the arena."},
    {"Yuna / Moon Crest", "Swim around the rocks to the small cove off Besaid beach."},
    {"Yuna / Moon Sigil", "Beat all eight of Belgemine's summons at Remiem, then send her."},
    {"Auron / Rusty Sword", "In the gorge, follow the path right of the Stolen Fayth entrance."},
    {"Auron / Masamune", "Take the sword to Mi'ihen's statue on Mushroom Rock Road. Read the glyph."},
    {"Auron / Saturn Crest", "Check the dead end at the southern tip of Mi'ihen Oldroad."},
    {"Auron / Saturn Sigil", "Unlock ten arena creations across Area and Species Conquest combined."},
    {"Wakka / World Champion", "Place in the top three at a blitz tournament. Visit the Luca cafe."},
    {"Wakka / Mercury Crest", "Search the lockers in the Aurochs' room under Luca Stadium."},
    {"Wakka / Mercury Sigil", "Earn all three extra reels. Watch for this league prize and win it."},
    {"Kimahri / Spirit Lance", "Pray at three glowing stones. Follow the ghost to a broken tower."},
    {"Kimahri / Jupiter Crest", "Look behind the pillars on Gagazet just beyond the summit fight."},
    {"Kimahri / Jupiter Sigil", "After gaining the airship, clear both Macalania butterfly courses."},
    {"Lulu / Onion Knight", "After the Baaj water battle, dive into the southern crevice."},
    {"Lulu / Mars Crest", "Revisit the Farplane from Guadosalam. Open the chest on the left."},
    {"Lulu / Mars Sigil", "Dodge 200 lightning strikes in a row. Check the chest outside the inn."},
    {"Rikku / Godhand", "Enter GODHAND on the airship. Search the end of the new ravine."},
    {"Rikku / Venus Crest", "Open the chest in a sand pit in western Sanubia."},
    {"Rikku / Venus Sigil", "Finish the ten gatekeepers. Enter the valley behind the sandstorm."},
};

constexpr Item x_aeons[] = {
    {"Valefor", "Complete the Besaid trial. Revisit the village dog for a second Overdrive."},
    {"Besaid / Rod of Wisdom", "Place the Destruction Sphere where the Besaid Sphere came from."},
    {"Ifrit", "Cross Kilika Woods and clear the fire puzzle inside the temple."},
    {"Kilika / Red Armlet", "Take the Destruction Sphere down the steps and use the wall recess."},
    {"Ixion", "Cross the charged floor at Djose and finish the upper puzzle."},
    {"Djose / Magic Sphere", "Ride the lift back down for a glowing glyph, then take the sphere up."},
    {"Shiva", "Reach the inner chamber of the temple on Lake Macalania."},
    {"Macalania / Luck Sphere", "Reset the pedestal to get the Destruction Sphere. Take it downstairs."},
    {"Bahamut", "Use the platform tracks to finish the Bevelle temple trial."},
    {"Bevelle / HP Sphere", "The required chest is on the exit path. The Knight Lance is optional."},
    {"Zanarkand / Magistral Rod", "Return by airship. Light three white squares, then four in the big room."},
    {"Yojimbo", "Enter the Stolen Fayth cavern below the gorge. Save gil to negotiate."},
    {"Anima", "Find Baaj by airship search. Light the statues with all six treasures."},
    {"Flower Scepter", "Defeat Belgemine's Bahamut in Remiem Temple."},
    {"Blossom Crown", "Capture each Gagazet species, including the three found underwater."},
    {"Magus Sisters", "Gather the other aeons. Use the crown and scepter at Remiem's seal."},
};

constexpr Item x_jecht[] = {
    {"Macalania / spring", "Automatic after Spherimorph. Earlier locations now have recordings."},
    {"Besaid Village", "Right of the temple. Backtrack now to avoid a difficult later fight."},
    {"S.S. Liki", "Take the ferry from Besaid to Kilika. Check beside the captain."},
    {"Luca Stadium", "Basement A, just outside the Aurochs' locker room."},
    {"Mi'ihen Oldroad", "Go south to the dead end near Auron's crest chest."},
    {"Mushroom Rock / Auron", "Ride up to the Precipice. Check the ridge near the lift."},
    {"Moonflow", "Search the south wharf before boarding the shoopuf."},
    {"Thunder Plains", "Look beside a lightning tower in the southern half."},
    {"Macalania / entrance", "From the Thunder Plains, check the right side as you enter the woods."},
    {"Mt. Gagazet / Braska", "Explore the side path off the mountain trail before the caves."},
};

constexpr Item x_arena[] = {
    {"Calm Lands / 9", "Finish each species with a Capture weapon. Try northwest for Malboro."},
    {"Besaid / 3", "Hunt Dingo, Condor and Water Flan on the island trails."},
    {"Kilika / 4", "In the woods, look for Dinonix, Killer Bee, Ragora and Yellow Element."},
    {"Mi'ihen Highroad / 8", "Check the old road for Ipiria and Vouivre."},
    {"Mushroom Rock / 7", "Walk the upper road to the Precipice for Garuda."},
    {"Djose Road / 7", "Try the north fork for Simurgh. Ochu on the Moonflow road counts too."},
    {"Thunder Plains / 8", "Pray at a glowing stone for Qactuar. Try the north for Iron Giant."},
    {"Macalania / 10", "Cover the woods and the frozen lake. Xiphos lives in the woods."},
    {"Bikanel / 6", "Hunt Zu and Sand Worm near the ruins. Check the valley for Cactuar."},
    {"Stolen Fayth cavern / 9", "Look for Tonberry in green rooms near the back of the cave."},
    {"Mt. Gagazet / 12", "Dive for Splasher, Achelous and Maelspike. Check Zanarkand too."},
    {"Inside Sin / 9", "Capture both Gemini types. Their weapons tell the two apart."},
    {"Omega Ruins / 10", "Look for Master Tonberry. Equip First Strike for dangerous ambushes."},
};

constexpr Item x_cactuars[] = {
    {"1 / Tomay", "Read the west desert glyph. Search the oasis and return each sphere."},
    {"2 / Rovivea", "In the eastern desert, check the west pocket near the central exit."},
    {"3 / Chava", "Read the second sign to the left of the west desert glyph."},
    {"4 / Alek", "Northwest of the central save sphere. Approach the pair in the ruins."},
    {"5 / Aloja", "Found with Alek. Return both spheres from this shared encounter."},
    {"6 / Vachella", "Touch the save sphere under the tent in the eastern desert."},
    {"7 / Robeya", "Look inside the chest at the far west edge of the central desert."},
    {"8 / Isrra", "Leave the western desert and return. Look in a sand pit."},
    {"9 / Elio", "Enter the oasis on foot, then follow the trail to the airship deck."},
    {"10 / Flaile", "Return Elio's sphere and look behind you. Watch movement over sound."},
};

constexpr Item x_hunts[] = {
    {"Ultima Weapon", "Search for the Omega Ruins by airship and follow the first level."},
    {"Omega Weapon", "Beyond Ultima, follow the platforms. Use Lancet to learn Nova."},
    {"Dark Valefor", "Prepare before approaching the village entrance on Besaid."},
    {"Dark Ifrit", "Speak to the woman near the north end of the desert above Home."},
    {"Dark Ixion", "Find the soldier in the northern Thunder Plains. Fight twice."},
    {"Dark Shiva", "Return to the entrance of Macalania Temple."},
    {"Dark Bahamut", "Revisit the last arena in the Zanarkand Dome."},
    {"Dark Anima", "Repeat Wakka's ball trial. Return to Gagazet's entrance."},
    {"Dark Yojimbo", "Win five fights in the Stolen Fayth cavern without leaving or reloading."},
    {"Dark Magus Sisters", "Approach Mushroom Rock from Mi'ihen. Run up the road to split the trio."},
    {"Nemesis", "Catch ten of each fiend and beat every other arena creation."},
    {"Penance", "Defeat every Dark Aeon, then select Penance on the airship."},
};

constexpr Group ffx[] = {
    make_group("Story route", x_story),
    make_group("Al Bhed primers", x_primers),
    make_group("Celestial weapons", x_celestial),
    make_group("Aeons & trials", x_aeons),
    make_group("Jecht spheres", x_jecht),
    make_group("Area conquests", x_arena),
    make_group("Cactuar village", x_cactuars),
    make_group("Optional bosses", x_hunts),
};

constexpr Item x2_story[] = {
    {"1 / Luca docks", "During the chase, stop at the second dock and talk to the moogle."},
    {"1 / First flight", "Meet the Celsius crew. Rest in the cabin once in each chapter."},
    {"1 / Floating Ruins", "Beat the timer on Gagazet. Look for the Muscle Belt before facing Boris."},
    {"1 / Besaid", "Ask around the village for four digits. Enter them at the cave."},
    {"1 / Mushroom Rock", "Follow the pair down the ravine. Invite Clasko aboard after the mission."},
    {"1 / Djose and Bikanel", "Pick up Gippal's letter at Djose and show it to Nhadala at the dig."},
    {"1 / Moonflow", "Speak to Tobli first. Find the driver to the south and guard the cargo."},
    {"1 / Macalania", "Talk to Tromell four times at the spring. Look for O'aka in the woods."},
    {"1 / Zanarkand", "Collect the clues in the dome. Check the chests along the way."},
    {"1 / Kilika", "Leave the woods and temple mission until you're done exploring."},
    {"2 / Sphere handoff", "Keep a save before choosing. This route follows the Youth League."},
    {"2 / Three uniforms", "Visit Djose's road, Bikanel's oasis and the Gagazet hot springs."},
    {"2 / Chateau Leblanc", "Use the uniforms in Guadosalam. Search the rooms behind the secret door."},
    {"2 / Bevelle", "In the underground lift puzzle, raise the path to the Dark Knight chest."},
    {"3 / CommSphere stops", "Visit regions to let Shinra set up cameras before finishing Djose."},
    {"3 / Two temples", "Clear Besaid and Kilika. Return to Bevelle now for Crimson Sphere 1."},
    {"3 / Luca tournament", "Win three Sphere Break matches, then play Shinra for Lady Luck."},
    {"3 / Desert detour", "Start the gatekeeper search at Cactuar Nation. Six are available now."},
    {"3 / Djose finale", "Clear the temple. In the dark, tap confirm until you hear four whistles."},
    {"4 / First broadcasts", "View Shinra's feeds. Check them again after the next bridge briefing."},
    {"4 / Moonflow chase", "Catch up with Tobli, then check the last feeds before the show."},
    {"4 / Thunder Plains", "Clear the cave. After the concert, see Leblanc before talking to Shinra."},
    {"5 / Regional episodes", "Visit Zanarkand early. Wrap up local stories before the final dive."},
    {"5 / Farplane", "Choose a route down. Note the sequence at each musical barrier."},
    {"5 / Clear data", "After the credits, keep the clear data in a separate slot for New Game+."},
};

constexpr Item x2_dress[] = {
    {"Gunner", "Yuna's starting job. Check the Garment Grid after the opening battle."},
    {"Gun Mage", "Escort Tobli's cargo in Ch. 1. If skipped, sell six tickets in Ch. 2."},
    {"Alchemist", "Take Clasko to the Calm Lands. Help clear fiends out of the ranch."},
    {"Warrior", "Paine starts with this sphere on her grid."},
    {"Samurai", "Ch. 3 Kilika Temple floor after two Daevas. Try a chest here in Ch. 5."},
    {"Dark Knight", "Ch. 2 Bevelle underground. Use the three lifts to reach the side chest."},
    {"Berserker", "Ch. 3 win all six battles at the Lake Macalania travel agency."},
    {"Songstress", "Complete the opening pursuit in Luca to recover this sphere."},
    {"Black Mage", "Ch. 1 examine the sphere from Gagazet aboard the Celsius."},
    {"White Mage", "Ch. 1 defeat the Flame Dragon inside Besaid's cave."},
    {"Thief", "Rikku starts with this sphere on her grid."},
    {"Trainer", "Pick Kimahri's middle reply in Ch. 2. Return to Gagazet in Ch. 3."},
    {"Lady Luck", "Beat Shinra at Sphere Break in Luca in Ch. 3 or challenge him in Ch. 5."},
    {"Mascot", "Finish all 15 regional episodes or win the Youth League Cup in the arena."},
    {"Floral Fallal", "Ch. 2 look along the Djose Highroad on the uniform hunt."},
    {"Machina Maw", "Ch. 2 take the hover to Bikanel's oasis during the uniform hunt."},
    {"Full Throttle", "Ch. 1 or 2 talk to Tromell four times at the Macalania spring."},
    {"Psychic", "Win the Standard Cup at Shinra's Fiend Arena."},
    {"Festivalist", "Talk to Brother on your first visit to the Celsius in Ch. 1."},
};

constexpr Item x2_crimson[] = {
    {"1 / Under Bevelle", "Ch. 3 after Besaid and Kilika, check the floor past Bevelle's Malboro."},
    {"2 / Farplane", "Ch. 3 automatic during the events after Djose Temple."},
    {"3 / Farplane", "Ch. 3 received alongside Sphere 2. Watch both records on the Celsius."},
    {"4 / Guadosalam", "Ch. 3 search the chests off the chateau's hidden passage in Guadosalam."},
    {"5 / Celsius", "Ch. 4 after the show, visit Leblanc in the engine room before Shinra."},
    {"6 / Via Infinito", "Ch. 5 enter the dungeon from Bevelle and check the starting floor."},
    {"7 / Mushroom Rock", "Ch. 2 follow the ravine to the Den of Woe and meet Nooj."},
    {"8 / Via Infinito", "Ch. 5 clear cloister 20 and collect the sphere after Aranea."},
    {"9 / Mushroom Rock", "Ch. 1 trail Ormi and Logos down the ravine during the road mission."},
    {"10 / Guadosalam", "Ch. 2 search the secret passage rooms during the chateau infiltration."},
    {"Den of Woe", "Ch. 5 take all ten spheres to the sealed door below Mushroom Rock Road."},
};

constexpr Item x2_gate[] = {
    {"1 / Lobivia", "Ch. 3 or 5 ask each mother for clues. Start at the Bikanel oasis."},
    {"2 / Toumeya", "Look for a sunbather on Besaid beach."},
    {"3 / Lobeira", "Open a chest in the hidden section of Chateau Leblanc in Guadosalam."},
    {"4 / Areq", "Look for a chocobo between the north Calm Lands and Gagazet."},
    {"5 / Arroja", "Shares a ride with Areq. One stop takes care of both keepers."},
    {"6 / Islaya", "Enter Thunder Plains from Macalania. Check the stone east of the shelter."},
    {"7 / Chiapa", "Ch. 5 cross the Kilika Woods bridge, turn right and climb the fallen tree."},
    {"8 / Erio", "Head down from Gagazet's summit to the Prominence."},
    {"9 / Bartschella", "Visit Dona's house in Kilika. Look at the foot of the stairs."},
    {"10 / Frailea", "Back in Bikanel, enter the Cactuar Hollow. Prepare for a timed dash."},
};

constexpr Item x2_episodes[] = {
    {"Zanarkand", "Visit early in Ch. 5. Pair up the monkeys in the dome back in Ch. 2."},
    {"Besaid", "Meet Beclem by the boat. Bring his sphere to Wakka at the overlook."},
    {"Kilika", "Find Dona at Kilika's gate. Continue through the woods to the temple."},
    {"Luca", "After the blitzball event, go to the overlook and follow the moogle."},
    {"Mi'ihen Highroad", "Help Rin in Ch. 4. Aim to implicate the Chocobo Eater for his verdict."},
    {"Mushroom Rock", "On the Youth League route, win the tournament at the road."},
    {"Djose", "Beat Experiment early. Dig until all three stats reach 5, repair and win."},
    {"Moonflow", "Save all cargo in Ch. 1, sell ten tickets in Ch. 2 and join the show now."},
    {"Guadosalam", "Stop Garik in Ch. 3. Visit Tromell twice to hear both conversations."},
    {"Thunder Plains", "Secure the towers and follow the path into the new cave to find Cid."},
    {"Macalania", "Help the musicians in Ch. 2. Check the spring near the campsite now."},
    {"Bikanel", "Gather the ten gatekeepers, then face Angra Mainyu at the camp."},
    {"Bevelle", "Approach the city entrance for the scene with Maroda."},
    {"Calm Lands", "Raise one company's publicity to level 5. Visit the travel agency."},
    {"Mt. Gagazet", "Settle the summit fight in Ch. 3. Go back to find Kimahri and Garik."},
};

constexpr Item x2_mastery[] = {
    {"Aurora Rain", "Floral Fallal HP. Search the back of the Cavern of the Stolen Fayth."},
    {"Twilight Rain", "Floral Fallal damage. Drop down by the bridges on Besaid's Waterfall Way."},
    {"Machina Reactor", "Machina Maw HP. Open the Ruin Depths beneath the Calm Lands ranch."},
    {"Machina Booster", "Machina Maw damage. Search near the lift to Youth League headquarters."},
    {"Corpus Invictus", "Full Throttle HP. Solve the numbered doors in the Thunder Plains cave."},
    {"Victor Primoris", "Full Throttle damage. Check chocobo jumps on Mi'ihen's Newroad."},
    {"Magical Dances Vol. I", "For MP Mambo, take the Crimson Spheres to the Den of Woe and clear it."},
    {"Magical Dances Vol. II", "For Magical Masque, beat Experiment with all three stats at level 5."},
};

constexpr Item x2_bullets[] = {
    {"Fire Breath", "Let Balivarha hit your Gun Mage with the attack to learn it."},
    {"Seed Cannon", "Keep a Cephalotus or Leucophylla alive until it fires at your Gun Mage."},
    {"Stone Breath", "Equip Stoneproof before facing Dolmen, Epitaph, Monolith or Tomb."},
    {"Absorb", "Wait for Haizhe or Protochimera to drain your Gun Mage."},
    {"White Wind", "Confuse a Coeurl or Bully Cap so it can heal your party."},
    {"Bad Breath", "Guard against status effects before taking on a Malboro."},
    {"Mighty Guard", "Confuse a Haizhe so it can cast its protective spell on your party."},
    {"Supernova", "Seek out Ultima Weapon while it is in its normal form."},
    {"Cry in the Night", "Reduce an Oversouled Mega Tonberry to low HP. Keep your Gun Mage ready."},
    {"Drill Shot", "Bevelle or Den of Woe. Have a Gun Mage change Baralai's HP the 10th time."},
    {"Mortar", "Ch. 5 Den of Woe. Drop Gippal below 75% HP, then wait for the shot."},
    {"Annihilator", "Djose's Experiment needs Special at level 5. Watch for Lifeslicer first."},
    {"Heaven's Cataract", "Try Gucumatz or Kukulcan. Chac also uses this in Via Infinito."},
    {"1000 Needles", "Fight a Cactuar with more than 1,000 HP on your Gun Mage."},
    {"Storm Cannon", "Face Ironside. Heal between blasts while your Gun Mage waits."},
    {"Blaster", "Try Coeurl or Queen Coeurl. Keep a second party member ready to revive."},
};

constexpr Item x2_via[] = {
    {"Entrance / Bevelle", "Ch. 5 follow the Kinderguardians into the side room in Bevelle Temple."},
    {"20 / Aranea", "Bring poison protection and pick up Crimson Sphere 8 after the fight."},
    {"40 / Black Elemental", "Use Gunner's Tableturner to turn its high defense against it."},
    {"60 / Concherer", "Guard against poison and keep a revival item ready for Megaton Press."},
    {"80 / Chac", "Cure petrification immediately. A follow-up hit can shatter the target."},
    {"100 / Paragon", "Heal before the last hit. The next battle carries over your HP and MP."},
    {"100 / Trema", "Keep Protect up. Expect Meteor around half and quarter health."},
};

constexpr Group ffx2[] = {
    make_group("Chapter route", x2_story),
    make_group("Dresspheres", x2_dress),
    make_group("Crimson spheres", x2_crimson),
    make_group("Cactuar keepers", x2_gate),
    make_group("Ch. 5 episodes", x2_episodes),
    make_group("Dressphere upgrades", x2_mastery),
    make_group("Blue Bullets", x2_bullets),
    make_group("Via Infinito", x2_via),
};

static_assert(std::size(ffx) <= max_groups && std::size(ffx2) <= max_groups);
static_assert(ffx[primer_group].items == x_primers && std::size(x_primers) == 26);
static_assert(ffx2[dressphere_group].items == x2_dress && std::size(x2_dress) == 19);
constexpr Group empty = {"", nullptr, 0};

bool valid(const Group& g) {
    return g.items && g.size > 0 && g.size <= max_items;
}

}  // namespace

int groups(bool x2) {
    return static_cast<int>(x2 ? std::size(ffx2) : std::size(ffx));
}

const Group& group(bool x2, int i) {
    if (i < 0 || i >= groups(x2)) return empty;
    return x2 ? ffx2[i] : ffx[i];
}

Flags mask(const Group& g) {
    return valid(g) ? (Flags{1} << g.size) - 1 : 0;
}

bool checked(const Group& g, Flags flags, int index) {
    return valid(g) && index >= 0 && index < g.size && (flags & (Flags{1} << index)) != 0;
}

int count(const Group& g, Flags flags) {
    int n = 0;
    for (flags &= mask(g); flags; flags &= flags - 1) ++n;
    return n;
}

Flags milestones(bool x2, int story, int chapter) {
    if (x2) {
        // Only a later chapter confirms mandatory missions. Side trips and
        // optional actions in route hints stay outside this completion mask.
        if (chapter < 2 || chapter > 5) return 0;
        const auto bit = [](unsigned i) { return Flags{1} << i; };
        Flags done = bit(0) | bit(1) | bit(2) | bit(3) | bit(8) | bit(9);
        if (chapter >= 3) done |= bit(10) | bit(11) | bit(12) | bit(13);
        if (chapter >= 4) done |= bit(15) | bit(18);
        if (chapter >= 5) done |= bit(20) | bit(21);
        return done;
    }

    // Use the next mandatory event past each route stop. Known temporary
    // regressions in the event counter stay on the same side of each cut.
    // The final scene cannot confirm that the player finished watching it.
    if (story <= 0 || story > 3400) return 0;
    constexpr int after[] = {
        42, 114, 228, 294, 372, 425, 734, 802, 961, 1040, 1104, 1300,
        1400, 1485, 1700, 1800, 1950, 2120, 2220, 2275, 2505, 2585,
        2635, 2900, 2970, 3205, 3300,
    };
    static_assert(std::size(after) + 1 == std::size(x_story));
    unsigned n = 0;
    while (n < std::size(after) && story >= after[n]) ++n;
    return (Flags{1} << n) - 1;
}

int next(const Group& g, int current, int direction, Flags flags, bool skip_checked) {
    if (!valid(g) || current < -1 || current >= g.size ||
        (direction != 1 && direction != -1)) return -1;
    if (current == -1 && direction < 0) current = 0;
    for (int step = 0; step < g.size; ++step) {
        current += direction;
        if (current < 0) current = g.size - 1;
        if (current == g.size) current = 0;
        if (!skip_checked || !checked(g, flags, current)) return current;
    }
    return -1;
}

}  // namespace spira::tracker
