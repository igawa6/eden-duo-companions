// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop test, no game data: the quest and villager text readers on made-up item lists and
// made-up text tables in made-up zips (ddv_test_files.h), laid out as 1.25.3 lays them out.
#include "ddv_text.h"
#include "ddv_test_files.h"
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {
int failures = 0;
void Check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++failures;
    }
}
} // namespace

int main() {
    using namespace ddv;
    using namespace ddv_test;
    using namespace std::chrono_literals;
    using u8 = std::uint8_t;

    // ---- item lists ----
    const auto list = ItemList({{2070000001, "Story!Quest_One", "Story/Quest_One.Story!Quest_One_DisplayName"},
                                {2070000002, "Story!Hidden", ""},
                                {10000001, "Made!Pat", "Character.Made!Pat_DisplayName"}});
    const auto items = ParseItemList(list);
    Check(items && items->size() == 2, "records with a name key");
    if (items && items->size() == 2) {
        Check((*items)[0].first == 2070000001 && (*items)[0].second == "Story/Quest_One.Story!Quest_One_DisplayName",
              "id and name key");
        Check((*items)[1].first == 10000001 && (*items)[1].second == "Character.Made!Pat_DisplayName", "second record");
    }
    auto cut = list;
    cut.resize(cut.size() - 5);
    Check(!ParseItemList(cut), "a list cut short");
    Check(ParseItemList({}) && ParseItemList({})->empty(), "an empty list");
    Check(!ParseItemList(std::vector<u8>{0x01, 0x03, 0x0f, 0x00, 0x00}), "a record that does not parse");

    // ---- text tables ----
    const auto table = LocTable({{"Story!Quest_One_DisplayName", "A Made-Up Quest"}, {"k2", "Second"}});
    std::map<std::string, std::string> seen;
    Check(ForEachLocEntry(table, [&](std::string_view k, std::string_view v) { seen[std::string{k}] = v; }),
          "table parses");
    Check(seen.size() == 2 && seen["Story!Quest_One_DisplayName"] == "A Made-Up Quest" && seen["k2"] == "Second",
          "table entries");
    Check(!ForEachLocEntry(std::vector<u8>{0x0a, 0x7f, 0x01}, [](std::string_view, std::string_view) {}),
          "a broken table");

    // ---- text keys ----
    const auto split = SplitTextKey("Story/Quest_One.Story!Quest_One_DisplayName");
    Check(split && split->first == "Story/Quest_One.locbin" && split->second == "Story!Quest_One_DisplayName",
          "key -> member and key");
    Check(!SplitTextKey("NoTable") && !SplitTextKey(".key") && !SplitTextKey("table."), "keys without a table");

    // ---- cleaning: the private build's text tool's rules ----
    Check(CleanText("Collect <ActivityItem>Wood</ActivityItem> now") == "Collect Wood now", "tags removed");
    Check(CleanText("a < b > c") == "a c" && CleanText("1 < 2") == "1 < 2" && CleanText("<<b>x") == "<x",
          "only whole tags are removed");
    Check(CleanText("Pat\xE2\x80\x99s \xE2\x80\x9C" "best\xE2\x80\x9D \xE2\x80\x93 day") == "Pat's \"best\" - day",
          "curly quotes and en dash");
    Check(CleanText("Wait\xE2\x80\x94now\xE2\x80\xA6") == "Wait - now...", "em dash and ellipsis");
    Check(CleanText("\xE2\x80\xA2 One\xC2\xA0two") == "- One two", "bullet and no-break space");
    Check(CleanText("Brand\xE2\x84\xA2\xC2\xAE \xE2\x99\xA5 love") == "Brand love", "trade marks and hearts dropped");
    Check(CleanText("Caf\xC3\xA9 \xE4\xB8\xAD ok") == "Caf\xC3\xA9 ok", "Latin-1 kept, the rest dropped");
    Check(CleanText("Line\nbreak\ttab") == "Linebreaktab", "control characters dropped as the tool drops them");
    Check(CleanText("  a   b \xC2\x85 c  ") == "a b c", "spaces run together and trimmed");
    Check(CleanText("bad \xFF\xC3 byte") == "bad byte", "bytes that are not UTF-8 dropped");
    Check(CleanText("<br>") == "", "nothing left");

    // ---- placeholders ----
    Check(FillIn("Talk to {TargetNPC}.", "Pat") == "Talk to Pat.", "villager filled in");
    Check(FillIn("Ask {targetNpc} or {TargetCharacter}", "Pat") == "Ask Pat or Pat", "any case, both names");
    Check(FillIn("Bring {itemName} to {TargetNPC}", "") == "Bring the items to a villager",
          "items, and an unknown villager");
    Check(FillIn("Press {input_x} to jump {TargetAmount}.", "Pat") == "Press to jump.", "other placeholders dropped");
    Check(FillIn("Odd {brace", "Pat") == "Odd {brace", "an unclosed brace stays");

    // ---- the zip's directory ----
    const auto quest_one = LocTable({{"Story!Quest_One_DisplayName", "A Made-Up Quest"},
                                     {"Story!Quest_One_Step01_StepDescription", "Talk to {TargetNPC} at the <Lore>well</Lore>."}});
    const auto quest_three = LocTable({{"Secret!Quest_Three_DisplayName", "Case \xE2\x80\x9C" "Folded\xE2\x80\x9D"}});
    const auto chars = LocTable({{"Made!Pat_DisplayName", "Pat Example"}, {"Made!Sam_DisplayName", "Sam \xE2\x99\xA5"}});
    const auto zip = Zip({{"Character.locbin", chars}, {"Story/Quest_One.locbin", quest_one},
                          {"Secret/Quest_three.locbin", quest_three}}, true);
    const auto files = Files({{"loc.zip", zip}, {"stored.zip", Zip({{"A/B.locbin", V("abc")}}, false)},
                              {"cut.zip", std::vector<u8>(zip.begin(), zip.end() - 30)}});
    LocZip lz;
    Check(lz.Open(files, "loc.zip") && lz.Members() == 3, "zip directory");
    const auto m1 = lz.Read("story/quest_one.LOCBIN");
    Check(m1 && *m1 == quest_one, "member by name in any case (deflated)");
    Check(!lz.Read("Story/Nope.locbin"), "a member that is not there");
    LocZip st;
    Check(st.Open(files, "stored.zip") && st.Read("A/B.locbin") == V("abc"), "stored member");
    LocZip bad;
    Check(!bad.Open(files, "cut.zip") && !bad.Open(files, "missing.zip"), "cut or missing zip");

    // ---- Text, on its own thread ----
    const auto romfs = Files({{std::string{LocZipPath}, zip},
                              {std::string{MissionList},
                               ItemList({{2070000001, "Story!Quest_One", "Story/Quest_One.Story!Quest_One_DisplayName"},
                                         {2070000002, "Story!Hidden", ""},
                                         {2070000003, "Secret!Quest_Three", "Secret/Quest_Three.Secret!Quest_Three_DisplayName"},
                                         {2070000004, "Story!Gone", "Story/Gone.Story!Gone_DisplayName"}})},
                              {std::string{CharacterList},
                               ItemList({{10000001, "Made!Pat", "Character.Made!Pat_DisplayName"},
                                         {10000002, "Made!Sam", "Character.Made!Sam_DisplayName"},
                                         {10000003, "Made!Nobody", "Character.Made!Nobody_DisplayName"}})}});
    {
        Text text{romfs};
        Check(text.state() == Text::State::Loading && !text.Villager(10000001), "nothing before it starts");
        text.Start();
        Check(text.WaitIdle(5s), "reads in time");
        Check(text.state() == Text::State::Ready, "ready");
        Check(text.Villager(10000001) == "Pat Example" && text.Villager(10000002) == "Sam",
              "villager names, cleaned");
        Check(text.Villager(10000003) == "" && text.Villager(5) == "", "no name: empty");
        Check(!text.Quest(2070000001), "a quest name is asked for, not waited for");
        const std::string step_key = "Story/Quest_One.Story!Quest_One_Step01_StepDescription";
        Check(!text.Step(step_key), "a step is asked for");
        Check(!text.Quest(2070000003) && !text.Quest(2070000002) && !text.Quest(2070000004) && !text.Quest(7),
              "more asked");
        Check(!text.Step("Story/Quest_One.Story!Nope") && !text.Step("NoTable"), "missing steps asked");
        Check(text.WaitIdle(5s), "answers in time");
        Check(text.Quest(2070000001) == "A Made-Up Quest", "quest name");
        Check(text.Quest(2070000003) == "Case \"Folded\"", "a table stored in another case");
        Check(text.Quest(2070000002) == "" && text.Quest(2070000004) == "" && text.Quest(7) == "",
              "no name key, no table, unknown quest: empty");
        Check(text.Step(step_key) == "Talk to {TargetNPC} at the well.", "step text, cleaned, placeholder kept");
        Check(text.Step("Story/Quest_One.Story!Nope") == "" && text.Step("NoTable") == "", "missing steps: empty");
    }
    {
        Text text{Files({{std::string{MissionList}, ItemList({})}})};
        text.Start();
        Check(text.WaitIdle(5s) && text.state() == Text::State::Failed, "no text zip: failed");
        Check(!text.Villager(10000001) && !text.Quest(2070000001) && !text.Step("A.b"), "failed: nothing known");
        Check(text.WaitIdle(1s), "failed: never waits");
    }
    {
        Text never{romfs}; // destroyed without starting
        Text started{romfs};
        started.Start(); // destroyed while it reads or waits: joins
    }
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
