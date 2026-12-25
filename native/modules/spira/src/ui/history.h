#pragma once
#include "canvas.h"
#include "live.h"
#include <array>
#include <deque>
#include <string>

namespace spira::ui {
// Nothing here is serialized. Only confirmed visible text enters this window.
// Each entry fits a card, including when a long message needs several cards.
struct History {
    struct Card {
        std::string speaker;
        std::array<std::string,3> lines;
        int second = -1;
        bool continuation = false;
    };
    static constexpr int capacity=96;
    static constexpr int shown=3;
    std::deque<Card> entries;
    size_t older=0;
    uint64_t revision=0;
    int previous_time=-1;
    int quiet_ticks=0;
    std::string speaker, text;

    bool following() const { return !older; }
    bool previous() const { return entries.size()>shown+older; }
    size_t last() const { return entries.size()-older; }
    size_t first() const { return last()>shown?last()-shown:0; }
    bool navigate(int dir){
        if(dir==-1 && previous()){
            older=std::min(older+shown,entries.size()-shown);
        }else if(dir==1 && older){
            older=older>shown?older-shown:0;
        }else if(dir==0 && older){
            older=0;
        }else return false;
        return true;
    }

    template<size_t N> static std::string clean(const char (&input)[N]){
        std::string out;
        bool space=false;
        for(size_t i=0;i<N;++i){
            unsigned char c=input[i];
            if(!c)return out;
            if(c==' '||c=='\n'||c=='\t'||c=='\r'){space=!out.empty();continue;}
            if(c<32||c>126)return {};
            if(space){out+=' ';space=false;}
            out+=char(c);
        }
        return {}; // Missing terminator.
    }

    static std::string take(std::string& s) {
        int width=0;
        size_t i=0,space=0;
        for(;i<s.size();i++){
            if(s[i]==' ')space=i;
            width+=Canvas::glyph(body31,s[i]).advance;
            if(width>968*64)break;
        }
        if(i<s.size() && space)i=space;
        auto line=s.substr(0,i);
        s.erase(0,i+(i<s.size()&&s[i]==' '));
        return line;
    }

    bool record(const Utterance& line,int second){
        if(second>=0&&previous_time>=0&&previous_time-second>5){
            entries.clear();older=0;speaker.clear();text.clear();++revision;
        }
        if(second>=0)previous_time=second;
        auto content=clean(line.text);
        if(content.empty()){
            if(quiet_ticks<100)++quiet_ticks;
            return false;
        }
        auto who=clean(line.speaker);
        const int gap=quiet_ticks;
        bool changed=content!=text||who!=speaker||quiet_ticks>=10;
        quiet_ticks=0;
        if(!changed)return false;
        // Some windows reveal the current sentence letter by letter.
        auto anchor=last_anchor();
        bool growing=gap<3&&who==speaker&&!text.empty()&&content.size()>text.size()
                     &&content.compare(0,text.size(),text)==0 && !entries.empty();
        if(growing){
            while(!entries.empty()&&entries.back().continuation)entries.pop_back();
            if(!entries.empty())entries.pop_back();
        }
        ++revision;
        text=content;speaker=who;
        bool more=false;
        while(!content.empty()){
            Card entry;
            entry.speaker=who;entry.second=second;entry.continuation=more;
            for(auto& s:entry.lines)if(!content.empty())s=take(content);
            entries.push_back(std::move(entry));
            more=true;
        }
        if(older)older=entries.size()-std::min(entries.size(),anchor);
        while(entries.size()>capacity)entries.pop_front();
        older=std::min(older,entries.size()>shown?entries.size()-shown:0);
        return true;
    }
private:
    size_t last_anchor() const {return entries.size()-std::min(older,entries.size());}
};
} // namespace spira::ui
