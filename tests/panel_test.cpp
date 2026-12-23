#include "../src/panel_layout.h"
#include "../src/gain_input.h"
#include <cassert>
#include <iostream>
int main(){
    // Anchor held across expanded/collapsed even if pointer moved.
    PanelRect work{0,0,1920,1040};
    auto a=panelPosition(work,1750,1000,bridgePanelWidth,bridgeCompactHeight);
    auto b=panelPosition(work,1750,1000,bridgePanelWidth,bridgeExpandedHeight);
    assert(a.x==b.x&&a.y+bridgeCompactHeight==b.y+bridgeExpandedHeight&&a.y+bridgeCompactHeight==1000);
    auto c=panelPosition(work,1750,1000,bridgePanelWidth,bridgeCompactHeight);
    assert(a.x==c.x&&a.y==c.y);
    // Horizontal clamp, top taskbar, monitors left of primary, invalid oversized case.
    assert(panelPosition(work,1910,1000,bridgePanelWidth,bridgeCompactHeight).x==1920-bridgePanelWidth);
    auto t=panelPosition({0,40,1920,1080},50,48,bridgePanelWidth,bridgeExpandedHeight,true);
    assert(t.x==0&&t.y==48);
    auto m=panelPosition({-1920,0,0,1040},-20,1000,bridgePanelWidth,bridgeCompactHeight);
    assert(m.x==-bridgePanelWidth&&m.y==1000-bridgeCompactHeight);
    assert(535<=bridgeCompactHeight-78); // compact advanced toggle ends before action
    assert(910<=bridgeExpandedHeight-78); // expanded apply/reset ends before action
    auto o=panelPosition({0,0,800,600},200,580,1000,900);
    assert(o.x==0&&o.y==0);
    assert(parsedGain(L"75",100)==75);
    assert(parsedGain(L"0",100)==0);
    assert(parsedGain(L"150",100)==150);
    assert(parsedGain(L"999",100)==150);
    assert(parsedGain(L"",100)==100);
    assert(parsedGain(L"ab",80)==80);
    assert(parsedGain(L"-1",80)==80);
    assert(parsedGain(L"50%",80)==80);
    assert(parsedGain(L"1234",80)==80);
    // Exact pointer/range mapping, including clipping, rounding and round-trip accuracy.
    assert(gainAtPixel(0,10,310)==0);
    assert(gainAtPixel(310,10,310)==150);
    assert(gainAtPixel(400,10,310)==150);
    assert(gainAtPixel(196,10,310)==93);
    assert(gainAtPixel(195,10,310)==93);
    assert(gainAtPixel(100,20,20)==0);
    for(int v=0;v<=150;++v)assert(gainAtPixel(gainPixel(v,8,219),8,219)==v);
    int last=-1;
    for(int x=5;x<=235;++x){int val=gainAtPixel(x,8,219);assert(val>=last&&val<=150);last=val;}
    std::cout<<"panel geometry, gain input and slider mapping tests passed\n";
}
