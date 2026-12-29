// Conversations and role changes are invented. No game or host files needed.
#include "ui/view.h"

#include <cassert>
#include <climits>
#include <iostream>

using namespace spira;
using namespace spira::ui;

namespace {
void say(Journal& j, Frame& f, const std::string& speaker, const std::string& body) {
    assert(speaker.size()<sizeof f.line.speaker && body.size()<sizeof f.line.text);
    std::snprintf(f.line.speaker,sizeof f.line.speaker,"%s",speaker.c_str());
    std::snprintf(f.line.text,sizeof f.line.text,"%s",body.c_str());
    j.observe(f);
}

void identities(Game game) {
    Journal j;
    Frame f;
    f.game=game;
    f.mode=Mode::Field;
    f.play_seconds=110;
    f.count=1;
    f.party[0].name="Scout";
    f.party[0].status="Warrior";
    say(j,f,"???","There's a light.");
    assert(j.conversation && !j.book().entries.back().portrait(f));
    f.party[0].name="???";
    assert(!j.book().entries.back().portrait(f));
    say(j,f,"","The light faded.");
    assert(!j.book().entries.back().portrait(f));

    // A line from someone outside the party stays anonymous to the art
    // reader, even if they join before the text finishes scrolling.
    say(j,f,"Pilot","Wait");
    f.party[0].name="Pilot";
    f.play_seconds=113;
    say(j,f,"Pilot","Wait until sunrise.");
    assert(j.book().entries.size()==3 && !j.book().entries.back().portrait(f));
    assert(j.book().entries.back().second==110);
    say(j,f,"Pilot","Now!");
    auto card=j.book().entries.back();
    assert(card.portrait(f)==&f.party[0]);
    f.party[0].name="Scout";
    assert(!card.portrait(f));
    f.count=2;
    f.party[1].name="Pilot";
    f.party[1].status="Warrior";
    assert(card.portrait(f)==&f.party[1]);
    f.party[1].status="Thief";
    assert(bool(card.portrait(f))==(game==Game::X));
    say(j,f,"Pilot","Now! Get ready.");
    assert(bool(j.book().entries.back().portrait(f))==(game==Game::X));
    f.party[1].status="KO";
    say(j,f,"Pilot","A wave!");
    assert(bool(j.book().entries.back().portrait(f))==(game==Game::X));
    f.party[1].status=nullptr;
    say(j,f,"Pilot","Look out!");
    assert(bool(j.book().entries.back().portrait(f))==(game==Game::X));
    f.party[1].status="Warrior";
    f.game=game==Game::X?Game::X2:Game::X;
    assert(!card.portrait(f));
    f.game=game;
    f.play_seconds=5;
    say(j,f,"","Dawn.");
    assert(j.book().entries.size()==1 && !j.book().entries.front().portrait(f));
}

void pages(Game game) {
    Journal j;
    View view;
    Frame f;
    f.game=game;
    f.mode=Mode::Field;
    f.count=1;
    f.play_seconds=INT_MAX;
    f.party[0].name="Scout";
    f.party[0].status="Warrior";
    j.observe(f);
    j.act("tab",int(Tab::Dialogue));
    auto paint=[&] {
        const auto& pixels=view.paint(j).pixels;
        assert(pixels.size()==W*H);
        for (auto v:pixels) assert(v>>24==255);
    };
    paint();
    const std::string wide(sizeof f.line.speaker-1,'W');
    const auto per_line=History::text_width*64/Canvas::glyph(body38,'W').advance;
    say(j,f,wide,std::string(per_line*3,'W'));
    assert(j.book().entries.size()==1);
    for (const auto& s:j.book().entries.back().lines) assert(s==std::string(per_line,'W'));
    paint();
    say(j,f,"???","Five lights.");
    paint();
    const std::string long_line(sizeof f.line.text-1,'W');
    say(j,f,"Scout",long_line);
    std::string restored;
    for (size_t i=2;i<j.book().entries.size();++i) {
        const auto& card=j.book().entries[i];
        assert(card.continuation==(i>2));
        assert(card.portrait(f)==&f.party[0]);
        for (const auto& s:card.lines) {
            assert(Canvas::width(body38,s)<=History::text_width);
            assert(Canvas::width(body31,s)<=968);
            restored+=s;
        }
    }
    assert(restored==long_line);
    paint();
    assert(j.act("history",-1));
    const auto before=j.book().first();
    say(j,f,"Scout","All clear.");
    assert(!j.book().following() && j.book().first()==before);
    paint();
    assert(j.act("history",0) && j.book().following());
    paint();
    // A missing archive must keep the complete line and controls legible,
    // including the fallback name, punctuation and timestamps.
    const auto fallback=view.paint(j).pixels;
    EdenDsmodHostApi unavailable{};
    unavailable.read_romfs=[](void*,const char*,uint64_t,void*,size_t)->size_t { return 0; };
    assert(view.paint(j,&unavailable).pixels==fallback);
}

void bookmarks(Game game) {
    Journal j;
    Frame f;
    f.game=game;
    f.play_seconds=100;
    f.mode=Mode::Field;
    f.count=1;
    auto tap=[&](int action){return j.act("history",action);};
    auto line=[&](const std::string& s){say(j,f,"Scout",s);};
    line("Wait");
    assert(!tap(5) && tap(4) && j.book().saved_count()==1);
    assert(!j.conversation);
    line("Wait for the tide.");
    line("Go!");
    line("Wait for the tide.");
    assert(tap(6) && tap(3));
    const auto& book=j.book();
    assert(book.saved_only && book.visible().size()==2 && !book.following());
    assert(book.visible()[0].lines[0]=="Wait for the tide.");
    assert(book.visible()[1].lines[0]=="Wait for the tide.");
    assert(book.visible()[0].message!=book.visible()[1].message);
    assert(tap(4) && book.saved_count()==1);
    assert(tap(0) && book.following() && !book.marked(book.entries.front()));
    assert(book.marked(book.entries.back()) && tap(4) && tap(5) && tap(3));
    assert(book.visible()[1].lines[0]=="Go!");
    assert(tap(3));
    line("Here.");
    assert(tap(-1) && tap(3));
    line("More.");
    assert(tap(3) && book.first()==0 && tap(0));
    assert(tap(3));
    for(int i=0;i<110;i++)line("Line "+std::to_string(i)+".");
    assert(book.saved_only && book.visible().size()==3);
    assert(book.visible()[1].lines[0]=="Go!" && !tap(1));
    assert(tap(4) && tap(4) && tap(4) && !tap(4));
    assert(book.saved_only && book.visible().empty());
    View view;
    view.paint(j);
    j.act("tab",int(Tab::Party));
    line("Open the log.");
    assert(j.conversation && book.following());
    line("W");
    assert(tap(6));
    line(std::string(sizeof f.line.text-1,'W'));
    assert(tap(3) && book.saved_count()>3);
    assert(tap(-1) && tap(5) && !book.saved_count() && !book.older);
    assert(tap(0));
    for(int n=0;n<110;n++){
        line("Card "+std::to_string(n)+".");
        assert(tap(6));
    }
    assert(tap(3) && book.visible().size()==History::capacity);
    assert(book.visible().front().lines[0]=="Card 14.");
    // A stale selector action cannot replace the current game's history.
    assert(!j.act("game",game==Game::X?1:0));
    assert(!j.books[game==Game::X].saved_count());
    assert(j.book().saved_count()==History::capacity);
    assert(tap(-1));
    f.play_seconds=5;
    line("Starting over.");
    assert(!book.saved_count() && book.following() && book.last()==1);
}

void wrapping() {
    // The last word alone would fit on a second line. Move the word before
    // it as well, and keep every word when the lines are joined again.
    std::string words="faint light";
    while (Canvas::width(body38,words)<=History::text_width) words="a "+words;
    auto remaining=words;
    const auto first=History::take(remaining);
    assert(remaining=="faint light" && first+" "+remaining==words);
}
} // namespace

int main() {
    wrapping();
    for (Game game:{Game::X,Game::X2}) {
        identities(game);
        pages(game);
        bookmarks(game);
    }
    std::cout<<"Session bookmarks, speaker visibility, costume changes and dialogue layouts passed\n";
}
