#pragma once
#include <tuple>
#include "Plugin.h"
namespace ekdk {
constexpr COLORREF bg=RGB(55,53,55),head=RGB(39,39,39),line=RGB(85,83,85),white=RGB(255,255,255),muted=RGB(198,196,198),dimmed=RGB(163,161,163),green=RGB(101,245,143),orange=RGB(240,184,120),blue=RGB(143,208,234),red=RGB(235,70,62);
inline void Fill(HDC dc,RECT r,COLORREF c){auto b=CreateSolidBrush(c);FillRect(dc,&r,b);DeleteObject(b);}
inline void Frame(HDC dc,RECT r,COLORREF c){auto b=CreateSolidBrush(c);FrameRect(dc,&r,b);DeleteObject(b);}
inline void Stroke(HDC dc,int x,int y,int xx,int yy,COLORREF c=line,int width=1,int style=PS_SOLID){auto p=CreatePen(style,width,c);auto old=SelectObject(dc,p);MoveToEx(dc,x,y,nullptr);LineTo(dc,xx,yy);SelectObject(dc,old);DeleteObject(p);}
// Creating fonts costs more than everything else drawn, so they are kept
// until the plugin unloads.
struct Fonts {
    static HFONT Make(int size,int weight){return CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");}
    HFONT normal=Make(13,FW_NORMAL),strong=Make(13,FW_SEMIBOLD),small=Make(12,FW_NORMAL),large=Make(20,FW_SEMIBOLD);
    ~Fonts(){DeleteObject(normal);DeleteObject(strong);DeleteObject(small);DeleteObject(large);}
    static const Fonts& Shared(){static Fonts fonts;return fonts;}
};
class Canvas {
public:
    explicit Canvas(HDC target):dc(target),fonts(Fonts::Shared()){previous=SelectObject(dc,fonts.normal);SetBkMode(dc,TRANSPARENT);}
    ~Canvas(){SelectObject(dc,previous);}
    Canvas(const Canvas&)=delete;
    Canvas& operator=(const Canvas&)=delete;
    enum Style {Normal,Strong,Small,Large};
    int Width(const std::string& value,Style style=Normal){auto text=Wide(value);Use(style);SIZE size{};GetTextExtentPoint32W(dc,text.c_str(),static_cast<int>(text.size()),&size);return size.cx;}
    void Text(const std::string& value,RECT r,COLORREF color=white,Style style=Normal,UINT align=DT_LEFT){
        auto text=Wide(value);Use(style);SetTextColor(dc,color);
        DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&r,DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|align);
    }
    // Returns the height the wrapped text needs; draws it unless only measuring.
    int Wrap(const std::string& value,RECT r,COLORREF color,Style style,bool measure=false){
        // Wrapping is slow to measure and the same few notes come back every refresh.
        static std::map<std::tuple<std::string,int,int>,int> heights;
        auto text=Wide(value);Use(style);SetTextColor(dc,color);
        auto key=std::make_tuple(value,static_cast<int>(r.right-r.left),static_cast<int>(style));
        auto known=heights.find(key);
        if(known==heights.end()){
            if(heights.size()>500)heights.clear();
            RECT need=r;DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&need,DT_NOPREFIX|DT_WORDBREAK|DT_CALCRECT);
            known=heights.emplace(key,need.bottom-need.top).first;
        }
        if(!measure)DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&r,DT_NOPREFIX|DT_WORDBREAK|DT_EDITCONTROL|DT_END_ELLIPSIS);
        return known->second;
    }
    HDC dc;
private:
    void Use(Style style){SelectObject(dc,style==Strong?fonts.strong:style==Small?fonts.small:style==Large?fonts.large:fonts.normal);}
    const Fonts& fonts;
    HGDIOBJ previous;
};
}
