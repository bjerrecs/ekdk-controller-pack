#pragma once
#include <algorithm>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "Model.h"
// Local procedures and know-how, kept as plain text people can edit in Notepad:
//
//   [EKCH 22L 22R]            airport, then optional runways and approach types
//   Title | Text shown below  one entry per line; the title is optional
//   # comment
namespace ekdk::notes {
constexpr size_t limit=512*1024, longest=600;
struct Note {
    std::string title, text;
    std::string airport;
    std::set<std::string> runways, kinds;
    bool own=false;
    size_t line=0;
};
inline std::string Trim(const std::string& value) {
    auto start=value.find_first_not_of(" \t\r\n");
    return start==std::string::npos?"":value.substr(start,value.find_last_not_of(" \t\r\n")-start+1);
}
inline std::vector<std::string> Lines(const std::string& content) {
    std::vector<std::string> lines; std::istringstream input(content.starts_with("\xEF\xBB\xBF")?content.substr(3):content);
    for(std::string line;std::getline(input,line);){if(!line.empty() && line.back()=='\r')line.pop_back();lines.push_back(line);}
    return lines;
}
inline std::string Join(const std::vector<std::string>& lines) { std::string out; for(const auto& line:lines)out+=line+"\r\n"; return out; }
inline bool IsRunway(const std::string& word) { return (word.size()==2 || (word.size()==3 && std::string("LRC").find(word[2])!=std::string::npos)) && std::isdigit(static_cast<unsigned char>(word[0])) && std::isdigit(static_cast<unsigned char>(word[1])); }
// "[EKCH 22L ILS]"; false when the line is not a usable heading.
inline bool Heading(const std::string& line, Note& scope) {
    auto text=Trim(line);
    if(!text.starts_with('['))return false;
    scope={};
    auto end=text.find(']');
    std::istringstream words(Upper(text.substr(1,end==std::string::npos?end:end-1)));
    words>>scope.airport;
    for(std::string word;words>>word;)(IsRunway(word)?scope.runways:scope.kinds).insert(word);
    return true;
}
inline std::vector<Note> Parse(const std::string& content, bool own) {
    std::vector<Note> out; Note scope;
    auto lines=Lines(content);
    for(size_t index=0;index<lines.size();++index) {
        auto text=Trim(lines[index]);
        if(text.empty() || text.starts_with('#') || Heading(text,scope) || scope.airport.empty())continue;
        auto note=scope; note.own=own; note.line=index;
        auto bar=text.find('|');
        if(bar==std::string::npos)note.text=text;
        else {note.title=Trim(text.substr(0,bar));note.text=Trim(text.substr(bar+1));}
        out.push_back(note);
    }
    return out;
}
// Entries for the current choice, most specific first.
inline std::vector<Note> Match(const std::vector<Note>& all, const std::string& airport, const std::string& runway, const std::string& kind) {
    std::vector<Note> out;
    for(const auto& note:all)
        if(note.airport==airport && (note.runways.empty() || note.runways.contains(runway)) && (note.kinds.empty() || note.kinds.contains(kind)))out.push_back(note);
    auto rank=[](const Note& note){return (note.kinds.empty()?0:2)+(note.runways.empty()?0:1);};
    std::stable_sort(out.begin(),out.end(),[&](const Note& a,const Note& b){return rank(a)>rank(b);});
    return out;
}
// One line of typed text that cannot be mistaken for a heading or a comment.
inline std::string Clean(std::string text) {
    std::replace_if(text.begin(),text.end(),[](unsigned char c){return c<32;},' ');
    text=Trim(text);
    while(!text.empty() && (text.front()=='[' || text.front()=='#'))text=Trim(text.substr(1));
    if(text.size()>longest) {
        size_t end=longest;
        while(end && (static_cast<unsigned char>(text[end])&0xC0)==0x80)--end;
        text=Trim(text.substr(0,end));
    }
    return text;
}
inline std::string Add(const std::string& content, const std::string& airport, const std::string& runway, const std::string& typed) {
    auto text=Clean(typed);
    if(text.empty())return content;
    auto lines=Lines(content);
    Note wanted; wanted.airport=airport; if(!runway.empty())wanted.runways.insert(runway);
    for(size_t index=0;index<lines.size();++index) {
        Note scope;
        if(!Heading(lines[index],scope) || scope.airport!=wanted.airport || scope.runways!=wanted.runways || !scope.kinds.empty())continue;
        size_t end=index+1,last=index+1;
        for(Note other;end<lines.size() && !Heading(lines[end],other);++end)if(!Trim(lines[end]).empty())last=end+1;
        lines.insert(lines.begin()+last,text);
        return Join(lines);
    }
    if(!lines.empty() && !Trim(lines.back()).empty())lines.push_back("");
    lines.push_back("["+airport+(runway.empty()?"":" "+runway)+"]");
    lines.push_back(text);
    return Join(lines);
}
// Replaces one entry, or removes it when the new text is empty. The original
// must still be on that line, so an edit made in Notepad is never overwritten.
inline bool Replace(std::string& content, size_t line, const std::string& original, const std::string& typed) {
    auto lines=Lines(content);
    if(line>=lines.size() || Trim(lines[line])!=original)return false;
    auto text=Clean(typed);
    if(text.empty())lines.erase(lines.begin()+line); else lines[line]=text;
    content=Join(lines);
    return true;
}
}
